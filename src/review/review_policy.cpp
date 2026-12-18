// K1007-012 Phase 1: deterministic classification rules (policy §5).

#include "review/review_policy.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace kepler::review {
namespace {

std::string_view audit_to_reason(std::string_view audit_class) {
    if (audit_class == "consistent_within_uncertainty") {
        return reason::kW01WithinUncertainty;
    }
    if (audit_class == "explainable_catalog_mismatch_mixed_sources") {
        return reason::kW01MixedSource;
    }
    if (audit_class == "explainable_catalog_mismatch_binary_host") {
        return reason::kW01BinaryHost;
    }
    if (audit_class == "unresolved") {
        return reason::kW01Unresolved;
    }
    return reason::kW01Unclassified;
}

void add_diagnostics(std::vector<std::string>& diagnostics,
                     const CandidateInput& input) {
    std::ostringstream oss;
    oss << "subject_key=" << input.subject_key
        << "; solution_key=" << input.solution_key
        << "; rung=" << input.selected_rung
        << "; coherence=" << input.coherence_status
        << "; lifecycle=" << input.lifecycle_status;
    diagnostics.push_back(oss.str());
}

bool elements_present(const CandidateInput& input) {
    return input.semi_major_axis_m && input.eccentricity &&
           input.inclination_deg && input.lon_asc_node_deg &&
           input.arg_periapsis_deg && input.mean_anomaly_at_epoch_deg &&
           input.epoch_game_us && input.mu_m3_s2;
}

// ck_sol_*/ck_orbit_* domains (migrations V003/V004).
bool elements_in_range(const CandidateInput& input) {
    auto finite = [](double v) { return std::isfinite(v); };
    if (!finite(*input.semi_major_axis_m) || *input.semi_major_axis_m <= 0.0 ||
        *input.semi_major_axis_m >= 1e30) {
        return false;
    }
    if (!finite(*input.eccentricity) || *input.eccentricity < 0.0 ||
        *input.eccentricity >= 1.0) {
        return false;
    }
    if (!finite(*input.inclination_deg) || *input.inclination_deg < 0.0 ||
        *input.inclination_deg > 180.0) {
        return false;
    }
    auto angle = [](double v) {
        return std::isfinite(v) && v >= 0.0 && v < 360.0;
    };
    if (!angle(*input.lon_asc_node_deg) || !angle(*input.arg_periapsis_deg) ||
        !angle(*input.mean_anomaly_at_epoch_deg)) {
        return false;
    }
    if (!finite(*input.mu_m3_s2) || *input.mu_m3_s2 <= 0.0) {
        return false;
    }
    return *input.epoch_game_us >= 0;
}

} // namespace

std::string_view to_string(Classification classification) {
    switch (classification) {
    case Classification::Activatable:
        return "activatable";
    case Classification::ReviewRequired:
        return "review_required";
    case Classification::Deferred:
        return "deferred";
    case Classification::Rejected:
        return "rejected";
    case Classification::Excluded:
        return "excluded";
    }
    return "unknown";
}

bool has_circumbinary_designation(std::string_view subject_key) {
    // Tokenize on ASCII space. A circumbinary designation ends with
    //   <space><2 uppercase letters><space><single lowercase planet letter>
    // e.g. "BEBOP-4 AB b". Single-uppercase host components ("55 Cnc B b",
    // "16 Cyg B b") are NOT circumbinary markers.
    const auto is_space = [](char c) { return c == ' '; };
    std::vector<std::string_view> tokens;
    std::size_t pos = 0;
    while (pos < subject_key.size()) {
        while (pos < subject_key.size() && is_space(subject_key[pos])) {
            ++pos;
        }
        const std::size_t start = pos;
        while (pos < subject_key.size() && !is_space(subject_key[pos])) {
            ++pos;
        }
        if (pos > start) {
            tokens.push_back(subject_key.substr(start, pos - start));
        }
    }
    if (tokens.size() < 3) {
        return false;
    }
    const std::string_view pair = tokens[tokens.size() - 2];
    const std::string_view planet = tokens.back();
    if (pair.size() != 2) {
        return false;
    }
    const bool pair_upper =
        (pair[0] >= 'A' && pair[0] <= 'Z') && (pair[1] >= 'A' && pair[1] <= 'Z');
    const bool planet_letter = planet.size() == 1 && planet[0] >= 'a' &&
                               planet[0] <= 'z';
    return pair_upper && planet_letter;
}

