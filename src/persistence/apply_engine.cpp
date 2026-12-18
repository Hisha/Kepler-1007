// K1007-010: apply engine implementation (apply_engine.hpp contract).
// One explicit transaction, ledger-classified recovery, fail-closed
// statement guard, zero credentials in any diagnostic.

#include "persistence/apply_engine.hpp"

#include <format>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace kepler::persistence {
namespace {

using catalog::DbParam;
using catalog::DbValue;

std::optional<std::int64_t> cell_int(const DbValue& value) {
    if (value.kind == DbValue::Kind::Integer) {
        return value.integer;
    }
    return std::nullopt;
}

std::optional<std::string> cell_text(const DbValue& value) {
    if (value.kind == DbValue::Kind::Text) {
        return value.text;
    }
    return std::nullopt;
}

// Minimal JSON string escaping for the generation_runs.parameters value
// (identities are validated ascii; escaping covers the general case).
std::string json_escape(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

// First whitespace-delimited word of a statement (uppercased).
std::string first_word(std::string_view sql) {
    std::size_t i = 0;
    while (i < sql.size() && (sql[i] == ' ' || sql[i] == '\t' ||
                              sql[i] == '\n' || sql[i] == '\r')) {
        ++i;
    }
    const std::size_t begin = i;
    while (i < sql.size() && sql[i] != ' ' && sql[i] != '\t' &&
           sql[i] != '\n' && sql[i] != '\r') {
        ++i;
    }
    std::string word(sql.substr(begin, i - begin));
    for (char& c : word) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 'a' + 'A');
        }
    }
    return word;
}

// Word following a given keyword (e.g. the target after INTO/FROM),
// uppercased; empty when absent.
std::string word_after(std::string_view sql, std::string_view keyword) {
    const std::size_t pos = sql.find(keyword);
    if (pos == std::string_view::npos) {
        return {};
    }
    std::size_t i = pos + keyword.size();
    while (i < sql.size() && (sql[i] == ' ' || sql[i] == '\t' ||
                              sql[i] == '\n' || sql[i] == '\r')) {
        ++i;
    }
    const std::size_t begin = i;
    while (i < sql.size() && sql[i] != ' ' && sql[i] != '\t' &&
           sql[i] != '\n' && sql[i] != '\r' && sql[i] != '(') {
        ++i;
    }
    std::string word(sql.substr(begin, i - begin));
    for (char& c : word) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 'a' + 'A');
        }
    }
    return word;
}

} // namespace

std::string_view to_string(ApplyStatus status) {
    switch (status) {
    case ApplyStatus::Committed:
        return "committed";
    case ApplyStatus::AuthorizationRefused:
        return "authorization-refused";
    case ApplyStatus::Conflict:
        return "conflict";
    case ApplyStatus::Failed:
        return "failed";
    }
    return "unknown";
}

OrbitApplyEngine::OrbitApplyEngine(catalog::ICatalogConnection& connection)
    : connection_(&connection) {}

bool OrbitApplyEngine::statement_allowed(std::string_view sql) {
    const std::string verb = first_word(sql);
    if (verb == "SELECT") {
        const std::string target = word_after(sql, "FROM");
        return target == "GENERATION_RUNS" || target == "CATALOG_SOURCES" ||
               target == "ORBIT_SOLUTIONS" || target == "ORBIT_APPLY_BATCHES" ||
               target == "ORBIT_APPLY_ENTRIES";
    }
    if (verb == "INSERT") {
        const std::string target = word_after(sql, "INTO");
        return target == "GENERATION_RUNS" || target == "ORBIT_SOLUTIONS" ||
               target == "ORBIT_ELEMENT_PROVENANCE" ||
               target == "ORBIT_SCIENTIFIC_WARNINGS" ||
               target == "CATALOG_ELIGIBILITY" ||
               target == "ORBIT_APPLY_BATCHES" ||
               target == "ORBIT_APPLY_ENTRIES";
    }
    if (verb == "UPDATE") {
        // The ONLY allowed UPDATE: the batch state transition to 'committed'
        // (never a protected table, never arbitrary column writes).
        return word_after(sql, "UPDATE") == "ORBIT_APPLY_BATCHES" &&
               sql.find("SET state = 'committed'") != std::string_view::npos;
    }
    // Everything else (UPDATE other targets, DELETE, DDL, REPLACE, ...) is
    // prohibited: fail closed.
    return false;
}

