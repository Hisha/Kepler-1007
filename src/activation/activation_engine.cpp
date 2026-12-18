// K1007-012 Phase 2: activation engine implementation
// (activation_engine.hpp contract; activation-contract.md). One explicit
// READ COMMITTED transaction, exact-match statement whitelist, ledger-
// classified idempotence, fail-closed everything, zero credentials in any
// diagnostic.

#include "activation/activation_engine.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activation/activation_json.hpp"
#include "catalog/sha256.hpp"

namespace kepler::activation {
namespace {

using catalog::DbParam;
using catalog::DbValue;

// ── The exact statement vocabulary (contract §3.2) ─────────────────────────
// Every statement the engine can ever issue is one of these literals; the
// guard is an exact-match whitelist, so any deviation fails closed.

constexpr std::string_view kSetIsolation =
    "SET TRANSACTION ISOLATION LEVEL READ COMMITTED";

constexpr std::string_view kSelectRun =
    "SELECT run_id FROM generation_runs WHERE generator_key = ? AND "
    "generator_version = ? AND seed = ?";

constexpr std::string_view kSelectBatch =
    "SELECT batch_id, manifest_hash, state FROM orbit_apply_batches WHERE "
    "batch_hash = ?";

constexpr std::string_view kInsertBatch =
    "INSERT INTO orbit_apply_batches (batch_hash, generation_run_id, "
    "manifest_hash, state) VALUES (?, ?, ?, 'writing') ON DUPLICATE KEY "
    "UPDATE batch_id = batch_id";

constexpr std::string_view kSelectSolutionForUpdate =
    "SELECT solution_id, lifecycle_status, canonical_hash, applied_body_id, "
    "dominant_observation_id, semi_major_axis_m, eccentricity, "
    "inclination_deg, lon_asc_node_deg, arg_periapsis_deg, "
    "mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2, mu_source "
    "FROM orbit_solutions WHERE solution_key = ? FOR UPDATE";

constexpr std::string_view kSelectPlanet =
    "SELECT body_id, system_id FROM celestial_bodies WHERE "
    "local_designation = ? AND type_key = 'planet'";

constexpr std::string_view kSelectStars =
    "SELECT COUNT(*), MIN(body_id) FROM celestial_bodies WHERE system_id = ? "
    "AND type_key = 'star'";

constexpr std::string_view kSelectOrbitByBody =
    "SELECT body_id FROM orbits WHERE body_id = ?";

constexpr std::string_view kSelectOrbitContent =
    "SELECT body_id, parent_body_id, semi_major_axis_m, eccentricity, "
    "inclination_deg, lon_asc_node_deg, arg_periapsis_deg, "
    "mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2, mu_source, "
    "orbit_provenance, derived_from_observation_id FROM orbits WHERE "
    "body_id = ?";

constexpr std::string_view kInsertOrbit =
    "INSERT INTO orbits (body_id, parent_body_id, semi_major_axis_m, "
    "eccentricity, inclination_deg, lon_asc_node_deg, arg_periapsis_deg, "
    "mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2, mu_source, "
    "orbit_provenance, derived_from_observation_id) VALUES (?, ?, ?, ?, ?, "
    "?, ?, ?, ?, ?, ?, 'catalog_derived', ?)";

constexpr std::string_view kUpdateSolution =
    "UPDATE orbit_solutions SET lifecycle_status = 'applied', "
    "applied_body_id = ? WHERE solution_id = ? AND lifecycle_status = 'draft' "
    "AND canonical_hash = ?";

constexpr std::string_view kSelectSolutionState =
    "SELECT lifecycle_status, applied_body_id FROM orbit_solutions WHERE "
    "solution_id = ?";

constexpr std::string_view kInsertEntry =
    "INSERT INTO orbit_apply_entries (batch_id, target_kind, target_key, "
    "entry_hash, state) VALUES (?, ?, ?, ?, 'written')";

constexpr std::string_view kSelectEntries =
    "SELECT target_kind, entry_hash FROM orbit_apply_entries WHERE batch_id "
    "= ? AND target_key = ?";

constexpr std::string_view kCommitBatch =
    "UPDATE orbit_apply_batches SET state = 'committed' WHERE batch_id = ?";

// The batch-hash domain separator (persistence.cpp "k1007-batch-v1\n"
// convention): batch_hash = sha256(kActivationDomain + decisions text).
constexpr std::string_view kActivationDomain = "k1007-activation-v1\n";

// ── Small helpers ──────────────────────────────────────────────────────────

std::string sha256_hex(std::string_view text) {
    catalog::Sha256 hasher;
    hasher.update(text.data(), text.size());
    return hasher.hex_digest();
}

std::string codes_csv(const std::vector<std::string>& codes) {
    std::string out;
    for (std::size_t i = 0; i < codes.size(); ++i) {
        if (i != 0) {
            out += ',';
        }
        out += codes[i];
    }
    return out;
}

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

std::optional<double> cell_double(const DbValue& value) {
    if (value.kind == DbValue::Kind::Double) {
        return value.number;
    }
    return std::nullopt;
}

// Deterministic double rendering for the ledger entry hashes (shortest
// round-trip; toolchain-scoped content identity per contract §5).
std::string format_double(double value) { return std::format("{}", value); }

bool mu_source_in_vocabulary(std::string_view text) {
    return text == "catalog_gm" || text == "derived_from_parent_mass" ||
           text == "derived_from_relative_orbit" || text == "generated" ||
           text == "estimated";
}

// The physical element validation (contract §3.3 step 5c): mirrors the
// ck_orbit_* CHECK constraints explicitly, so a violation produces a
// candidate-specific diagnostic instead of a raw DB CHECK error. P3 rows
// (NULL elements) can never pass. `error_out` is prefixed with the subject.
bool validate_solution_elements(const ActivationCandidate& candidate,
                                const std::vector<DbValue>& row,
                                double& semi_major_out, double& ecc_out,
                                double& inc_out, double& node_out,
                                double& argp_out, double& m0_out,
                                std::int64_t& epoch_out, double& mu_out,
                                std::string& mu_source_out,
                                std::string& error_out) {
    const std::string subject = "solution '" + candidate.solution_key + "': ";
    auto require_double = [&](std::size_t column, const char* name,
                              double& out) {
        const auto value = cell_double(row[column]);
        if (!value) {
            error_out = subject + std::string(name) +
                        " is NULL or not a DOUBLE cell (P3-deferred or "
                        "incomplete solution row)";
            return false;
        }
        if (!std::isfinite(*value)) {
            error_out = subject + std::string(name) + " is not finite";
            return false;
        }
        out = *value;
        return true;
    };
    if (!require_double(5, "semi_major_axis_m", semi_major_out) ||
        semi_major_out <= 0.0) {
        if (semi_major_out <= 0.0) {
            error_out = subject + "semi_major_axis_m must be > 0";
        }
        return false;
    }
    if (!require_double(6, "eccentricity", ecc_out) || ecc_out < 0.0 ||
        ecc_out >= 1.0) {
        if (std::isfinite(ecc_out) && (ecc_out < 0.0 || ecc_out >= 1.0)) {
            error_out = subject + "eccentricity must be in [0, 1)";
        }
        return false;
    }
    if (!require_double(7, "inclination_deg", inc_out) || inc_out < 0.0 ||
        inc_out > 180.0) {
        if (std::isfinite(inc_out) && (inc_out < 0.0 || inc_out > 180.0)) {
            error_out = subject + "inclination_deg must be in [0, 180]";
        }
        return false;
    }
    if (!require_double(8, "lon_asc_node_deg", node_out) || node_out < 0.0 ||
        node_out >= 360.0) {
        if (std::isfinite(node_out) && (node_out < 0.0 || node_out >= 360.0)) {
            error_out = subject + "lon_asc_node_deg must be in [0, 360)";
        }
        return false;
    }
    if (!require_double(9, "arg_periapsis_deg", argp_out) || argp_out < 0.0 ||
        argp_out >= 360.0) {
        if (std::isfinite(argp_out) && (argp_out < 0.0 || argp_out >= 360.0)) {
            error_out = subject + "arg_periapsis_deg must be in [0, 360)";
        }
        return false;
    }
    if (!require_double(10, "mean_anomaly_at_epoch_deg", m0_out) ||
        m0_out < 0.0 || m0_out >= 360.0) {
        if (std::isfinite(m0_out) && (m0_out < 0.0 || m0_out >= 360.0)) {
            error_out = subject + "mean_anomaly_at_epoch_deg must be in [0, 360)";
        }
        return false;
    }
    const auto epoch = cell_int(row[11]);
    if (!epoch) {
        error_out = subject + "epoch_game_us is NULL or not an INTEGER cell";
        return false;
    }
    if (*epoch < 0) {
        error_out = subject + "epoch_game_us must be >= 0";
        return false;
    }
    epoch_out = *epoch;
    if (!require_double(12, "mu_m3_s2", mu_out) || mu_out <= 0.0) {
        if (std::isfinite(mu_out) && mu_out <= 0.0) {
            error_out = subject + "mu_m3_s2 must be > 0";
        }
        return false;
    }
    const auto mu_source = cell_text(row[13]);
    if (!mu_source) {
        error_out = subject + "mu_source is NULL or not a text cell";
        return false;
    }
    if (!mu_source_in_vocabulary(*mu_source)) {
        error_out = subject + "mu_source '" + *mu_source +
                    "' is outside the shared V003/V004 vocabulary";
        return false;
    }
    mu_source_out = *mu_source;
    return true;
}

// Canonical ledger identities (contract §5). Toolchain-scoped content
// hashes — distinct from the scientific canonical_hash.
std::string solution_entry_hash(std::string_view solution_key,
                                std::string_view canonical_hash,
                                std::int64_t applied_body_id) {
    std::string text;
    text += "k1007-activation-solution\n";
    text += solution_key;
    text += '\n';
    text += canonical_hash;
    text += '\n';
    text += std::to_string(applied_body_id);
    text += '\n';
    return sha256_hex(text);
}

std::string orbit_entry_hash(std::int64_t body_id, std::int64_t parent_body_id,
                             double semi_major, double ecc, double inc,
                             double node, double argp, double m0,
                             std::int64_t epoch, double mu,
                             std::string_view mu_source,
                             std::optional<std::int64_t> derived_observation) {
    std::string text;
    text += "k1007-activation-orbit\n";
    text += std::to_string(body_id);
    text += '\n';
    text += std::to_string(parent_body_id);
    text += '\n';
    text += format_double(semi_major);
    text += '\n';
    text += format_double(ecc);
    text += '\n';
    text += format_double(inc);
    text += '\n';
    text += format_double(node);
    text += '\n';
    text += format_double(argp);
    text += '\n';
    text += format_double(m0);
    text += '\n';
    text += std::to_string(epoch);
    text += '\n';
    text += format_double(mu);
    text += '\n';
    text += mu_source;
    text += '\n';
    text += "catalog_derived\n";
    text += derived_observation ? std::to_string(*derived_observation)
                                : std::string("null");
    text += '\n';
    return sha256_hex(text);
}

// ── Strict schema parsing ──────────────────────────────────────────────────

bool parse_manifest_candidate(const JsonValue& item, std::size_t index,
                              ReviewManifestCandidate& out,
                              std::string& error_out) {
    const std::string context = "manifest candidate[" + std::to_string(index) + "]";
    if (!check_exact_keys(
            item,
            {"solution_key", "subject_key", "expected_canonical_hash",
             "classification", "reason_codes", "diagnostics", "audit_class",
             "decision", "decision_note"},
            context, error_out)) {
        return false;
    }
    if (!require_nonempty_string(item, "solution_key", out.solution_key,
                                 context, error_out) ||
        !require_nonempty_string(item, "subject_key", out.subject_key,
                                 context, error_out) ||
        !require_nonempty_string(item, "expected_canonical_hash",
                                 out.expected_canonical_hash, context,
                                 error_out) ||
        !require_nonempty_string(item, "classification", out.classification,
                                 context, error_out) ||
        !require_string_array(item, "reason_codes", out.reason_codes, context,
                              error_out)) {
        return false;
    }
    if (!is_sha256_hex(out.expected_canonical_hash)) {
        error_out = context + ": expected_canonical_hash is not 64 lowercase "
                             "hex characters";
        return false;
    }
    // The Phase 1 manifest is the pending owner-review artifact: any filled
    // decision means a foreign/tampered file.
    std::string decision;
    if (!require_string(item, "decision", decision, context, error_out) ||
        decision != "pending") {
        error_out = context + ": decision must be 'pending' (Phase 1 artifact)";
        return false;
    }
    return true;
}

} // namespace

std::string_view to_string(ActivationStatus status) {
    switch (status) {
    case ActivationStatus::Committed:
        return "committed";
    case ActivationStatus::AuthorizationRefused:
        return "authorization-refused";
    case ActivationStatus::Conflict:
        return "conflict";
    case ActivationStatus::Failed:
        return "failed";
    }
    return "unknown";
}

std::string activation_batch_hash(std::string_view decisions_text) {
    return sha256_hex(std::string(kActivationDomain).append(decisions_text));
}

bool parse_review_manifest(std::string_view text, ReviewManifest& out,
                           std::string& error_out) {
    JsonValue root;
    if (!parse_json(text, root, error_out)) {
        return false;
    }
    if (root.kind != JsonKind::Object) {
        error_out = "review manifest: expected a JSON object";
        return false;
    }
    if (!check_exact_keys(
            root,
            {"manifest_version", "assignment", "status", "note",
             "policy_document", "audit_artifact", "snapshot", "database",
             "apply_batch", "p2_rung_enabled", "counts", "state_hash",
             "candidates"},
            "review manifest", error_out)) {
        return false;
    }
    if (!require_int(root, "manifest_version", out.manifest_version,
                     "review manifest", error_out) ||
        out.manifest_version != 1) {
        error_out = "review manifest: manifest_version must be 1";
        return false;
    }
    if (!require_nonempty_string(root, "assignment", out.assignment,
                                 "review manifest", error_out) ||
        out.assignment != "K1007-012") {
        error_out = "review manifest: assignment must be K1007-012";
        return false;
    }
    if (!require_nonempty_string(root, "status", out.status, "review manifest",
                                 error_out)) {
        return false;
    }
    std::string note;
    if (!require_string(root, "note", note, "review manifest", error_out)) {
        return false;
    }
    (void)note;
    if (!require_nonempty_string(root, "state_hash", out.state_hash,
                                 "review manifest", error_out) ||
        !is_sha256_hex(out.state_hash)) {
        error_out = "review manifest: state_hash must be 64 lowercase hex "
                    "characters";
        return false;
    }
    const JsonValue* database =
        require_member(root, "database", "review manifest", error_out);
    if (database == nullptr) {
        return false;
    }
    if (!check_exact_keys(*database, {"name", "pre_live"},
                          "review manifest database", error_out) ||
        !require_nonempty_string(*database, "name", out.database_name,
                                 "review manifest database", error_out)) {
        return false;
    }
    bool pre_live = false;
    if (!require_bool(*database, "pre_live", pre_live,
                      "review manifest database", error_out) ||
        !pre_live) {
        error_out = "review manifest: database must be marked pre_live";
        return false;
    }
    if (!require_bool(root, "p2_rung_enabled", pre_live, "review manifest",
                      error_out)) {
        return false;
    }
    const JsonValue* counts =
        require_member(root, "counts", "review manifest", error_out);
    if (counts == nullptr) {
        return false;
    }
    if (!check_exact_keys(*counts,
                          {"total", "activatable", "review_required",
                           "deferred", "rejected", "excluded"},
                          "review manifest counts", error_out)) {
        return false;
    }
    std::int64_t total = -1;
    if (!require_int(*counts, "total", total, "review manifest counts",
                     error_out)) {
        return false;
    }
    const JsonValue* apply_batch =
        require_member(root, "apply_batch", "review manifest", error_out);
    if (apply_batch == nullptr) {
        return false;
    }
    if (apply_batch->kind == JsonKind::Object) {
        if (!check_exact_keys(*apply_batch,
                              {"batch_hash", "manifest_hash", "state",
                               "generator", "catalog"},
                              "review manifest apply_batch", error_out)) {
            return false;
        }
        out.apply_batch_found = true;
        if (!require_nonempty_string(*apply_batch, "batch_hash",
                                     out.apply_batch_hash,
                                     "review manifest apply_batch",
                                     error_out) ||
            !is_sha256_hex(out.apply_batch_hash)) {
            error_out = "review manifest: apply_batch.batch_hash must be 64 "
                        "lowercase hex characters";
            return false;
        }
        std::string manifest_hash;
        std::string state;
        if (!require_nonempty_string(*apply_batch, "manifest_hash",
                                     manifest_hash,
                                     "review manifest apply_batch",
                                     error_out) ||
            !require_nonempty_string(*apply_batch, "state", state,
                                     "review manifest apply_batch",
                                     error_out)) {
            return false;
        }
        const JsonValue* generator =
            require_member(*apply_batch, "generator",
                           "review manifest apply_batch", error_out);
        if (generator == nullptr) {
            return false;
        }
        if (!check_exact_keys(*generator, {"key", "version", "seed"},
                              "review manifest apply_batch.generator",
                              error_out) ||
            !require_nonempty_string(*generator, "key", out.generator_key,
                                     "review manifest apply_batch.generator",
                                     error_out) ||
            !require_nonempty_string(*generator, "version",
                                     out.generator_version,
                                     "review manifest apply_batch.generator",
                                     error_out) ||
            !require_int(*generator, "seed", out.seed,
                         "review manifest apply_batch.generator", error_out)) {
            return false;
        }
    } // apply_batch == null is tolerated (no batch yet) but the generator
      // triple then stays empty and the gate cross-check fails.

    const JsonValue* candidates =
        require_member(root, "candidates", "review manifest", error_out);
    if (candidates == nullptr) {
        return false;
    }
    if (candidates->kind != JsonKind::Array) {
        error_out = "review manifest: candidates must be an array";
        return false;
    }
    if (static_cast<std::int64_t>(candidates->array.size()) != total) {
        error_out = "review manifest: counts.total does not match the "
                    "candidates array size";
        return false;
    }
    out.candidates.clear();
    out.candidates.reserve(candidates->array.size());
    for (std::size_t i = 0; i < candidates->array.size(); ++i) {
        ReviewManifestCandidate candidate;
        if (!parse_manifest_candidate(candidates->array[i], i, candidate,
                                      error_out)) {
            return false;
        }
        out.candidates.push_back(std::move(candidate));
    }
    return true;
}

std::string compute_manifest_state_hash(const ReviewManifest& manifest) {
    catalog::Sha256 hasher;
    std::string state_text;
    for (const auto& candidate : manifest.candidates) {
        state_text += candidate.solution_key;
        state_text += '|';
        state_text += candidate.expected_canonical_hash;
        state_text += '|';
        state_text += candidate.classification;
        state_text += '|';
        state_text += codes_csv(candidate.reason_codes);
        state_text += '\n';
    }
    hasher.update(state_text.data(), state_text.size());
    return hasher.hex_digest();
}

bool cross_check_decisions_manifest(const ActivationDecisions& decisions,
                                    const ReviewManifest& manifest,
                                    std::string& error_out) {
    // (a) The decisions artifact pins the manifest's state hash; the
    // manifest carries the same value; both must equal the recomputation.
    const std::string recomputed = compute_manifest_state_hash(manifest);
    if (manifest.state_hash != recomputed) {
        error_out = "review manifest state_hash does not match its own "
                    "recomputation (stale or tampered manifest)";
        return false;
    }
    if (decisions.review_manifest_state_hash != recomputed) {
        error_out = "decisions artifact pins a review-manifest state_hash "
                    "that does not match the manifest recomputation "
                    "(pinned=" +
                    decisions.review_manifest_state_hash + ", recomputed=" +
                    recomputed + ")";
        return false;
    }
    // (b) The decisions target run must equal the manifest apply-batch
    // generator triple (the run that produced the drafts).
    if (!manifest.apply_batch_found ||
        manifest.generator_key != decisions.generator_key ||
        manifest.generator_version != decisions.generator_version ||
        manifest.seed != decisions.seed) {
        error_out = "decisions target_run does not match the review "
                    "manifest apply-batch generator triple";
        return false;
    }
    // (c) Complete two-way candidate agreement on the gate fields.
    if (decisions.candidates.size() != manifest.candidates.size()) {
        error_out = "decisions artifact and review manifest disagree on "
                    "candidate count (" +
                    std::to_string(decisions.candidates.size()) + " vs " +
                    std::to_string(manifest.candidates.size()) + ")";
        return false;
    }
    for (std::size_t i = 0; i < decisions.candidates.size(); ++i) {
        const ActivationCandidate& decision = decisions.candidates[i];
        const ReviewManifestCandidate& manifest_item = manifest.candidates[i];
        if (decision.solution_key != manifest_item.solution_key) {
            error_out = "candidate mismatch at index " + std::to_string(i) +
                        ": solution_key differs (decisions=" +
                        decision.solution_key + ", manifest=" +
                        manifest_item.solution_key + ")";
            return false;
        }
        if (decision.expected_canonical_hash !=
            manifest_item.expected_canonical_hash) {
            error_out = "candidate '" + decision.solution_key +
                        "': expected_canonical_hash differs between the "
                        "decisions artifact and the review manifest";
            return false;
        }
        if (decision.classification != manifest_item.classification) {
            error_out = "candidate '" + decision.solution_key +
                        "': classification differs between the decisions "
                        "artifact and the review manifest";
            return false;
        }
        if (decision.reason_codes != manifest_item.reason_codes) {
            error_out = "candidate '" + decision.solution_key +
                        "': reason_codes differ between the decisions "
                        "artifact and the review manifest";
            return false;
        }
    }
    return true;
}

bool parse_activation_decisions(std::string_view text,
                                ActivationDecisions& out,
                                std::string& error_out) {
    JsonValue root;
    if (!parse_json(text, root, error_out)) {
        return false;
    }
    if (root.kind != JsonKind::Object) {
        error_out = "decisions artifact: expected a JSON object";
        return false;
    }
    if (!check_exact_keys(
            root,
            {"decisions_version", "assignment", "status", "authority",
             "review_manifest", "target_run", "counts", "candidates"},
            "decisions artifact", error_out)) {
        return false;
    }
    if (!require_int(root, "decisions_version", out.version,
                     "decisions artifact", error_out) ||
        out.version != 1) {
        error_out = "decisions artifact: decisions_version must be 1";
        return false;
    }
    if (!require_nonempty_string(root, "assignment", out.assignment,
                                 "decisions artifact", error_out) ||
        out.assignment != "K1007-012") {
        error_out = "decisions artifact: assignment must be K1007-012";
        return false;
    }
    if (!require_nonempty_string(root, "status", out.status,
                                 "decisions artifact", error_out)) {
        return false;
    }
    if (!require_nonempty_string(root, "authority", out.authority,
                                 "decisions artifact", error_out)) {
        return false;
    }
    const JsonValue* review_manifest =
        require_member(root, "review_manifest", "decisions artifact",
                       error_out);
    if (review_manifest == nullptr) {
        return false;
    }
    if (!check_exact_keys(*review_manifest, {"path", "sha256", "state_hash"},
                          "decisions review_manifest", error_out) ||
        !require_nonempty_string(*review_manifest, "path",
                                 out.review_manifest_path,
                                 "decisions review_manifest", error_out) ||
        !require_nonempty_string(*review_manifest, "sha256",
                                 out.review_manifest_sha256,
                                 "decisions review_manifest", error_out) ||
        !require_nonempty_string(*review_manifest, "state_hash",
                                 out.review_manifest_state_hash,
                                 "decisions review_manifest", error_out)) {
        return false;
    }
    if (!is_sha256_hex(out.review_manifest_sha256) ||
        !is_sha256_hex(out.review_manifest_state_hash)) {
        error_out = "decisions review_manifest: sha256/state_hash must be 64 "
                    "lowercase hex characters";
        return false;
    }
    const JsonValue* target_run =
        require_member(root, "target_run", "decisions artifact", error_out);
    if (target_run == nullptr) {
        return false;
    }
    if (!check_exact_keys(*target_run,
                          {"generator_key", "generator_version", "seed"},
                          "decisions target_run", error_out) ||
        !require_nonempty_string(*target_run, "generator_key",
                                 out.generator_key, "decisions target_run",
                                 error_out) ||
        !require_nonempty_string(*target_run, "generator_version",
                                 out.generator_version, "decisions target_run",
                                 error_out) ||
        !require_int(*target_run, "seed", out.seed, "decisions target_run",
                     error_out)) {
        return false;
    }
    const JsonValue* counts =
        require_member(root, "counts", "decisions artifact", error_out);
    if (counts == nullptr) {
        return false;
    }
    if (!check_exact_keys(*counts, {"total", "approve", "defer", "reject"},
                          "decisions counts", error_out) ||
        !require_int(*counts, "total", out.count_total, "decisions counts",
                     error_out) ||
        !require_int(*counts, "approve", out.count_approve, "decisions counts",
                     error_out) ||
        !require_int(*counts, "defer", out.count_defer, "decisions counts",
                     error_out) ||
        !require_int(*counts, "reject", out.count_reject, "decisions counts",
                     error_out)) {
        return false;
    }
    const JsonValue* candidates =
        require_member(root, "candidates", "decisions artifact", error_out);
    if (candidates == nullptr) {
        return false;
    }
    if (candidates->kind != JsonKind::Array) {
        error_out = "decisions artifact: candidates must be an array";
        return false;
    }
    if (static_cast<std::int64_t>(candidates->array.size()) != out.count_total) {
        error_out = "decisions artifact: counts.total does not match the "
                    "candidates array size";
        return false;
    }
    out.candidates.clear();
    out.candidates.reserve(candidates->array.size());
    std::int64_t approve = 0;
    std::int64_t defer = 0;
    std::int64_t reject = 0;
    std::string previous_key;
    for (std::size_t i = 0; i < candidates->array.size(); ++i) {
        const JsonValue& item = candidates->array[i];
        const std::string context =
            "decisions candidate[" + std::to_string(i) + "]";
        if (!check_exact_keys(
                item,
                {"solution_key", "subject_key", "expected_canonical_hash",
                 "classification", "reason_codes", "decision",
                 "decision_note"},
                context, error_out)) {
            return false;
        }
        ActivationCandidate candidate;
        if (!require_nonempty_string(item, "solution_key", candidate.solution_key,
                                     context, error_out) ||
            !require_nonempty_string(item, "subject_key", candidate.subject_key,
                                     context, error_out) ||
            !require_nonempty_string(item, "expected_canonical_hash",
                                     candidate.expected_canonical_hash,
                                     context, error_out) ||
            !require_nonempty_string(item, "classification",
                                     candidate.classification, context,
                                     error_out) ||
            !require_string_array(item, "reason_codes", candidate.reason_codes,
                                  context, error_out) ||
            !require_nonempty_string(item, "decision", candidate.decision,
                                     context, error_out) ||
            !require_string(item, "decision_note", candidate.decision_note,
                            context, error_out)) {
            return false;
        }
        if (!is_sha256_hex(candidate.expected_canonical_hash)) {
            error_out = context +
                        ": expected_canonical_hash must be 64 lowercase hex "
                        "characters";
            return false;
        }
        if (candidate.decision != "approve" && candidate.decision != "defer" &&
            candidate.decision != "reject") {
            error_out = context + ": decision must be approve/defer/reject";
            return false;
        }
        if (candidate.decision != "approve" && candidate.decision_note.empty()) {
            error_out = context +
                        ": defer/reject decisions must carry the recorded "
                        "blocker/rationale in decision_note";
            return false;
        }
        if (i != 0 && candidate.solution_key <= previous_key) {
            error_out = context + ": candidates must be sorted ascending by "
                                  "solution_key (deterministic activation "
                                  "order)";
            return false;
        }
        previous_key = candidate.solution_key;
        if (candidate.decision == "approve") {
            ++approve;
        } else if (candidate.decision == "defer") {
            ++defer;
        } else {
            ++reject;
        }
        out.candidates.push_back(std::move(candidate));
    }
    if (approve != out.count_approve || defer != out.count_defer ||
        reject != out.count_reject) {
        error_out = "decisions artifact: counts do not match the candidate "
                    "decisions (declared " +
                    std::to_string(out.count_approve) + "/" +
                    std::to_string(out.count_defer) + "/" +
                    std::to_string(out.count_reject) + ", actual " +
                    std::to_string(approve) + "/" + std::to_string(defer) +
                    "/" + std::to_string(reject) + ")";
        return false;
    }
    return true;
}

// ── Engine ─────────────────────────────────────────────────────────────────

OrbitActivationEngine::OrbitActivationEngine(
    catalog::ICatalogConnection& connection)
    : connection_(&connection) {}

bool OrbitActivationEngine::statement_allowed(std::string_view sql) {
    return sql == kSetIsolation || sql == kSelectRun || sql == kSelectBatch ||
           sql == kInsertBatch || sql == kSelectSolutionForUpdate ||
           sql == kSelectPlanet || sql == kSelectStars ||
           sql == kSelectOrbitByBody || sql == kSelectOrbitContent ||
           sql == kInsertOrbit || sql == kUpdateSolution ||
           sql == kSelectSolutionState || sql == kInsertEntry ||
           sql == kSelectEntries || sql == kCommitBatch;
}

bool OrbitActivationEngine::exec(std::string_view sql,
                                 const std::vector<DbParam>& params,
                                 std::int64_t& last_insert_id_out,
                                 std::string& error_out) {
    if (!statement_allowed(sql)) {
        error_out = "statement guard refused a non-whitelisted statement";
        return false;
    }
    statements_.emplace_back(sql);
    return connection_->execute(sql, params, last_insert_id_out, error_out);
}

bool OrbitActivationEngine::query(std::string_view sql,
                                  const std::vector<DbParam>& params,
                                  std::vector<std::vector<DbValue>>& rows_out,
                                  std::string& error_out) {
    if (!statement_allowed(sql)) {
        error_out = "statement guard refused a non-whitelisted statement";
        return false;
    }
    statements_.emplace_back(sql);
    return connection_->query(sql, params, rows_out, error_out);
}

namespace {

// The locked-solution snapshot the engine works from.
struct LockedSolution {
    std::int64_t solution_id{0};
    std::string lifecycle;
    std::string canonical_hash;
    std::optional<std::int64_t> applied_body_id;
    std::optional<std::int64_t> dominant_observation_id;
    double semi_major{0};
    double ecc{0};
    double inc{0};
    double node{0};
    double argp{0};
    double m0{0};
    std::int64_t epoch{0};
    double mu{0};
    std::string mu_source;
};

} // namespace

ActivationReport OrbitActivationEngine::activate(
    const ActivationDecisions& decisions, std::string_view decisions_text,
    const ActivationAuthorization& authorization) {
    ActivationReport report;

    // ── Authorization gate (REQ-012-004): refused BEFORE any connection
    // use. Zero statements are issued on refusal. ────────────────────────────
    if (!authorization.apply_authorized) {
        report.status = ActivationStatus::AuthorizationRefused;
        report.error =
            "activation refused: explicit operator authorization (--apply) "
            "is required";
        return report;
    }
    if (authorization.approved_decisions_sha256.empty()) {
        report.status = ActivationStatus::AuthorizationRefused;
        report.error =
            "activation refused: an owner-approved decisions identity "
            "(--approved-decisions <sha256>) is required";
        return report;
    }
    const std::string text_sha = sha256_hex(decisions_text);
    if (authorization.approved_decisions_sha256 != text_sha) {
        report.status = ActivationStatus::AuthorizationRefused;
        report.error = std::format(
            "activation refused: approved decisions identity does not match "
            "the decisions file (approved={}, file={})",
            authorization.approved_decisions_sha256, text_sha);
        return report;
    }
    // Defensive re-checks of the artifact identities (the strict parser
    // already guarantees them; a hand-built struct must not slip through).
    if (decisions.version != 1 || decisions.assignment != "K1007-012" ||
        decisions.status != "APPROVED") {
        report.status = ActivationStatus::AuthorizationRefused;
        report.error =
            "activation refused: decisions artifact is not an approved "
            "K1007-012 version-1 artifact";
        return report;
    }

    report.manifest_hash = text_sha;
    report.batch_hash = activation_batch_hash(decisions_text);

    // ── From here the connection is used. One explicit transaction. ────────
    std::string error;
    std::int64_t last_insert_id = 0;

    // READ COMMITTED: every verification read observes the latest committed
    // state so a concurrent/previous committed activation is reconciled
    // (skip), never misread as missing (false conflict). One-shot session
    // setting; the statement runs before begin() on purpose.
    if (!exec(kSetIsolation, {}, last_insert_id, error)) {
        report.status = ActivationStatus::Failed;
        report.error = "isolation setup failed: " + error;
        return report;
    }
    if (!connection_->begin(error)) {
        report.status = ActivationStatus::Failed;
        report.error = "transaction begin failed: " + error;
        return report;
    }

    const auto fail = [&](ActivationStatus status, std::string message) {
        std::string rollback_error;
        if (!connection_->rollback(rollback_error)) {
            // K1007-011 caveat: an explicit rollback can fail under a
            // connection error; the connection close is the backstop.
            message += " (explicit rollback also failed: " + rollback_error +
                       "; connection close is the backstop)";
        }
        report.status = status;
        report.error = std::move(message);
        return false;
    };

    // ── Resolve the target generation run (never created here) ─────────────
    std::vector<std::vector<DbValue>> rows;
    if (!query(kSelectRun,
               {DbParam::make_text(decisions.generator_key),
                DbParam::make_text(decisions.generator_version),
                DbParam::make_integer(decisions.seed)},
               rows, error)) {
        fail(ActivationStatus::Failed, "generation-run lookup failed: " + error);
        return report;
    }
    if (rows.size() != 1 || rows[0].size() != 1) {
        fail(ActivationStatus::Failed,
             std::format("generation run {} {} seed {} not found (expected "
                         "exactly 1 row, got {}); run the universe-populate "
                         "importer/replay first",
                         decisions.generator_key, decisions.generator_version,
                         decisions.seed, rows.size()));
        return report;
    }
    const std::int64_t run_id = rows[0][0].kind == DbValue::Kind::Integer
                                    ? rows[0][0].integer
                                    : -1;
    if (run_id < 0) {
        fail(ActivationStatus::Failed,
             "generation run identity is not an INTEGER cell");
        return report;
    }

    // ── Resolve the activation batch row ────────────────────────────────────
    std::int64_t batch_id = -1;
    if (!query(kSelectBatch, {DbParam::make_text(report.batch_hash)}, rows,
               error)) {
        fail(ActivationStatus::Failed, "batch lookup failed: " + error);
        return report;
    }
    if (rows.empty()) {
        // Concurrency-safe no-op upsert: a concurrently committed row wins;
        // the re-read below verifies its manifest identity.
        if (!exec(kInsertBatch,
                  {DbParam::make_text(report.batch_hash),
                   DbParam::make_integer(run_id),
                   DbParam::make_text(report.manifest_hash)},
                  last_insert_id, error)) {
            fail(ActivationStatus::Failed, "batch insert failed: " + error);
            return report;
        }
        rows.clear();
        if (!query(kSelectBatch, {DbParam::make_text(report.batch_hash)}, rows,
                   error)) {
            fail(ActivationStatus::Failed, "batch re-read failed: " + error);
            return report;
        }
    }
    if (rows.size() != 1 || rows[0].size() != 3) {
        fail(ActivationStatus::Conflict,
             "activation batch row is missing or ambiguous after the upsert");
        return report;
    }
    const auto existing_manifest_hash = cell_text(rows[0][1]);
    if (!existing_manifest_hash ||
        *existing_manifest_hash != report.manifest_hash) {
        fail(ActivationStatus::Conflict,
             std::format("batch_hash {} is reused with a different manifest "
                         "(recorded={}, expected={}) — tamper/drift signal",
                         report.batch_hash,
                         existing_manifest_hash.value_or("<non-text>"),
                         report.manifest_hash));
        return report;
    }
    const auto batch_id_cell = cell_int(rows[0][0]);
    if (!batch_id_cell || *batch_id_cell <= 0) {
        fail(ActivationStatus::Failed,
             "batch identity is not a positive INTEGER cell");
        return report;
    }
    batch_id = *batch_id_cell;

    // ── Per-candidate processing (decisions-file order = sorted
    // solution_key; deferred/rejected candidates touch nothing) ─────────────
    for (const ActivationCandidate& candidate : decisions.candidates) {
        if (candidate.decision == "defer") {
            ++report.deferred;
            continue;
        }
        if (candidate.decision == "reject") {
            ++report.rejected;
            continue;
        }

        // (a) Lock + read the solution row.
        if (!query(kSelectSolutionForUpdate,
                   {DbParam::make_text(candidate.solution_key)}, rows, error)) {
            fail(ActivationStatus::Failed,
                 "solution lock failed for '" + candidate.solution_key +
                     "': " +
                     error);
            return report;
        }
        if (rows.empty()) {
            fail(ActivationStatus::Conflict,
                 "solution '" + candidate.solution_key +
                     "' does not exist (the decisions artifact references a "
                     "missing solution)");
            return report;
        }
        if (rows.size() != 1) {
            fail(ActivationStatus::Conflict,
                 "solution_key '" + candidate.solution_key +
                     "' matched multiple rows (ambiguous key)");
            return report;
        }
        // Snapshot the locked row: `rows` is reused (cleared + refilled) by
        // every subsequent query, so a reference into rows[0] would dangle
        // as soon as the binding/lookup queries run.
        const std::vector<DbValue> row = rows[0];
        if (row.size() != 14) {
            fail(ActivationStatus::Failed,
                 "solution row has " + std::to_string(row.size()) +
                     " cells; expected 14");
            return report;
        }
        LockedSolution solution;
        const auto solution_id = cell_int(row[0]);
        const auto lifecycle = cell_text(row[1]);
        const auto canonical_hash = cell_text(row[2]);
        if (!solution_id || !lifecycle || !canonical_hash) {
            fail(ActivationStatus::Failed,
                 "solution row carries NULL/invalid identity cells for '" +
                     candidate.solution_key + "'");
            return report;
        }
        solution.solution_id = *solution_id;
        solution.lifecycle = *lifecycle;
        solution.canonical_hash = *canonical_hash;
        solution.applied_body_id = cell_int(row[3]);
        solution.dominant_observation_id = cell_int(row[4]);
        if (row[5].kind == DbValue::Kind::Double) {
            solution.semi_major = row[5].number;
        }
        if (row[6].kind == DbValue::Kind::Double) {
            solution.ecc = row[6].number;
        }
        if (row[7].kind == DbValue::Kind::Double) {
            solution.inc = row[7].number;
        }
        if (row[8].kind == DbValue::Kind::Double) {
            solution.node = row[8].number;
        }
        if (row[9].kind == DbValue::Kind::Double) {
            solution.argp = row[9].number;
        }
        if (row[10].kind == DbValue::Kind::Double) {
            solution.m0 = row[10].number;
        }
        if (row[11].kind == DbValue::Kind::Integer) {
            solution.epoch = row[11].integer;
        }
        if (row[12].kind == DbValue::Kind::Double) {
            solution.mu = row[12].number;
        }
        if (const auto mu_source = cell_text(row[13]); mu_source) {
            solution.mu_source = *mu_source;
        }

        // (b) Resolve the binding (REQ-012-005): unique planet body + the
        // system's single-star aggregate. No barycenter invention.
        if (!query(kSelectPlanet, {DbParam::make_text(candidate.subject_key)},
                   rows, error)) {
            fail(ActivationStatus::Failed,
                 "planet binding lookup failed for '" + candidate.subject_key +
                     "': " +
                     error);
            return report;
        }
        if (rows.empty()) {
            fail(ActivationStatus::Conflict,
                 "subject '" + candidate.subject_key +
                     "' is unbound: no planet body with this "
                     "local_designation exists");
            return report;
        }
        if (rows.size() != 1 || rows[0].size() != 2) {
            fail(ActivationStatus::Conflict,
                 "subject '" + candidate.subject_key +
                     "' has an ambiguous planet binding (" +
                 std::to_string(rows.size()) + " matches)");
            return report;
        }
        const auto planet_body = cell_int(rows[0][0]);
        const auto planet_system = cell_int(rows[0][1]);
        if (!planet_body || !planet_system) {
            fail(ActivationStatus::Failed,
                 "planet binding row carries invalid identity cells for '" +
                     candidate.subject_key + "'");
            return report;
        }
        if (!query(kSelectStars, {DbParam::make_integer(*planet_system)},
                   rows, error)) {
            fail(ActivationStatus::Failed,
                 "host-star lookup failed for system " +
                     std::to_string(*planet_system) + ": " + error);
            return report;
        }
        if (rows.size() != 1 || rows[0].size() != 2) {
            fail(ActivationStatus::Failed,
                 "host-star aggregate returned an unexpected shape");
            return report;
        }
        const auto star_count = cell_int(rows[0][0]);
        if (!star_count) {
            fail(ActivationStatus::Failed,
                 "host-star aggregate count is not an INTEGER cell");
            return report;
        }
        if (*star_count == 0) {
            fail(ActivationStatus::Conflict,
                 "system of '" + candidate.subject_key +
                     "' has no host star");
            return report;
        }
        const auto star_body = cell_int(rows[0][1]);
        if (!star_body) {
            fail(ActivationStatus::Conflict,
                 "host-star MIN(body_id) is NULL despite " +
                     std::to_string(*star_count) +
                     " star(s) present (data inconsistency)");
            return report;
        }
        if (*star_count > 1) {
            fail(ActivationStatus::Conflict,
                 "subject '" + candidate.subject_key +
                     "' sits in a multi-star system without a barycenter "
                     "mapping (BIND-AMBIGUOUS); activation refused");
            return report;
        }
        if (*star_body == *planet_body) {
            fail(ActivationStatus::Conflict,
                 "subject '" + candidate.subject_key +
                     "' resolves to itself as host star (ck_orbit_no_self)");
            return report;
        }
        const std::int64_t body_id = *planet_body;
        const std::int64_t parent_body_id = *star_body;

        // (c) Branch on the locked lifecycle state.
        if (solution.lifecycle == "draft") {
            if (solution.canonical_hash != candidate.expected_canonical_hash) {
                fail(ActivationStatus::Conflict,
                     "stale manifest: solution '" + candidate.solution_key +
                         "' canonical_hash " + solution.canonical_hash +
                         " differs from the approved expectation " +
                         candidate.expected_canonical_hash);
                return report;
            }
            double semi_major = 0;
            double ecc = 0;
            double inc = 0;
            double node = 0;
            double argp = 0;
            double m0 = 0;
            std::int64_t epoch = 0;
            double mu = 0;
            std::string mu_source;
            std::string element_error;
            if (!validate_solution_elements(candidate, row, semi_major, ecc,
                                            inc, node, argp, m0, epoch, mu,
                                            mu_source, element_error)) {
                fail(ActivationStatus::Conflict, element_error);
                return report;
            }
            // Orphan/manual orbit guard: never overwrite an existing orbit.
            if (!query(kSelectOrbitByBody, {DbParam::make_integer(body_id)},
                       rows, error)) {
                fail(ActivationStatus::Failed,
                     "orbit lookup failed for body " +
                         std::to_string(body_id) + ": " + error);
                return report;
            }
            if (!rows.empty()) {
                fail(ActivationStatus::Conflict,
                     "body " + std::to_string(body_id) +
                         " already has an orbit row that this draft solution "
                         "did not create (manual/orphan orbit); refusing to "
                         "overwrite");
                return report;
            }
            // INSERT the orbit row (mapping: contract §4).
            if (!exec(kInsertOrbit,
                      {DbParam::make_integer(body_id),
                       DbParam::make_integer(parent_body_id),
                       DbParam::make_number(semi_major),
                       DbParam::make_number(ecc), DbParam::make_number(inc),
                       DbParam::make_number(node), DbParam::make_number(argp),
                       DbParam::make_number(m0),
                       DbParam::make_integer(epoch),
                       DbParam::make_number(mu),
                       DbParam::make_text(mu_source),
                       solution.dominant_observation_id
                           ? DbParam::make_integer(*solution.dominant_observation_id)
                           : DbParam::null()},
                      last_insert_id, error)) {
                fail(ActivationStatus::Failed,
                     "orbit insert failed for '" + candidate.solution_key +
                         "': " +
                         error);
                return report;
            }
            // Flip draft -> applied under the row lock + hash guard.
            if (!exec(kUpdateSolution,
                      {DbParam::make_integer(body_id),
                       DbParam::make_integer(solution.solution_id),
                       DbParam::make_text(candidate.expected_canonical_hash)},
                      last_insert_id, error)) {
                fail(ActivationStatus::Failed,
                     "solution lifecycle update failed for '" +
                         candidate.solution_key +
                         "': " +
                         error);
                return report;
            }
            // Sanity re-read (the interface reports no affected-row count;
            // the lock + guards make the transition deterministic).
            if (!query(kSelectSolutionState,
                       {DbParam::make_integer(solution.solution_id)}, rows,
                       error)) {
                fail(ActivationStatus::Failed,
                     "solution state re-read failed for '" +
                         candidate.solution_key +
                         "': " +
                         error);
                return report;
            }
            if (rows.size() != 1 || rows[0].size() != 2) {
                fail(ActivationStatus::Failed,
                     "solution state re-read returned an unexpected shape");
                return report;
            }
            const auto state_after = cell_text(rows[0][0]);
            const auto body_after = cell_int(rows[0][1]);
            if (!state_after || *state_after != "applied" || !body_after ||
                *body_after != body_id) {
                fail(ActivationStatus::Conflict,
                     "lifecycle transition did not stick for '" +
                         candidate.solution_key + "' (state=" +
                         state_after.value_or("<non-text>") + ", body=" +
                         (body_after ? std::to_string(*body_after)
                                     : std::string("<null>")) +
                         ")");
                return report;
            }
            // Ledger entries (contract §5): solution + orbit identities.
            const std::string solution_hash =
                solution_entry_hash(candidate.solution_key,
                                    candidate.expected_canonical_hash,
                                    body_id);
            const std::string orbit_hash = orbit_entry_hash(
                body_id, parent_body_id, semi_major, ecc, inc, node, argp,
                m0, epoch, mu, mu_source, solution.dominant_observation_id);
            if (!exec(kInsertEntry,
                      {DbParam::make_integer(batch_id),
                       DbParam::make_text("solution"),
                       DbParam::make_text(candidate.subject_key),
                       DbParam::make_text(solution_hash)},
                      last_insert_id, error)) {
                fail(ActivationStatus::Failed,
                     "solution ledger entry failed for '" +
                         candidate.solution_key +
                         "': " +
                         error);
                return report;
            }
            ++report.ledger_entries_written;
            if (!exec(kInsertEntry,
                      {DbParam::make_integer(batch_id),
                       DbParam::make_text("orbit"),
                       DbParam::make_text(candidate.subject_key),
                       DbParam::make_text(orbit_hash)},
                      last_insert_id, error)) {
                fail(ActivationStatus::Failed,
                     "orbit ledger entry failed for '" +
                         candidate.solution_key +
                         "': " +
                         error);
                return report;
            }
            ++report.ledger_entries_written;
            ++report.activated;
            continue;
        }

        if (solution.lifecycle == "applied") {
            // Idempotent reconciliation path: everything must already match.
            if (!solution.applied_body_id ||
                *solution.applied_body_id != body_id) {
                fail(ActivationStatus::Conflict,
                     "binding drift: solution '" + candidate.solution_key +
                         "' is applied to body " +
                         (solution.applied_body_id
                              ? std::to_string(*solution.applied_body_id)
                              : std::string("<null>")) +
                         " but the approved binding resolves to body " +
                         std::to_string(body_id));
                return report;
            }
            if (solution.canonical_hash != candidate.expected_canonical_hash) {
                fail(ActivationStatus::Conflict,
                     "stale manifest: applied solution '" +
                         candidate.solution_key + "' canonical_hash " +
                         solution.canonical_hash +
                         " differs from the approved expectation " +
                         candidate.expected_canonical_hash);
                return report;
            }
            // The orbit row must exist with bit-exact content.
            if (!query(kSelectOrbitContent,
                       {DbParam::make_integer(body_id)}, rows, error)) {
                fail(ActivationStatus::Failed,
                     "orbit content read failed for '" +
                         candidate.solution_key +
                         "': " +
                         error);
                return report;
            }
            if (rows.size() != 1 || rows[0].size() != 13) {
                fail(ActivationStatus::Conflict,
                     "applied solution '" + candidate.solution_key +
                         "' has no well-formed orbit row");
                return report;
            }
            const std::vector<DbValue>& orbit = rows[0];
            const auto orbit_parent = cell_int(orbit[1]);
            const auto orbit_a = cell_double(orbit[2]);
            const auto orbit_e = cell_double(orbit[3]);
            const auto orbit_i = cell_double(orbit[4]);
            const auto orbit_node = cell_double(orbit[5]);
            const auto orbit_argp = cell_double(orbit[6]);
            const auto orbit_m0 = cell_double(orbit[7]);
            const auto orbit_epoch = cell_int(orbit[8]);
            const auto orbit_mu = cell_double(orbit[9]);
            const auto orbit_mu_source = cell_text(orbit[10]);
            const auto orbit_provenance = cell_text(orbit[11]);
            const auto orbit_derived = cell_int(orbit[12]); // NULL-safe
            const bool content_matches = orbit_parent && orbit_a && orbit_e &&
                orbit_i && orbit_node && orbit_argp && orbit_m0 &&
                orbit_epoch && orbit_mu && orbit_mu_source &&
                orbit_provenance &&
                *orbit_parent == parent_body_id &&
                *orbit_a == solution.semi_major &&
                *orbit_e == solution.ecc && *orbit_i == solution.inc &&
                *orbit_node == solution.node && *orbit_argp == solution.argp &&
                *orbit_m0 == solution.m0 && *orbit_epoch == solution.epoch &&
                *orbit_mu == solution.mu && *orbit_mu_source == solution.mu_source &&
                *orbit_provenance == "catalog_derived" &&
                orbit_derived == solution.dominant_observation_id;
            if (!content_matches) {
                fail(ActivationStatus::Conflict,
                     "orbit content for applied solution '" +
                         candidate.solution_key +
                         "' diverges from the approved mapping (manual "
                         "tamper or drift)");
                return report;
            }
            // Both ledger entries must exist with matching hashes.
            if (!query(kSelectEntries,
                       {DbParam::make_integer(batch_id),
                        DbParam::make_text(candidate.subject_key)},
                       rows, error)) {
                fail(ActivationStatus::Failed,
                     "ledger entry read failed for '" +
                         candidate.solution_key +
                         "': " +
                         error);
                return report;
            }
            std::optional<std::string> seen_solution_hash;
            std::optional<std::string> seen_orbit_hash;
            for (const std::vector<DbValue>& entry : rows) {
                if (entry.size() != 2) {
                    fail(ActivationStatus::Failed,
                         "ledger entry row has an unexpected shape");
                    return report;
                }
                const auto kind = cell_text(entry[0]);
                const auto hash = cell_text(entry[1]);
                if (!kind || !hash) {
                    fail(ActivationStatus::Failed,
                         "ledger entry carries invalid cells");
                    return report;
                }
                if (*kind == "solution") {
                    seen_solution_hash = *hash;
                } else if (*kind == "orbit") {
                    seen_orbit_hash = *hash;
                }
            }
            const std::string expected_solution_hash =
                solution_entry_hash(candidate.solution_key,
                                    candidate.expected_canonical_hash,
                                    body_id);
            const std::string expected_orbit_hash = orbit_entry_hash(
                body_id, parent_body_id, solution.semi_major, solution.ecc,
                solution.inc, solution.node, solution.argp, solution.m0,
                solution.epoch, solution.mu, solution.mu_source,
                solution.dominant_observation_id);
            if (!seen_solution_hash || *seen_solution_hash != expected_solution_hash ||
                !seen_orbit_hash || *seen_orbit_hash != expected_orbit_hash) {
                fail(ActivationStatus::Conflict,
                     "ledger divergence for applied solution '" +
                         candidate.solution_key +
                         "' (entries missing or hashes differ)");
                return report;
            }
            ++report.already_applied;
            continue;
        }

        // Any other lifecycle (reviewed/approved/superseded/rejected) is a
        // manual/review conflict — never overwritten (REQ-012-004).
        fail(ActivationStatus::Conflict,
             "lifecycle conflict: solution '" + candidate.solution_key +
                 "' is '" + solution.lifecycle +
                 "', not draft/applied (manual/review state; refusing to "
                 "overwrite)");
        return report;
    }

    // ── Batch state transition + commit ─────────────────────────────────────
    if (!exec(kCommitBatch, {DbParam::make_integer(batch_id)}, last_insert_id,
              error)) {
        fail(ActivationStatus::Failed, "batch commit-state update failed: " + error);
        return report;
    }
    if (!connection_->commit(error)) {
        report.status = ActivationStatus::Failed;
        report.error = "transaction commit failed: " + error;
        return report;
    }
    report.status = ActivationStatus::Committed;
    return report;
}

} // namespace kepler::activation
