// K1007-013 Phase 2: moon-population apply engine implementation
// (moon_apply_engine.hpp contract). One explicit transaction, fail-closed
// statement guard, idempotent recovery classification, zero credentials in
// any diagnostic.

#include "moons/moon_apply_engine.hpp"

#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kepler::moons {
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
// (identities are validated ascii; escaping covers the general case —
// K1007-010 apply_engine.cpp pattern).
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

// The pinned statement set (single source of truth for engine + audit).
// All SELECTs are reads of run/input/state tables; all INSERTs are the
// documented write surface (schema-and-identity-contract.md §4). There is
// deliberately NO UPDATE/DELETE/DDL statement anywhere in this file.
constexpr std::string_view kSelectRun =
    "SELECT run_id FROM generation_runs WHERE generator_key = ? AND "
    "generator_version = ? AND seed = ?";
constexpr std::string_view kSelectRunParams =
    "SELECT parameters FROM generation_runs WHERE run_id = ?";
constexpr std::string_view kInsertRun =
    "INSERT INTO generation_runs (generator_key, generator_version, seed, "
    "parameters, status) VALUES (?, ?, ?, ?, 'completed')";
constexpr std::string_view kSelectParent =
    "SELECT p.body_id, p.system_id FROM celestial_bodies p JOIN systems s "
    "ON s.system_id = p.system_id WHERE s.internal_designation = ? AND "
    "p.local_designation = ? AND p.type_key = 'planet'";
constexpr std::string_view kSelectOutcome =
    "SELECT decision, reason_code, moon_count, inputs_hash, IFNULL(notes, "
    "'') FROM moon_population_outcomes WHERE generation_run_id = ? AND "
    "parent_body_id = ?";
constexpr std::string_view kInsertOutcome =
    "INSERT INTO moon_population_outcomes (generation_run_id, "
    "parent_body_id, decision, reason_code, moon_count, inputs_hash, "
    "notes) VALUES (?, ?, ?, ?, ?, ?, ?)";
constexpr std::string_view kSelectEntry =
    "SELECT entry_id, body_id, parent_body_id, canonical_hash FROM "
    "moon_population_entries WHERE generation_run_id = ? AND moon_seed = ?";
constexpr std::string_view kSelectBody =
    "SELECT body_id FROM celestial_bodies WHERE system_id = ? AND "
    "local_designation = ?";
constexpr std::string_view kInsertBody =
    "INSERT INTO celestial_bodies (system_id, type_key, local_designation, "
    "display_name, mass_kg, mass_quality, radius_m, radius_quality) VALUES "
    "(?, 'moon', ?, ?, ?, 'generated', ?, 'generated')";
constexpr std::string_view kInsertProvenance =
    "INSERT INTO body_provenance (body_id, origin, generation_run_id, "
    "body_seed) VALUES (?, 'generated', ?, ?)";
constexpr std::string_view kInsertOrbit =
    "INSERT INTO orbits (body_id, parent_body_id, semi_major_axis_m, "
    "eccentricity, inclination_deg, lon_asc_node_deg, arg_periapsis_deg, "
    "mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2, mu_source, "
    "orbit_provenance) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 'generated', "
    "'generated')";
constexpr std::string_view kInsertEntry =
    "INSERT INTO moon_population_entries (body_id, generation_run_id, "
    "parent_body_id, moon_seed, policy_version, config_identity, "
    "canonical_hash) VALUES (?, ?, ?, ?, ?, ?, ?)";
constexpr std::string_view kInsertWarning =
    "INSERT INTO moon_population_warnings (entry_id, warning_code, "
    "severity) VALUES (?, ?, ?)";

// Warning severity mapping (design decision, progress register D05):
// assumption exceptions a reviewer must see are 'warn'; the unconditional
// informational assumptions are 'info'. Unknown codes are a defect and
// fail closed.
std::optional<std::string_view> warning_severity(std::string_view code) {
    if (code == "parent_radius_assumed" ||
        code == "large_satellite_exception") {
        return "warn";
    }
    if (code == "density_assumed" || code == "inclination_plane_assumed" ||
        code == "synthetic_phase") {
        return "info";
    }
    return std::nullopt;
}