bool OrbitApplyEngine::exec(const std::string& sql,
                            const std::vector<DbParam>& params,
                            std::int64_t& last_insert_id_out,
                            std::string& error_out) {
    if (!statement_allowed(sql)) {
        error_out = "statement guard refused a non-whitelisted statement";
        return false;
    }
    statements_.push_back(sql);
    return connection_->execute(sql, params, last_insert_id_out, error_out);
}

bool OrbitApplyEngine::query(const std::string& sql,
                             const std::vector<DbParam>& params,
                             std::vector<std::vector<DbValue>>& rows_out,
                             std::string& error_out) {
    if (!statement_allowed(sql)) {
        error_out = "statement guard refused a non-whitelisted statement";
        return false;
    }
    statements_.push_back(sql);
    return connection_->query(sql, params, rows_out, error_out);
}

ApplyReport OrbitApplyEngine::apply(const ApplyManifest& manifest,
                                    const ApplyAuthorization& authorization) {
    ApplyReport report;

    // ── Authorization gate (REQ-010-005b): refused BEFORE any connection
    // use. Zero statements are issued on refusal. ────────────────────────────
    if (manifest.batch_hash.empty() || manifest.manifest_hash.empty()) {
        report.status = ApplyStatus::Failed;
        report.error =
            "manifest carries no identities (build it with build_manifest)";
        return report;
    }
    report.batch_hash = manifest.batch_hash;
    if (!authorization.apply_authorized) {
        report.status = ApplyStatus::AuthorizationRefused;
        report.error =
            "apply refused: explicit operator authorization (--apply) is "
            "required";
        return report;
    }
    if (authorization.approved_batch_hash.empty()) {
        report.status = ApplyStatus::AuthorizationRefused;
        report.error =
            "apply refused: an owner-approved batch identity "
            "(--approved-batch <batch_hash>) is required";
        return report;
    }
    if (authorization.approved_batch_hash != manifest.batch_hash) {
        report.status = ApplyStatus::AuthorizationRefused;
        report.error = std::format(
            "apply refused: approved batch identity does not match the "
            "manifest (approved={}, manifest={})",
            authorization.approved_batch_hash, manifest.batch_hash);
        return report;
    }

    // ── From here the connection is used. One explicit transaction. ────────
    std::string error;
    if (!connection_->begin(error)) {
        report.status = ApplyStatus::Failed;
        report.error = "transaction begin failed: " + error;
        return report;
    }

    const auto fail = [&](ApplyStatus status, std::string message) {
        std::string rollback_error;
        connection_->rollback(rollback_error);
        report.status = status;
        report.error = std::move(message);
        if (!rollback_error.empty()) {
            report.error += " (rollback diagnostic: " + rollback_error + ")";
        }
        return report;
    };
    const auto conflict = [&](std::string message) {
        report.conflicts.push_back(message);
        return fail(ApplyStatus::Conflict, std::move(message));
    };

    const RunIdentity& run = manifest.run;

    // 1) Resolve (or create) the generation_runs row: the unique triple
    //    (generator_key, generator_version, seed) is the logical run
    //    identity; the pins ride in parameters JSON (RK-3).
    std::vector<std::vector<DbValue>> rows;
    if (!query("SELECT run_id FROM generation_runs WHERE generator_key = ? "
               "AND generator_version = ? AND seed = ?",
               {DbParam::make_text(run.generator_key),
                DbParam::make_text(run.generator_version),
                DbParam::make_integer(static_cast<std::int64_t>(run.seed))},
               rows, error)) {
        return fail(ApplyStatus::Failed, "run lookup failed: " + error);
    }
    std::int64_t run_id = 0;
    if (!rows.empty() && !rows[0].empty()) {
        const auto parsed = cell_int(rows[0][0]);
        if (!parsed) {
            return fail(ApplyStatus::Failed,
                        "run lookup returned a non-integer run_id");
        }
        run_id = *parsed;
    } else {
        const std::string parameters = std::format(
            "{{\"algorithm_version\":\"{}\","
            "\"config_identity\":\"{}\","
            "\"snapshot_sha256\":\"{}\","
            "\"snapshot_bytes\":{},"
            "\"catalog_version\":\"{}\"}}",
            json_escape(run.generator_version),
            json_escape(run.config_identity), json_escape(run.snapshot_sha256),
            run.snapshot_bytes, json_escape(run.catalog_version));
        std::int64_t inserted = 0;
        if (!exec("INSERT INTO generation_runs (generator_key, "
                  "generator_version, seed, parameters, status) "
                  "VALUES (?, ?, ?, ?, 'completed')",
                  {DbParam::make_text(run.generator_key),
                   DbParam::make_text(run.generator_version),
                   DbParam::make_integer(static_cast<std::int64_t>(run.seed)),
                   DbParam::make_text(parameters)},
                  inserted, error)) {
            return fail(ApplyStatus::Failed,
                        "generation_runs insert failed: " + error);
        }
        run_id = inserted;
    }

    // 2) Resolve the catalog source (importer-owned; never created here).
    rows.clear();
    if (!query("SELECT source_id FROM catalog_sources WHERE source_key = ? "
               "AND catalog_version = ?",
               {DbParam::make_text(run.source_key),
                DbParam::make_text(run.catalog_version)},
               rows, error)) {
        return fail(ApplyStatus::Failed, "catalog source lookup failed: " +
                                             error);
    }
    std::int64_t source_id = 0;
    if (rows.empty() || rows[0].empty() || !cell_int(rows[0][0])) {
        return fail(
            ApplyStatus::Failed,
            std::format("catalog source '{}/{}' is not present; run the "
                        "K1007-004 importer before applying",
                        run.source_key, run.catalog_version));
    }
    source_id = *cell_int(rows[0][0]);

    // 3) Locate (or create) the batch row. A batch_hash reused with a
    //    different manifest hash is a tamper/drift signal: conflict.
    rows.clear();
    if (!query("SELECT batch_id, manifest_hash FROM orbit_apply_batches "
               "WHERE batch_hash = ?",
               {DbParam::make_text(manifest.batch_hash)}, rows, error)) {
        return fail(ApplyStatus::Failed, "batch lookup failed: " + error);
    }
    std::int64_t batch_id = 0;
    bool recovery = false;
    if (rows.empty()) {
        std::int64_t inserted = 0;
        if (!exec("INSERT INTO orbit_apply_batches (batch_hash, "
                  "generation_run_id, manifest_hash, state) "
                  "VALUES (?, ?, ?, 'writing')",
                  {DbParam::make_text(manifest.batch_hash),
                   DbParam::make_integer(run_id),
                   DbParam::make_text(manifest.manifest_hash)},
                  inserted, error)) {
            return fail(ApplyStatus::Failed,
                        "batch insert failed: " + error);
        }
        batch_id = inserted;
    } else {
        const auto parsed_id = cell_int(rows[0][0]);
        const auto existing_manifest = cell_text(rows[0][1]);
        if (!parsed_id || !existing_manifest) {
            return fail(ApplyStatus::Failed,
                        "batch lookup returned unusable cells");
        }
        batch_id = *parsed_id;
        if (*existing_manifest != manifest.manifest_hash) {
            return conflict(std::format(
                "batch_hash {} already exists with a different manifest "
                "(recorded={}, manifest={}): refusing; owner review required",
                manifest.batch_hash, *existing_manifest, manifest.manifest_hash));
        }
        recovery = true; // §15: verify/complete the target set.
    }

    // 4) Load the existing ledger entries for this batch (recovery unit).
    std::map<std::pair<std::string, std::string>, std::string> entries;
    rows.clear();
    if (!query("SELECT target_kind, target_key, entry_hash FROM "
               "orbit_apply_entries WHERE batch_id = ?",
               {DbParam::make_integer(batch_id)}, rows, error)) {
        return fail(ApplyStatus::Failed, "ledger lookup failed: " + error);
    }
    for (const auto& row : rows) {
        if (row.size() < 3) {
            return fail(ApplyStatus::Failed,
                        "ledger row has fewer than 3 cells");
        }
        const auto kind = cell_text(row[0]);
        const auto key = cell_text(row[1]);
        const auto hash = cell_text(row[2]);
        if (!kind || !key || !hash) {
            return fail(ApplyStatus::Failed,
                        "ledger row contains non-text cells");
        }
        entries.emplace(std::make_pair(*kind, *key), *hash);
    }

    // Entry classification (§15): equal ⇒ skip, absent ⇒ write, different ⇒
    // conflict, stop.
    const auto classify =
        [&](std::string_view kind, const std::string& key,
            const std::string& hash, std::string& outcome) -> bool {
        const auto it = entries.find({std::string(kind), key});
        if (it == entries.end()) {
            outcome = "write";
            return true;
        }
        if (it->second == hash) {
            outcome = "skip";
            return true;
        }
        outcome = std::format(
            "ledger entry conflict for {} '{}': recorded={}, computed={}; "
            "owner review required",
            kind, key, it->second, hash);
        return false;
    };
    const auto write_entry = [&](std::string_view kind,
                                 const std::string& key,
                                 const std::string& hash) -> bool {
        std::int64_t inserted = 0;
        if (!exec("INSERT INTO orbit_apply_entries (batch_id, target_kind, "
                  "target_key, entry_hash, state) VALUES (?, ?, ?, ?, "
                  "'written')",
                  {DbParam::make_integer(batch_id),
                   DbParam::make_text(std::string(kind)),
                   DbParam::make_text(key), DbParam::make_text(hash)},
                  inserted, error)) {
            report.error = "ledger entry insert failed: " + error;
            return false;
        }
        entries.emplace(std::make_pair(std::string(kind), key), hash);
        ++report.written;
        return true;
    };

    // 5) Solution bundles (canonical order).
    for (const SolutionBundle& bundle : manifest.bundles) {
        const SolutionRow& row = bundle.solution;

        // Current solution row state (never overwrite; conflict on drift).
        rows.clear();
        if (!query("SELECT solution_id, canonical_hash, lifecycle_status "
                   "FROM orbit_solutions WHERE generation_run_id = ? AND "
                   "subject_key = ?",
                   {DbParam::make_integer(run_id),
                    DbParam::make_text(row.subject_key)},
                   rows, error)) {
            return fail(ApplyStatus::Failed,
                        "solution lookup failed for '" + row.subject_key +
                            "': " + error);
        }
        std::int64_t solution_id = 0;
        std::string outcome;
        const bool entry_writable =
            classify("solution", row.subject_key,
                     solution_entry_hash(row), outcome);
        if (!entry_writable) {
            return conflict(outcome);
        }

        if (rows.empty()) {
            if (outcome == "skip") {
                // Ledger says written but the row is absent: impossible
                // within one transaction; treat as an inconsistency and
                // fail closed for owner review.
                return conflict(std::format(
                    "solution '{}' has a ledger entry but no row; owner "
                    "review required",
                    row.subject_key));
            }
            // INSERT: P3 rows carry NULL elements (ck_sol_p3_null); system
            // and dominant-observation bindings are future steps (NULL).
            const auto dbl = [](const std::optional<double>& value) {
                return value.has_value()
                           ? DbParam::make_number(*value)
                           : DbParam::null();
            };
            const auto txt = [](const std::optional<std::string>& value) {
                return value.has_value()
                           ? DbParam::make_text(*value)
                           : DbParam::null();
            };
            const auto epoch =
                row.epoch_game_us.has_value()
                    ? DbParam::make_integer(*row.epoch_game_us)
                    : DbParam::null();
            std::int64_t inserted = 0;
            if (!exec("INSERT INTO orbit_solutions (generation_run_id, "
                      "system_id, source_id, subject_key, solution_key, "
                      "coherence_status, selected_rung, semi_major_axis_m, "
                      "eccentricity, inclination_deg, lon_asc_node_deg, "
                      "arg_periapsis_deg, mean_anomaly_at_epoch_deg, "
                      "epoch_game_us, mu_m3_s2, mu_source, "
                      "dominant_observation_id, canonical_hash, "
                      "lifecycle_status) VALUES (?, NULL, ?, ?, ?, ?, ?, ?, "
                      "?, ?, ?, ?, ?, ?, ?, ?, NULL, ?, 'draft')",
                      {DbParam::make_integer(run_id),
                       DbParam::make_integer(source_id),
                       DbParam::make_text(row.subject_key),
                       DbParam::make_text(row.solution_key),
                       DbParam::make_text(row.coherence_status),
                       DbParam::make_text(row.selected_rung),
                       dbl(row.semi_major_axis_m), dbl(row.eccentricity),
                       dbl(row.inclination_deg), dbl(row.lon_asc_node_deg),
                       dbl(row.arg_periapsis_deg),
                       dbl(row.mean_anomaly_at_epoch_deg), epoch,
                       dbl(row.mu_m3_s2), txt(row.mu_source),
                       DbParam::make_text(row.canonical_hash)},
                      inserted, error)) {
                return fail(ApplyStatus::Failed,
                            "solution insert failed for '" +
                                row.subject_key + "': " + error);
            }
            solution_id = inserted;
            if (!write_entry("solution", row.subject_key,
                             solution_entry_hash(row))) {
                return fail(ApplyStatus::Failed, report.error);
            }
        } else {
            const auto existing_hash = cell_text(rows[0][1]);
            const auto lifecycle = cell_text(rows[0][2]);
            const auto existing_id = cell_int(rows[0][0]);
            if (!existing_hash || !lifecycle || !existing_id) {
                return fail(ApplyStatus::Failed,
                            "solution lookup returned unusable cells");
            }
            solution_id = *existing_id;
            if (*existing_hash == row.canonical_hash) {
                // Identical content: idempotent skip (REQ-010-004b retry
                // path). Ensure the ledger entry records the verification.
                if (outcome != "skip") {
                    if (!write_entry("solution", row.subject_key,
                                     solution_entry_hash(row))) {
                        return fail(ApplyStatus::Failed, report.error);
                    }
                }
                ++report.skipped;
            } else {
                // Different content on an existing (run, subject) row:
                // conflict. Reviewed/approved/applied/superseded rows are
                // additionally write-locked — never overwritten (§14).
                return conflict(std::format(
                    "solution '{}' conflicts: recorded canonical_hash={}, "
                    "computed={} (lifecycle '{}'); rows are never "
                    "overwritten — owner review required",
                    row.subject_key, *existing_hash, row.canonical_hash,
                    *lifecycle));
            }
        }

        // Per-element provenance (entry-classified independently).
        for (const ProvenanceRow& prow : bundle.provenance) {
            const std::string key =
                row.subject_key + "|" + prow.element_key;
            const std::string hash = provenance_entry_hash(prow);
            if (!classify("provenance", key, hash, outcome)) {
                return conflict(outcome);
            }
            if (outcome == "skip") {
                ++report.skipped;
                continue;
            }
            std::int64_t inserted = 0;
            if (!exec("INSERT INTO orbit_element_provenance (solution_id, "
                      "element_key, provenance_class, "
                      "source_observation_id, source_observation_key, "
                      "formula_id, reference_frame, assumption_note, "
                      "uncertainty_double, uncertainty_kind) VALUES (?, ?, "
                      "?, NULL, ?, ?, ?, ?, ?, ?)",
                      {DbParam::make_integer(solution_id),
                       DbParam::make_text(prow.element_key),
                       DbParam::make_text(prow.provenance_class),
                       prow.source_observation_key.has_value()
                           ? DbParam::make_text(*prow.source_observation_key)
                           : DbParam::null(),
                       prow.formula_id.has_value()
                           ? DbParam::make_text(*prow.formula_id)
                           : DbParam::null(),
                       DbParam::make_text(prow.reference_frame),
                       prow.assumption_note.has_value()
                           ? DbParam::make_text(*prow.assumption_note)
                           : DbParam::null(),
                       prow.uncertainty.has_value()
                           ? DbParam::make_number(*prow.uncertainty)
                           : DbParam::null(),
                       prow.uncertainty_kind.has_value()
                           ? DbParam::make_text(*prow.uncertainty_kind)
                           : DbParam::null()},
                      inserted, error)) {
                return fail(ApplyStatus::Failed,
                            "provenance insert failed for '" + key +
                                "': " + error);
            }
            if (!write_entry("provenance", key, hash)) {
                return fail(ApplyStatus::Failed, report.error);
            }
        }

        // Scientific warnings (entry-classified).
        for (const WarningRow& wrow : bundle.warnings) {
            const std::string key = row.subject_key + "|" + wrow.warning_code;
            const std::string hash = warning_entry_hash(wrow);
            if (!classify("warning", key, hash, outcome)) {
                return conflict(outcome);
            }
            if (outcome == "skip") {
                ++report.skipped;
                continue;
            }
            std::int64_t inserted = 0;
            if (!exec("INSERT INTO orbit_scientific_warnings (solution_id, "
                      "warning_code, severity, inputs_summary) VALUES (?, "
                      "?, ?, ?)",
                      {DbParam::make_integer(solution_id),
                       DbParam::make_text(wrow.warning_code),
                       DbParam::make_text(wrow.severity),
                       wrow.inputs_summary.has_value()
                           ? DbParam::make_text(*wrow.inputs_summary)
                           : DbParam::null()},
                      inserted, error)) {
                return fail(ApplyStatus::Failed,
                            "warning insert failed for '" + key + "': " +
                                error);
            }
            if (!write_entry("warning", key, hash)) {
                return fail(ApplyStatus::Failed, report.error);
            }
        }
    }

    // 6) Eligibility rows (entry-classified).
    for (const EligibilityRow& erow : manifest.eligibility) {
        const std::string hash = eligibility_entry_hash(erow);
        std::string outcome;
        if (!classify("eligibility", erow.hostname, hash, outcome)) {
            return conflict(outcome);
        }
        if (outcome == "skip") {
            ++report.skipped;
            continue;
        }
        std::int64_t inserted = 0;
        if (!exec("INSERT INTO catalog_eligibility (generation_run_id, "
                  "hostname, system_id, decision, reason_code, "
                  "reason_detail, basis_hash, policy_version) VALUES (?, "
                  "?, NULL, ?, ?, ?, ?, ?)",
                  {DbParam::make_integer(run_id),
                   DbParam::make_text(erow.hostname),
                   DbParam::make_text(erow.decision),
                   erow.reason_code.has_value()
                       ? DbParam::make_text(*erow.reason_code)
                       : DbParam::null(),
                   erow.reason_detail.has_value()
                       ? DbParam::make_text(*erow.reason_detail)
                       : DbParam::null(),
                   DbParam::make_text(erow.basis_hash),
                   DbParam::make_text(erow.policy_version)},
                  inserted, error)) {
            return fail(ApplyStatus::Failed,
                        "eligibility insert failed for '" + erow.hostname +
                            "': " + error);
        }
        if (!write_entry("eligibility", erow.hostname, hash)) {
            return fail(ApplyStatus::Failed, report.error);
        }
    }

    // 7) Batch state transition + commit.
    std::int64_t unused = 0;
    if (!exec("UPDATE orbit_apply_batches SET state = 'committed' WHERE "
              "batch_id = ?",
              {DbParam::make_integer(batch_id)}, unused, error)) {
        return fail(ApplyStatus::Failed,
                    "batch state update failed: " + error);
    }
    if (!connection_->commit(error)) {
        std::string rollback_error;
        connection_->rollback(rollback_error);
        report.status = ApplyStatus::Failed;
        report.error = "commit failed: " + error +
                       (rollback_error.empty()
                            ? std::string()
                            : " (rollback diagnostic: " + rollback_error +
                                  ")");
        return report;
    }

    report.status = ApplyStatus::Committed;
    return report;
}

} // namespace kepler::persistence
