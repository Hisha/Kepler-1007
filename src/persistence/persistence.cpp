// K1007-010: row DTO mapping + deterministic identity implementation
// (persistence.hpp contract). Pure: no I/O, no database, no clock, no
// locale (std::format shortest-round-trip doubles only).

#include "persistence/persistence.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <set>
#include <string_view>
#include <utility>

#include "catalog/sha256.hpp"
#include "generation/canonical.hpp"

namespace kepler::persistence {
namespace {

constexpr std::string_view kSolutionHashPrefix = "k1007-solution-v1";
constexpr std::string_view kManifestPrefix = "k1007-manifest-v1";
constexpr std::string_view kBatchPrefix = "k1007-batch-v1";
constexpr std::string_view kEntryPrefix = "k1007-entry-v1";

std::string sha256_of(std::string_view text) {
    return catalog::Sha256::hex_of(std::string(text));
}

bool is_hex64(std::string_view text) {
    if (text.size() != 64) {
        return false;
    }
    for (const char c : text) {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        if (!ok) {
            return false;
        }
    }
    return true;
}

// Doubles render shortest-round-trip (locale-independent), same rendering
// rule as the canonical text contract (generation/canonical.hpp).
std::string format_opt_double(const std::optional<double>& value) {
    if (!value.has_value()) {
        return "<none>";
    }
    return std::format("{}", *value);
}

std::string format_opt_text(const std::optional<std::string>& value) {
    return value.has_value() ? *value : std::string("<none>");
}

std::string format_opt_int(const std::optional<std::int64_t>& value) {
    if (!value.has_value()) {
        return "<none>";
    }
    return std::to_string(*value);
}

// Fail-closed value validators (mirror of the V004 CHECK family / R6).
bool finite_in(double value, double lo, double hi, bool lo_inclusive,
               bool hi_inclusive) {
    if (!std::isfinite(value)) {
        return false;
    }
    return (lo_inclusive ? value >= lo : value > lo) &&
           (hi_inclusive ? value <= hi : value < hi);
}

// First flag-token match for the W-code vocabulary; unknown tokens are
// errors (never silently dropped).
bool starts_with(std::string_view text, std::string_view prefix) {
    return text.substr(0, prefix.size()) == prefix;
}

// Splits "token: detail" (flag shape from the completion core).
void split_flag(const std::string& flag, std::string& token,
                std::string& detail) {
    const std::size_t colon = flag.find(':');
    if (colon == std::string::npos) {
        token = flag;
        return;
    }
    token = flag.substr(0, colon);
    std::string_view rest(flag.data() + colon + 1, flag.size() - colon - 1);
    std::size_t begin = rest.find_first_not_of(" \t");
    if (begin == std::string_view::npos) {
        return;
    }
    std::size_t end = rest.find_last_not_of(" \t");
    detail.assign(rest.substr(begin, end - begin + 1));
}

} // namespace

// ── RunIdentity ─────────────────────────────────────────────────────────────

bool RunIdentity::valid() const {
    if (generator_key.empty() || generator_key.size() > 64) {
        return false;
    }
    if (generator_version.empty() || generator_version.size() > 32) {
        return false;
    }
    if (!is_hex64(config_identity) || !is_hex64(snapshot_sha256)) {
        return false;
    }
    if (snapshot_bytes == 0) {
        return false;
    }
    if (catalog_version.empty() || catalog_version.size() > 64) {
        return false;
    }
    if (source_key.empty() || source_key.size() > 64) {
        return false;
    }
    if (solution_namespace.empty() || solution_namespace.size() > 120) {
        // 120 leaves room for ':' + a 128-byte subject within 255.
        return false;
    }
    return true;
}

std::string RunIdentity::canonical_text() const {
    std::string text;
    text += std::format("generator_key={}\n", generator_key);
    text += std::format("generator_version={}\n", generator_version);
    text += std::format("seed={}\n", seed);
    text += std::format("config_identity={}\n", config_identity);
    text += std::format("snapshot_sha256={}\n", snapshot_sha256);
    text += std::format("snapshot_bytes={}\n", snapshot_bytes);
    text += std::format("catalog_version={}\n", catalog_version);
    text += std::format("source_key={}\n", source_key);
    text += std::format("solution_namespace={}\n", solution_namespace);
    return text;
}

// ── Row canonical texts (fixed field order; identity algorithm) ────────────

std::string canonical_text(const SolutionRow& row) {
    std::string text;
    text += std::format("subject_key={}\n", row.subject_key);
    text += std::format("solution_key={}\n", row.solution_key);
    text += std::format("coherence_status={}\n", row.coherence_status);
    text += std::format("selected_rung={}\n", row.selected_rung);
    text += std::format("semi_major_axis_m={}\n",
                        format_opt_double(row.semi_major_axis_m));
    text += std::format("eccentricity={}\n",
                        format_opt_double(row.eccentricity));
    text += std::format("inclination_deg={}\n",
                        format_opt_double(row.inclination_deg));
    text += std::format("lon_asc_node_deg={}\n",
                        format_opt_double(row.lon_asc_node_deg));
    text += std::format("arg_periapsis_deg={}\n",
                        format_opt_double(row.arg_periapsis_deg));
    text += std::format("mean_anomaly_at_epoch_deg={}\n",
                        format_opt_double(row.mean_anomaly_at_epoch_deg));
    text += std::format("epoch_game_us={}\n", format_opt_int(row.epoch_game_us));
    text += std::format("mu_m3_s2={}\n", format_opt_double(row.mu_m3_s2));
    text += std::format("mu_source={}\n", format_opt_text(row.mu_source));
    text += std::format("dominant_observation_key={}\n",
                        format_opt_text(row.dominant_observation_key));
    text += std::format("canonical_hash={}\n", row.canonical_hash);
    return text;
}

std::string canonical_text(const ProvenanceRow& row) {
    std::string text;
    text += std::format("element_key={}\n", row.element_key);
    text += std::format("provenance_class={}\n", row.provenance_class);
    text += std::format("source_observation_key={}\n",
                        format_opt_text(row.source_observation_key));
    text += std::format("formula_id={}\n", format_opt_text(row.formula_id));
    text += std::format("reference_frame={}\n", row.reference_frame);
    text += std::format("assumption_note={}\n",
                        format_opt_text(row.assumption_note));
    text += std::format("uncertainty_double={}\n",
                        format_opt_double(row.uncertainty));
    text += std::format("uncertainty_kind={}\n",
                        format_opt_text(row.uncertainty_kind));
    return text;
}

std::string canonical_text(const WarningRow& row) {
    std::string text;
    text += std::format("warning_code={}\n", row.warning_code);
    text += std::format("severity={}\n", row.severity);
    text += std::format("inputs_summary={}\n",
                        format_opt_text(row.inputs_summary));
    return text;
}

std::string canonical_text(const EligibilityRow& row) {
    std::string text;
    text += std::format("hostname={}\n", row.hostname);
    text += std::format("decision={}\n", row.decision);
    text += std::format("reason_code={}\n", format_opt_text(row.reason_code));
    text += std::format("reason_detail={}\n",
                        format_opt_text(row.reason_detail));
    text += std::format("basis_hash={}\n", row.basis_hash);
    text += std::format("policy_version={}\n", row.policy_version);
    return text;
}

std::string solution_entry_hash(const SolutionRow& row) {
    return sha256_of(std::format("{}\n{}", kEntryPrefix,
                                 canonical_text(row)));
}

std::string provenance_entry_hash(const ProvenanceRow& row) {
    return sha256_of(std::format("{}\n{}\n", kEntryPrefix,
                                 canonical_text(row)));
}

std::string warning_entry_hash(const WarningRow& row) {
    return sha256_of(std::format("{}\n{}\n", kEntryPrefix,
                                 canonical_text(row)));
}

std::string eligibility_entry_hash(const EligibilityRow& row) {
    return sha256_of(std::format("{}\n{}\n", kEntryPrefix,
                                 canonical_text(row)));
}

std::string run_entry_hash(const RunIdentity& run) {
    return sha256_of(std::format("{}\n{}", kEntryPrefix, run.canonical_text()));
}

bool known_mu_source(std::string_view value) {
    // One vocabulary shared by V003 orbits.mu_source and V004
    // orbit_solutions.mu_source (migration-proposal §2 / current-state
    // inventory). Anything else fails closed (T-12).
    static constexpr std::string_view kVocabulary[] = {
        "catalog_gm", "derived_from_parent_mass",
        "derived_from_relative_orbit", "generated", "estimated",
    };
    for (const std::string_view candidate : kVocabulary) {
        if (value == candidate) {
            return true;
        }
    }
    return false;
}

// ── Draft -> bundle mapping ────────────────────────────────────────────────

MapResult map_draft_to_bundle(const generation::OrbitDraft& draft,
                              const RunIdentity& run, SolutionBundle& out,
                              std::string& error_out) {
    out = SolutionBundle{};
    if (!run.valid()) {
        error_out = "run identity is invalid (identity fields missing or "
                    "out of contract)";
        return {false, error_out};
    }

    // Subject identity: the catalog pl_name designation, verbatim.
    if (draft.planet.empty() || draft.planet.size() > 128) {
        error_out = std::format(
            "draft subject identity '{}' is empty or exceeds 128 bytes "
            "(subject_key VARCHAR(128))",
            draft.planet);
        return {false, error_out};
    }

    // Content-addressed identity: sha256 over the run identity + the
    // canonical draft text (which includes every provenance line). No
    // wall-clock, no DB-assigned id — deterministic by construction.
    SolutionRow row;
    row.subject_key = draft.planet;
    row.solution_key = std::format("{}:{}", run.solution_namespace,
                                   draft.planet);
    if (row.solution_key.size() > 255) {
        error_out = std::format(
            "solution_key '{}' exceeds 255 bytes (solution namespace + "
            "subject_key must fit VARCHAR(255))",
            row.solution_key);
        return {false, error_out};
    }
    row.canonical_hash = sha256_of(std::format(
        "{}\n{}\n{}", kSolutionHashPrefix, run.canonical_text(),
        generation::canonical_text(draft)));

    if (draft.state == generation::DraftState::Blocked) {
        // Stage-2 gate: zero Blocked drafts may reach persistence (§13).
        error_out = std::format(
            "draft '{}' is Blocked ({}): blocked drafts never persist "
            "(stage-2 validate gate)",
            draft.planet, draft.reason);
        return {false, error_out};
    }

    if (draft.state == generation::DraftState::Uncompleted) {
        // P3_deferred: NO element values (never fabricated data; the
        // ck_sol_p3_null CHECK requires all element columns NULL).
        row.selected_rung = "P3_deferred";
        row.coherence_status = "incomplete";
        out.solution = row;
        return {true, {}};
    }

    // ── Completed draft ────────────────────────────────────────────────────
    if (draft.elements.size() != generation::kElementKeys.size()) {
        error_out = std::format(
            "draft '{}' has {} element provenance records; a Completed "
            "draft must carry exactly 8 (kElementKeys)",
            draft.planet, draft.elements.size());
        return {false, error_out};
    }

    // Rung from the provenance-class mix (policy ladder P0–P3).
    bool any_observed = false;
    bool any_derived = false;
    bool any_generated_or_estimated = false;
    for (const generation::ElementProvenance& element : draft.elements) {
        switch (element.provenance_class) {
        case generation::ProvenanceClass::Observed:
            any_observed = true;
            break;
        case generation::ProvenanceClass::Derived:
            any_derived = true;
            break;
        case generation::ProvenanceClass::Generated:
        case generation::ProvenanceClass::Estimated:
            any_generated_or_estimated = true;
            break;
        }
    }
    if (any_observed && !any_derived && !any_generated_or_estimated) {
        row.selected_rung = "P0_observed";
    } else if (any_derived) {
        row.selected_rung = "P1_derived";
    } else {
        row.selected_rung = "P2_fallback";
    }

    // Coherence status from the deterministic flag set.
    bool mu_mismatch = false;
    bool any_flag = false;
    for (const std::string& flag : draft.flags) {
        any_flag = true;
        if (starts_with(flag, "mu_crosscheck_mismatch")) {
            mu_mismatch = true;
        }
    }
    if (!any_flag) {
        row.coherence_status = "coherent";
    } else if (mu_mismatch) {
        row.coherence_status = "mixed_source";
    } else {
        row.coherence_status = "incomplete";
    }

    // Element values: VERBATIM carry (no frame conversion ever — a sky
    // inclination stays a sky inclination, OD-5) with R6 range validation.
    row.semi_major_axis_m = draft.semi_major_axis_m;
    row.eccentricity = draft.eccentricity;
    row.inclination_deg = draft.inclination_deg;
    row.lon_asc_node_deg = draft.lon_asc_node_deg;
    row.arg_periapsis_deg = draft.arg_periapsis_deg;
    row.mean_anomaly_at_epoch_deg = draft.mean_anomaly_at_epoch_deg;
    row.epoch_game_us = draft.epoch_game_us;
    row.mu_m3_s2 = draft.mu_m3_s2;
    row.mu_source = draft.mu_source;
    if (!draft.dominant_observation_key.empty()) {
        row.dominant_observation_key = draft.dominant_observation_key;
    }

    if (!finite_in(*row.semi_major_axis_m, 0.0, std::numeric_limits<double>::max(),
                   false, true)) {
        error_out = std::format(
            "draft '{}' semi_major_axis_m={} violates a > 0 finite",
            draft.planet, draft.semi_major_axis_m);
        return {false, error_out};
    }
    if (!finite_in(*row.eccentricity, 0.0, 1.0, true, false)) {
        error_out = std::format("draft '{}' eccentricity={} violates 0 <= e < 1",
                                draft.planet, draft.eccentricity);
        return {false, error_out};
    }
    if (!finite_in(*row.inclination_deg, 0.0, 180.0, true, true)) {
        error_out = std::format("draft '{}' inclination_deg={} violates "
                                "0 <= i <= 180",
                                draft.planet, draft.inclination_deg);
        return {false, error_out};
    }
    for (const auto* angle : {&row.lon_asc_node_deg, &row.arg_periapsis_deg,
                              &row.mean_anomaly_at_epoch_deg}) {
        if (!finite_in(**angle, 0.0, 360.0, true, false)) {
            error_out = std::format("draft '{}' angle {} violates [0, 360)",
                                    draft.planet, **angle);
            return {false, error_out};
        }
    }
    if (*row.epoch_game_us < 0) {
        error_out = std::format("draft '{}' epoch_game_us={} violates >= 0",
                                draft.planet, *row.epoch_game_us);
        return {false, error_out};
    }
    if (!finite_in(*row.mu_m3_s2, 0.0, std::numeric_limits<double>::max(),
                   false, true)) {
        error_out = std::format("draft '{}' mu_m3_s2={} violates mu > 0 finite",
                                draft.planet, draft.mu_m3_s2);
        return {false, error_out};
    }
    // mu_source vocabulary (one vocabulary with orbits.mu_source); unknown
    // tokens fail closed — no row is ever written for them (T-12).
    if (!known_mu_source(row.mu_source.value_or(""))) {
        error_out = std::format(
            "draft '{}' mu_source='{}' is not in the orbits.mu_source "
            "vocabulary (catalog_gm | derived_from_parent_mass | "
            "derived_from_relative_orbit | generated | estimated)",
            draft.planet, row.mu_source.value_or(""));
        return {false, error_out};
    }

    // Per-element provenance: shape + OD-5 sky-frame CHECK + lengths.
    for (const generation::ElementProvenance& element : draft.elements) {
        ProvenanceRow prow;
        prow.subject_key = draft.planet;
        prow.element_key = element.element_key;

        bool key_known = false;
        for (const char* known : generation::kElementKeys) {
            if (prow.element_key == known) {
                key_known = true;
                break;
            }
        }
        if (!key_known) {
            error_out = std::format(
                "draft '{}' provenance element_key '{}' is not one of the 8 "
                "kElementKeys",
                draft.planet, prow.element_key);
            return {false, error_out};
        }

        prow.provenance_class =
            std::string(generation::to_string(element.provenance_class));
        prow.reference_frame =
            std::string(generation::to_string(element.reference_frame));
        prow.source_observation_key = element.source_observation_key;
        prow.formula_id = element.formula_id;
        prow.assumption_note = element.assumption_note;
        prow.uncertainty = element.uncertainty;
        prow.uncertainty_kind = element.uncertainty_kind;

        if (!element.valid_shape()) {
            error_out = std::format(
                "draft '{}' provenance '{}' has class '{}' without the "
                "required source/formula reference (ck_oep shape violated)",
                draft.planet, prow.element_key, prow.provenance_class);
            return {false, error_out};
        }
        // OD-5 / ck_oep_sky_i: 'sky' is legitimate ONLY for the inclination
        // observable; a sky frame on any other element is a data corruption
        // signal and fails closed. There is NO conversion path anywhere.
        if (prow.reference_frame == "sky" &&
            prow.element_key != "inclination_deg") {
            error_out = std::format(
                "draft '{}' provenance '{}' carries reference_frame 'sky'; "
                "only inclination_deg may be sky-frame (OD-5 / ck_oep_sky_i)",
                draft.planet, prow.element_key);
            return {false, error_out};
        }
        if (prow.source_observation_key.has_value() &&
            prow.source_observation_key->size() > 255) {
            error_out = std::format(
                "draft '{}' provenance '{}' source_observation_key exceeds "
                "255 bytes",
                draft.planet, prow.element_key);
            return {false, error_out};
        }
        if (prow.formula_id.has_value() && prow.formula_id->size() > 64) {
            error_out = std::format(
                "draft '{}' provenance '{}' formula_id exceeds 64 bytes",
                draft.planet, prow.element_key);
            return {false, error_out};
        }
        if (prow.assumption_note.has_value() &&
            prow.assumption_note->size() > 255) {
            error_out = std::format(
                "draft '{}' provenance '{}' assumption_note exceeds 255 "
                "bytes",
                draft.planet, prow.element_key);
            return {false, error_out};
        }
        if (prow.uncertainty_kind.has_value() &&
            prow.uncertainty_kind->size() > 32) {
            error_out = std::format(
                "draft '{}' provenance '{}' uncertainty_kind exceeds 32 "
                "bytes",
                draft.planet, prow.element_key);
            return {false, error_out};
        }
        out.provenance.push_back(std::move(prow));
    }

    // Scientific warnings: the stable flag vocabulary maps onto W-codes;
    // unknown tokens are errors (never silently dropped).
    for (const std::string& flag : draft.flags) {
        WarningRow wrow;
        wrow.subject_key = draft.planet;
        std::string token;
        std::string detail;
        split_flag(flag, token, detail);
        if (starts_with(flag, "mu_crosscheck_mismatch")) {
            wrow.warning_code = "W-01";
            wrow.severity = "warn";
        } else if (starts_with(flag, "low_quality_tperi")) {
            wrow.warning_code = "W-06";
            wrow.severity = "warn";
        } else if (starts_with(flag, "normalization_guard")) {
            // R-STB-04 activation is a bug: recorded at error severity.
            wrow.warning_code = "normalization_guard";
            wrow.severity = "error";
        } else {
            error_out = std::format(
                "draft '{}' carries unknown warning flag token '{}' — the "
                "W-code vocabulary (W-01..W-06, normalization_guard) is "
                "closed; unknown tokens fail closed",
                draft.planet, token);
            return {false, error_out};
        }
        if (!detail.empty()) {
            if (detail.size() > 512) {
                error_out = std::format(
                    "draft '{}' warning '{}' summary exceeds 512 bytes; "
                    "silent truncation is prohibited",
                    draft.planet, wrow.warning_code);
                return {false, error_out};
            }
            wrow.inputs_summary = std::move(detail);
        }
        out.warnings.push_back(std::move(wrow));
    }

    out.solution = row;
    return {true, {}};
}

MapResult map_eligibility_record(const generation::EligibilityRecord& record,
                                 EligibilityRow& out, std::string& error_out) {
    out = EligibilityRow{};
    if (record.hostname.empty() || record.hostname.size() > 128) {
        error_out = std::format(
            "eligibility hostname '{}' is empty or exceeds 128 bytes",
            record.hostname);
        return {false, error_out};
    }
    out.hostname = record.hostname;
    switch (record.decision) {
    case generation::EligibilityDecision::Eligible:
        out.decision = "eligible";
        break;
    case generation::EligibilityDecision::Excluded:
        out.decision = "excluded";
        break;
    }
    if (!record.reason_code.empty()) {
        if (record.reason_code.size() > 64) {
            error_out = std::format(
                "eligibility '{}' reason_code exceeds 64 bytes",
                record.hostname);
            return {false, error_out};
        }
        out.reason_code = record.reason_code;
    }
    if (out.decision == "excluded" && !out.reason_code.has_value()) {
        // ck_elig_excluded_shape: excluded rows must carry a reason code.
        error_out = std::format(
            "eligibility '{}' is excluded without a reason_code "
            "(ck_elig_excluded_shape)",
            record.hostname);
        return {false, error_out};
    }
    if (!record.reason_detail.empty()) {
        if (record.reason_detail.size() > 255) {
            error_out = std::format(
                "eligibility '{}' reason_detail exceeds 255 bytes",
                record.hostname);
            return {false, error_out};
        }
        out.reason_detail = record.reason_detail;
    }
    if (!is_hex64(record.basis_hash)) {
        error_out = std::format(
            "eligibility '{}' basis_hash '{}' is not 64 lowercase hex "
            "characters",
            record.hostname, record.basis_hash);
        return {false, error_out};
    }
    out.basis_hash = record.basis_hash;
    if (record.policy_version.empty() || record.policy_version.size() > 32) {
        error_out = std::format(
            "eligibility '{}' policy_version '{}' is empty or exceeds 32 "
            "bytes",
            record.hostname, record.policy_version);
        return {false, error_out};
    }
    out.policy_version = record.policy_version;
    return {true, {}};
}

MapResult build_manifest(const RunIdentity& run,
                         const std::vector<generation::OrbitDraft>& drafts,
                         const generation::EligibilityResult& eligibility,
                         ApplyManifest& out, std::string& error_out) {
    out = ApplyManifest{};
    if (!run.valid()) {
        error_out = "run identity is invalid (identity fields missing or "
                    "out of contract)";
        return {false, error_out};
    }
    out.run = run;

    for (const generation::OrbitDraft& draft : drafts) {
        SolutionBundle bundle;
        std::string error;
        const MapResult mapped = map_draft_to_bundle(draft, run, bundle, error);
        if (!mapped.ok) {
            error_out = std::move(error);
            return {false, error_out};
        }
        if (!out.bundles.empty() &&
            bundle.solution.subject_key <= out.bundles.back().solution.subject_key) {
            error_out = std::format(
                "draft subjects are not strictly ascending at '{}' "
                "(canonical order required; duplicates or disorder are "
                "rejected)",
                bundle.solution.subject_key);
            return {false, error_out};
        }
        out.bundles.push_back(std::move(bundle));
    }

    for (const generation::EligibilityRecord& record : eligibility.decisions) {
        EligibilityRow row;
        std::string error;
        const MapResult mapped =
            map_eligibility_record(record, row, error);
        if (!mapped.ok) {
            error_out = std::move(error);
            return {false, error_out};
        }
        if (!out.eligibility.empty() &&
            row.hostname <= out.eligibility.back().hostname) {
            error_out = std::format(
                "eligibility hostnames are not strictly ascending at '{}' "
                "(canonical order required)",
                row.hostname);
            return {false, error_out};
        }
        out.eligibility.push_back(std::move(row));
    }

    // Canonical manifest text: run identity + one line per solution
    // (content hash covers the draft's element + provenance text) +
    // warning + eligibility lines. Fixed order; part of the identity.
    std::string text;
    text += std::format("{}\n", kManifestPrefix);
    text += run.canonical_text();
    for (const SolutionBundle& bundle : out.bundles) {
        text += std::format("solution {} {}\n", bundle.solution.subject_key,
                            bundle.solution.canonical_hash);
        for (const WarningRow& warning : bundle.warnings) {
            text += std::format("warning {} {}\n", warning.subject_key,
                                warning.warning_code);
        }
    }
    for (const EligibilityRow& row : out.eligibility) {
        text += std::format("eligibility {} {}\n", row.hostname, row.decision);
    }

    out.manifest_hash = sha256_of(text);
    out.batch_hash =
        sha256_of(std::format("{}\n{}", kBatchPrefix, text));
    return {true, {}};
}

} // namespace kepler::persistence