std::string decision_text(MoonOutcomeDecision decision) {
    switch (decision) {
    case MoonOutcomeDecision::MoonsGenerated:
        return "moons_generated";
    case MoonOutcomeDecision::ZeroMoons:
        return "zero_moons";
    case MoonOutcomeDecision::Skipped:
        return "skipped";
    }
    return "unknown";
}

} // namespace

std::string_view to_string(MoonApplyReport::Status status) {
    switch (status) {
    case MoonApplyReport::Status::Committed:
        return "committed";
    case MoonApplyReport::Status::AuthorizationRefused:
        return "authorization-refused";
    case MoonApplyReport::Status::Conflict:
        return "conflict";
    case MoonApplyReport::Status::Failed:
        return "failed";
    }
    return "unknown";
}

MoonApplyEngine::MoonApplyEngine(catalog::ICatalogConnection& connection)
    : connection_(&connection) {}

bool MoonApplyEngine::statement_allowed(std::string_view sql) const {
    const std::string verb = first_word(sql);
    if (verb == "SELECT") {
        const std::string target = word_after(sql, "FROM");
        return target == "GENERATION_RUNS" || target == "CELESTIAL_BODIES" ||
               target == "SYSTEMS" || target == "MOON_POPULATION_ENTRIES" ||
               target == "MOON_POPULATION_OUTCOMES";
    }
    if (verb == "INSERT") {
        const std::string target = word_after(sql, "INTO");
        return target == "GENERATION_RUNS" || target == "CELESTIAL_BODIES" ||
               target == "ORBITS" || target == "BODY_PROVENANCE" ||
               target == "MOON_POPULATION_ENTRIES" ||
               target == "MOON_POPULATION_OUTCOMES" ||
               target == "MOON_POPULATION_WARNINGS";
    }
    // Everything else (UPDATE, DELETE, REPLACE, DDL, ...) is refused.
    return false;
}