CandidateResult classify_candidate(const CandidateInput& input) {
    CandidateResult result;

    // Rule 1 (V7): only uncommitted drafts enter the activation pass.
    if (input.lifecycle_status != "draft") {
        result.classification = Classification::Excluded;
        result.reason_codes.emplace_back(reason::kLifecycleNonDraft);
        result.diagnostics.push_back(
            "lifecycle_status='" + input.lifecycle_status + "' is not draft");
        return result;
    }

    // Rule 2 (V8): P3 never activates, regardless of any other evidence.
    if (input.selected_rung == "P3_deferred") {
        result.classification = Classification::Deferred;
        result.reason_codes.emplace_back(reason::kP3Deferred);
        add_diagnostics(result.diagnostics, input);
        return result;
    }

    // Rule 3 (V1–V6): hard validation failures.
    bool hard_failure = false;
    if (!elements_present(input)) {
        hard_failure = true;
        result.reason_codes.emplace_back(reason::kElementsMissing);
    }
    if (elements_present(input) && !elements_in_range(input)) {
        hard_failure = true;
        result.reason_codes.emplace_back(reason::kElementsRange);
    }
    // V2: phase must be present AND traceable (reported Tperi or explicitly
    // generated); period alone never determines phase. Fail-closed: an
    // untraceable or unrecorded phase source is a validation failure.
    if (input.mean_anomaly_at_epoch_deg) {
        const bool traceable =
            input.mean_anomaly_provenance_class &&
            (*input.mean_anomaly_provenance_class == "derived" ||
             *input.mean_anomaly_provenance_class == "generated");
        if (!traceable) {
            hard_failure = true;
            result.reason_codes.emplace_back(reason::kPhaseMissing);
        }
    }
    // V4: inclination frame honesty (observed => sky verbatim; generated =>
    // system_plane; never reinterpret sky as system-plane to force use).
    // Fail-closed: provenance class and frame must both be present and agree.
    if (input.inclination_provenance_class || input.inclination_reference_frame) {
        const bool observed =
            input.inclination_provenance_class &&
            *input.inclination_provenance_class == "observed";
        const bool generated =
            input.inclination_provenance_class &&
            *input.inclination_provenance_class == "generated";
        const bool frame_ok = observed
                                  ? input.inclination_reference_frame &&
                                        *input.inclination_reference_frame == "sky"
                                  : generated
                                        ? input.inclination_reference_frame &&
                                              *input.inclination_reference_frame ==
                                                  "system_plane"
                                        : false;
        if (!frame_ok) {
            hard_failure = true;
            result.reason_codes.emplace_back(reason::kFrameConflict);
        }
    }
    // V5: binding — no invented bodies, unambiguous parent.
    if (!input.planet_body_id) {
        hard_failure = true;
        result.reason_codes.emplace_back(
            input.planet_body_matches > 1 ? reason::kAmbiguousPlanet
                                          : reason::kNoPlanetBody);
    }
    if (input.star_count == 0) {
        hard_failure = true;
        result.reason_codes.emplace_back(reason::kNoStar);
    } else if (input.star_count > 1) {
        hard_failure = true;
        result.reason_codes.emplace_back(reason::kAmbiguousStar);
    }
    // V6: provenance completeness (8 element rows) and mu source recorded.
    if (input.provenance_rows != 8) {
        hard_failure = true;
        result.reason_codes.emplace_back(reason::kProvIncomplete);
    }
    if (!input.mu_source || input.mu_source->empty()) {
        hard_failure = true;
        result.reason_codes.emplace_back(reason::kProvIncomplete);
    }
    const bool mu_approximate =
        input.mu_source && (*input.mu_source == "generated" ||
                            *input.mu_source == "estimated");
    if (hard_failure) {
        result.classification = Classification::Rejected;
        add_diagnostics(result.diagnostics, input);
        return result;
    }

    // Rule 4: circumbinary subjects without a complete two-star representation
    // route to review — binding to one component alone would silently
    // misrepresent the host, and inventing a barycenter body is forbidden.
    if (has_circumbinary_designation(input.subject_key) && input.star_count < 2) {
        result.classification = Classification::ReviewRequired;
        result.reason_codes.emplace_back(reason::kCircumbinaryIncomplete);
        result.diagnostics.push_back(
            "subject designation states a binary-pair (circumbinary) host but "
            "the system holds " +
            std::to_string(input.star_count) + " star body(ies)");
        add_diagnostics(result.diagnostics, input);
        return result;
    }

    // Rule 5: warnings route to owner review; never automatic exclusion.
    bool warning_review = false;
    if (mu_approximate) {
        result.reason_codes.emplace_back(reason::kMuApproximate);
        warning_review = true;
    }
    for (const CandidateWarning& warning : input.warnings) {
        if (warning.code == "W-01") {
            result.reason_codes.emplace_back(
                audit_to_reason(input.audit_class ? *input.audit_class
                                                  : std::string{}));
            warning_review = true;
        } else if (warning.code == "W-06") {
            result.reason_codes.emplace_back(reason::kW06LowQualityTperi);
            warning_review = true;
        } else if (warning.code == "W-05") {
            // Informational co-diagnostic (zero-uncertainty report); never
            // standalone review routing (policy §4).
            result.reason_codes.emplace_back(reason::kW05ZeroUncertainty);
        } else {
            result.reason_codes.emplace_back(reason::kUnknownWarning);
            warning_review = true;
        }
    }
    if (warning_review) {
        result.classification = Classification::ReviewRequired;
        add_diagnostics(result.diagnostics, input);
        return result;
    }

    // Rule 6 (V8): P2 rung handling under the OD-4 run configuration.
    if (input.selected_rung == "P2_fallback") {
        if (!input.p2_rung_enabled) {
            result.classification = Classification::ReviewRequired;
            result.reason_codes.emplace_back(reason::kP2Disabled);
            add_diagnostics(result.diagnostics, input);
            return result;
        }
        result.classification = Classification::Activatable;
        result.reason_codes.emplace_back(reason::kOk);
        result.reason_codes.emplace_back(reason::kW03P2Fallback);
        add_diagnostics(result.diagnostics, input);
        return result;
    }
    if (input.selected_rung != "P0_observed" &&
        input.selected_rung != "P1_derived") {
        result.classification = Classification::Rejected;
        result.reason_codes.emplace_back(reason::kUnknownRung);
        add_diagnostics(result.diagnostics, input);
        return result;
    }

    // Rule 7: clean candidate — eligible for manifest approval (not approved).
    result.classification = Classification::Activatable;
    result.reason_codes.emplace_back(reason::kOk);
    add_diagnostics(result.diagnostics, input);
    return result;
}

std::vector<std::pair<std::string, std::string>>
parse_mu_audit_pairs(std::string_view json_text) {
    // Minimal targeted scanner: in the pinned artifact each object carries
    // exactly one "planet" string field and one "classification" string
    // field, planet first. No escapes occur inside these values; a value
    // containing a backslash or quote pair is skipped defensively.
    std::vector<std::pair<std::string, std::string>> pairs;
    const auto find_field = [](std::string_view text, std::size_t from,
                               std::string_view key, std::string& value_out,
                               std::size_t& pos_out) -> bool {
        const std::string needle = "\"" + std::string(key) + "\"";
        std::size_t at = text.find(needle, from);
        while (at != std::string_view::npos) {
            std::size_t colon = text.find(':', at + needle.size());
            if (colon == std::string_view::npos) {
                return false;
            }
            std::size_t quote_open = text.find('"', colon + 1);
            if (quote_open == std::string_view::npos) {
                return false;
            }
            std::size_t quote_close = text.find('"', quote_open + 1);
            while (quote_close != std::string_view::npos &&
                   text[quote_close - 1] == '\\') {
                quote_close = text.find('"', quote_close + 1);
            }
            if (quote_close == std::string_view::npos) {
                return false;
            }
            value_out = std::string(text.substr(quote_open + 1,
                                                quote_close - quote_open - 1));
            pos_out = quote_close;
            return true;
        }
        return false;
    };
    std::size_t cursor = 0;
    while (true) {
        std::size_t planet_end = 0;
        std::string next_planet;
        const bool have_planet =
            find_field(json_text, cursor, "planet", next_planet, planet_end);
        if (!have_planet) {
            break;
        }
        std::string classification;
        std::size_t class_end = 0;
        const bool have_class =
            find_field(json_text, planet_end, "classification", classification,
                       class_end);
        if (have_class) {
            pairs.emplace_back(std::move(next_planet), std::move(classification));
            cursor = class_end;
        } else {
            cursor = planet_end;
        }
    }
    return pairs;
}

} // namespace kepler::review