MoonApplyReport MoonApplyEngine::apply(const MoonApplyRequest& request) {
    MoonApplyReport report;
    report.batch_hash = request.result.batch_hash;

    // ── 0) Authorization gate + internal consistency (BEFORE begin; the
    //       refusal issues ZERO statements) ──────────────────────────────
    if (request.approved_batch_hash.empty()) {
        report.status = MoonApplyReport::Status::AuthorizationRefused;
        report.error = "no approved batch identity supplied; apply refused "
                       "before any statement";
        return report;
    }
    if (request.approved_batch_hash != request.result.batch_hash) {
        report.status = MoonApplyReport::Status::AuthorizationRefused;
        report.error = std::format(
            "approved batch identity does not match the computed batch "
            "(approved={}, computed={}); apply refused",
            request.approved_batch_hash, request.result.batch_hash);
        return report;
    }
    const std::string config_identity = request.config.config_identity();
    if (config_identity != request.result.config_identity) {
        report.status = MoonApplyReport::Status::AuthorizationRefused;
        report.error = "result config_identity disagrees with the supplied "
                       "config; apply refused";
        return report;
    }
    if (request.config.seed != request.result.seed) {
        report.status = MoonApplyReport::Status::AuthorizationRefused;
        report.error = "result seed disagrees with the supplied config; "
                       "apply refused";
        return report;
    }

    auto fail = [&](MoonApplyReport::Status status, std::string error) {
        report.status = status;
        report.error = std::move(error);
        return report;
    };

    // Guarded statement executors: every statement passes the fail-closed
    // shape guard BEFORE the connection is touched; a refused shape never
    // reaches the database.
    auto run_query = [&](std::string_view sql,
                         const std::vector<DbParam>& params,
                         std::vector<std::vector<DbValue>>& rows_out,
                         std::string& error_out) -> bool {
        if (!statement_allowed(sql)) {
            error_out = "statement shape refused by the guard";
            return false;
        }
        return connection_->query(sql, params, rows_out, error_out);
    };
    auto run_exec = [&](std::string_view sql,
                        const std::vector<DbParam>& params,
                        std::int64_t& last_insert_id_out,
                        std::string& error_out) -> bool {
        if (!statement_allowed(sql)) {
            error_out = "statement shape refused by the guard";
            return false;
        }
        return connection_->execute(sql, params, last_insert_id_out,
                                    error_out);
    };

    // ── 1) ONE transaction for the whole apply ──────────────────────────
    std::string error;
    if (!connection_->begin(error)) {
        std::string rollback_error;
        connection_->rollback(rollback_error);
        return fail(MoonApplyReport::Status::Failed,
                    "transaction begin failed: " + error +
                        (rollback_error.empty()
                             ? std::string()
                             : " (rollback diagnostic: " + rollback_error +
                                   ")"));
    }
    const auto abort = [&]() {
        std::string rollback_error;
        connection_->rollback(rollback_error);
        if (!rollback_error.empty()) {
            report.error += " (rollback diagnostic: " + rollback_error + ")";
        }
    };

    // ── 2) Resolve (or create) the generation_runs row ──────────────────
    std::vector<std::vector<DbValue>> rows;
    if (!run_query(kSelectRun,
                   {DbParam::make_text(request.config.generator_key),
                    DbParam::make_text(request.config.algorithm_version),
                    DbParam::make_integer(static_cast<std::int64_t>(
                        request.config.seed))},
                   rows, error)) {
        abort();
        return fail(MoonApplyReport::Status::Failed,
                    "run lookup failed: " + error);
    }
    // The pinned parameters JSON is the run's identity payload: an
    // existing run with this triple must carry EXACTLY it. Different
    // parameters are a conflict — a changed policy/seed is a NEW run
    // identity, never a silent overwrite (REQ-013-005).
    const std::string parameters = std::format(
        "{{\"algorithm_version\":\"{}\","
        "\"batch_hash\":\"{}\","
        "\"config_identity\":\"{}\","
        "\"policy_version\":\"{}\"}}",
        json_escape(request.config.algorithm_version),
        json_escape(request.result.batch_hash),
        json_escape(config_identity),
        json_escape(request.config.policy_version));

    std::int64_t run_id = 0;
    if (!rows.empty() && !rows[0].empty()) {
        const auto parsed = cell_int(rows[0][0]);
        if (!parsed) {
            abort();
            return fail(MoonApplyReport::Status::Failed,
                        "run lookup returned a non-integer run_id");
        }
        run_id = *parsed;
        rows.clear();
        if (!run_query(kSelectRunParams, {DbParam::make_integer(run_id)},
                       rows, error)) {
            abort();
            return fail(MoonApplyReport::Status::Failed,
                        "run parameters lookup failed: " + error);
        }
        const std::string existing =
            rows.empty() || rows[0].empty()
                ? std::string()
                : (rows[0][0].kind == DbValue::Kind::Null ? std::string()
                                                          : rows[0][0].text);
        if (rows.empty() || rows[0].empty() || existing != parameters) {
            abort();
            return fail(MoonApplyReport::Status::Conflict,
                        std::format(
                            "generation run ({}/{}/{}) already exists with "
                            "different parameters; refusing "
                            "(recorded={}, expected={}); owner review "
                            "required",
                            request.config.generator_key,
                            request.config.algorithm_version,
                            request.config.seed,
                            existing.empty() ? "<none>" : existing,
                            parameters));
        }
    } else {
        std::int64_t inserted = 0;
        if (!run_exec(kInsertRun,
                      {DbParam::make_text(request.config.generator_key),
                       DbParam::make_text(request.config.algorithm_version),
                       DbParam::make_integer(static_cast<std::int64_t>(
                           request.config.seed)),
                       DbParam::make_text(parameters)},
                      inserted, error)) {
            abort();
            return fail(MoonApplyReport::Status::Failed,
                        "generation_runs insert failed: " + error);
        }
        run_id = inserted;
    }
    report.run_id = run_id;

    // ── 3) Per-outcome application (canonical order from the core) ─────
    for (const PlanetMoonOutcome& outcome : request.result.outcomes) {
        const std::string parent_key =
            outcome.system_designation + "/" + outcome.planet_designation;

        // 3a) Resolve the parent planet body (SELECT-only; never created
        //     here). Missing/ambiguous parent fails the apply closed.
        rows.clear();
        if (!run_query(kSelectParent,
                       {DbParam::make_text(outcome.system_designation),
                        DbParam::make_text(outcome.planet_designation)},
                       rows, error)) {
            abort();
            return fail(MoonApplyReport::Status::Failed,
                        "parent lookup failed for '" + parent_key + "': " +
                            error);
        }
        if (rows.size() != 1 || rows[0].size() < 2) {
            abort();
            return fail(
                MoonApplyReport::Status::Failed,
                std::format("parent '{}' resolved to {} row(s) (expected "
                            "exactly 1); refusing",
                            parent_key, rows.size()));
        }
        const auto parent_body = cell_int(rows[0][0]);
        const auto parent_system = cell_int(rows[0][1]);
        if (!parent_body || !parent_system) {
            abort();
            return fail(MoonApplyReport::Status::Failed,
                        "parent lookup returned non-integer cells for '" +
                            parent_key + "'");
        }
        const std::int64_t parent_id = *parent_body;
        const std::int64_t system_id = *parent_system;

        // 3b) Outcome upsert: absent ⇒ insert; identical ⇒ skip;
        //     different ⇒ conflict (never overwritten).
        rows.clear();
        if (!run_query(kSelectOutcome,
                       {DbParam::make_integer(run_id),
                        DbParam::make_integer(parent_id)},
                       rows, error)) {
            abort();
            return fail(MoonApplyReport::Status::Failed,
                        "outcome lookup failed for '" + parent_key + "': " +
                            error);
        }
        const std::string decision = decision_text(outcome.decision);
        const std::int64_t moon_count =
            static_cast<std::int64_t>(outcome.moons.size());
        const std::string reason =
            outcome.decision == MoonOutcomeDecision::Skipped
                ? outcome.reason_code
                : std::string();
        if (!rows.empty()) {
            if (rows[0].size() < 5) {
                abort();
                return fail(MoonApplyReport::Status::Failed,
                            "outcome row has fewer than 5 cells for '" +
                                parent_key + "'");
            }
            const auto existing_decision = cell_text(rows[0][0]);
            const auto existing_reason =
                rows[0][1].kind == DbValue::Kind::Null
                    ? std::optional<std::string>()
                    : cell_text(rows[0][1]);
            const auto existing_count = cell_int(rows[0][2]);
            const auto existing_hash = cell_text(rows[0][3]);
            const auto existing_notes = cell_text(rows[0][4]);
            const bool equal =
                existing_decision && existing_count && existing_hash &&
                existing_notes && *existing_decision == decision &&
                *existing_count == moon_count &&
                *existing_hash == outcome.inputs_hash &&
                *existing_notes == outcome.notes &&
                (reason.empty() ? !existing_reason || existing_reason->empty()
                                : existing_reason &&
                                      *existing_reason == reason);
            if (!equal) {
                abort();
                report.conflicts.push_back(std::format(
                    "outcome conflict for '{}' in run {}: recorded=("
                    "decision={}, reason={}, moon_count={}, inputs_hash="
                    "{}), computed=(decision={}, reason={}, moon_count={}, "
                    "inputs_hash={}); refusing; owner review required",
                    parent_key, run_id,
                    existing_decision ? *existing_decision : "<null>",
                    existing_reason ? *existing_reason : "<null>",
                    existing_count ? *existing_count : -1,
                    existing_hash ? *existing_hash : "<null>", decision,
                    reason.empty() ? "<null>" : reason, moon_count,
                    outcome.inputs_hash));
                return fail(MoonApplyReport::Status::Conflict,
                            "outcome conflict for '" + parent_key + "'");
            }
            ++report.outcomes_skipped;
        } else {
            std::int64_t inserted = 0;
            if (!run_exec(kInsertOutcome,
                          {DbParam::make_integer(run_id),
                           DbParam::make_integer(parent_id),
                           DbParam::make_text(decision),
                           reason.empty() ? DbParam::null()
                                          : DbParam::make_text(reason),
                           DbParam::make_integer(moon_count),
                           DbParam::make_text(outcome.inputs_hash),
                           outcome.notes.empty()
                               ? DbParam::null()
                               : DbParam::make_text(outcome.notes)},
                          inserted, error)) {
                abort();
                return fail(MoonApplyReport::Status::Failed,
                            "outcome insert failed for '" + parent_key +
                                "': " + error);
            }
            ++report.outcomes_written;
        }

        // 3c) Per-moon application (ladder order; deterministic).
        for (const GeneratedMoon& moon : outcome.moons) {
            const std::string local = moon_local_designation(
                outcome.system_designation, moon.designation_number);
            const std::string moon_key = parent_key + "/" + local;

            // Entry recovery unit: (run, moon_seed). The seed is a full
            // 64-bit unsigned value (BIGINT UNSIGNED); binding it through
            // Integer would wrap it negative and MariaDB would reject it
            // (error 1264), so it binds as Kind::UInt64.
            rows.clear();
            if (!run_query(kSelectEntry,
                           {DbParam::make_integer(run_id),
                            DbParam::make_uint64(moon.moon_seed)},
                           rows, error)) {
                abort();
                return fail(MoonApplyReport::Status::Failed,
                            "entry lookup failed for '" + moon_key + "': " +
                                error);
            }
            if (!rows.empty()) {
                if (rows[0].size() < 4) {
                    abort();
                    return fail(MoonApplyReport::Status::Failed,
                                "entry row has fewer than 4 cells for '" +
                                    moon_key + "'");
                }
                const auto entry_id = cell_int(rows[0][0]);
                const auto entry_body = cell_int(rows[0][1]);
                const auto entry_parent = cell_int(rows[0][2]);
                const auto entry_hash = cell_text(rows[0][3]);
                if (!entry_id || !entry_body || !entry_parent || !entry_hash) {
                    abort();
                    return fail(MoonApplyReport::Status::Failed,
                                "entry lookup returned unusable cells for '" +
                                    moon_key + "'");
                }
                if (*entry_hash != moon.canonical_hash ||
                    *entry_parent != parent_id) {
                    abort();
                    report.conflicts.push_back(std::format(
                        "moon entry conflict for '{}' (run {}, moon_seed "
                        "{}): recorded hash/parent disagree with the "
                        "computed canonical identity; refusing; owner "
                        "review required",
                        moon_key, run_id, moon.moon_seed));
                    return fail(MoonApplyReport::Status::Conflict,
                                "moon entry conflict for '" + moon_key + "'");
                }
                // The body must exist and match the entry (integrity).
                rows.clear();
                if (!run_query(kSelectBody,
                               {DbParam::make_integer(system_id),
                                DbParam::make_text(local)},
                               rows, error)) {
                    abort();
                    return fail(MoonApplyReport::Status::Failed,
                                "body lookup failed for '" + moon_key +
                                    "': " + error);
                }
                if (rows.size() != 1 || rows[0].empty()) {
                    abort();
                    return fail(MoonApplyReport::Status::Failed,
                                "moon entry exists but its body row is "
                                "missing or ambiguous for '" +
                                    moon_key + "'");
                }
                const auto body_id = cell_int(rows[0][0]);
                if (!body_id || *body_id != *entry_body) {
                    abort();
                    return fail(MoonApplyReport::Status::Failed,
                                "moon body/entry mismatch for '" + moon_key +
                                    "'");
                }
                ++report.moons_skipped;
                continue; // idempotent skip
            }

            // No entry: the moon designation must be free. A pre-existing
            // body under the same (system, local_designation) is refused —
            // the engine NEVER overwrites an existing body.
            rows.clear();
            if (!run_query(kSelectBody,
                           {DbParam::make_integer(system_id),
                            DbParam::make_text(local)},
                           rows, error)) {
                abort();
                return fail(MoonApplyReport::Status::Failed,
                            "body lookup failed for '" + moon_key + "': " +
                                error);
            }
            if (!rows.empty()) {
                abort();
                report.conflicts.push_back(std::format(
                    "moon body '{}' already exists in system {} without a "
                    "moon_population_entries row for run {}; refusing to "
                    "overwrite; owner review required",
                    moon_key, system_id, run_id));
                return fail(MoonApplyReport::Status::Conflict,
                            "moon body already exists for '" + moon_key + "'");
            }

            // Insert bundle: body → provenance → orbit → entry → warnings.
            std::int64_t inserted = 0;
            if (!run_exec(kInsertBody,
                          {DbParam::make_integer(system_id),
                           DbParam::make_text(local),
                           DbParam::make_text(moon_display_name(
                               outcome.system_designation,
                               moon.designation_number)),
                           DbParam::make_number(moon.mass_kg),
                           DbParam::make_number(moon.radius_m)},
                          inserted, error)) {
                abort();
                return fail(MoonApplyReport::Status::Failed,
                            "moon body insert failed for '" + moon_key +
                                "': " + error);
            }
            const std::int64_t body_id = inserted;
            ++report.bodies_written;

            if (!run_exec(kInsertProvenance,
                          {DbParam::make_integer(body_id),
                           DbParam::make_integer(run_id),
                           DbParam::make_uint64(moon.moon_seed)},
                          inserted, error)) {
                abort();
                return fail(MoonApplyReport::Status::Failed,
                            "moon provenance insert failed for '" + moon_key +
                                "': " + error);
            }
            ++report.provenance_written;

            if (!run_exec(kInsertOrbit,
                          {DbParam::make_integer(body_id),
                           DbParam::make_integer(parent_id),
                           DbParam::make_number(moon.semi_major_axis_m),
                           DbParam::make_number(moon.eccentricity),
                           DbParam::make_number(moon.inclination_deg),
                           DbParam::make_number(moon.lon_asc_node_deg),
                           DbParam::make_number(moon.arg_periapsis_deg),
                           DbParam::make_number(moon.mean_anomaly_at_epoch_deg),
                           DbParam::make_integer(moon.epoch_game_us),
                           DbParam::make_number(moon.mu_m3_s2)},
                          inserted, error)) {
                abort();
                return fail(MoonApplyReport::Status::Failed,
                            "moon orbit insert failed for '" + moon_key +
                                "': " + error);
            }
            ++report.orbits_written;

            std::int64_t entry_id = 0;
            if (!run_exec(kInsertEntry,
                          {DbParam::make_integer(body_id),
                           DbParam::make_integer(run_id),
                           DbParam::make_integer(parent_id),
                           DbParam::make_uint64(moon.moon_seed),
                          DbParam::make_text(request.config.policy_version),
                           DbParam::make_text(config_identity),
                           DbParam::make_text(moon.canonical_hash)},
                          entry_id, error)) {
                abort();
                return fail(MoonApplyReport::Status::Failed,
                            "moon entry insert failed for '" + moon_key +
                                "': " + error);
            }
            ++report.entries_written;

            for (const std::string& code : moon.warnings) {
                const auto severity = warning_severity(code);
                if (!severity) {
                    abort();
                    return fail(MoonApplyReport::Status::Failed,
                                "unknown warning code '" + code + "' for '" +
                                    moon_key + "'; refusing (defect)");
                }
                if (!run_exec(kInsertWarning,
                              {DbParam::make_integer(entry_id),
                               DbParam::make_text(code),
                               DbParam::make_text(std::string(*severity))},
                              inserted, error)) {
                    abort();
                    return fail(MoonApplyReport::Status::Failed,
                                "moon warning insert failed for '" +
                                    moon_key + "' code '" + code + "': " +
                                    error);
                }
                ++report.warnings_written;
            }
        }
    }

    // ── 4) Commit (the ONLY path that makes state visible) ──────────────
    if (!connection_->commit(error)) {
        abort();
        return fail(MoonApplyReport::Status::Failed,
                    "commit failed: " + error);
    }
    report.status = MoonApplyReport::Status::Committed;
    return report;
}

} // namespace kepler::moons
