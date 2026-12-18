// Kepler-1007 deterministic validation test: K1007-012 review classification
// policy (scientific-activation-policy.md §3–§5).
//
// CTest name: kepler_validation_review. ALWAYS registered; PURE offline —
// no database, no network, no environment dependency, no SDK linkage (the
// review_policy module is dependency-free by construction).
//
// Coverage:
//   - clean candidate ⇒ activatable (EL-OK);
//   - lifecycle gate (non-draft ⇒ excluded);
//   - P3 never activates; P2 rung flag handling (OD-4);
//   - element presence/range gates; phase traceability (fail-closed);
//   - inclination frame honesty (observed ⇒ sky, generated ⇒ system_plane);
//   - binding gates (no/ambiguous planet, no/ambiguous star,
//     circumbinary-incomplete routing, single-letter components NOT flagged);
//   - provenance completeness and approximate-μ routing;
//   - warning routing: W-01 subclasses (audit enrichment), W-06, W-05
//     informational-only, unknown codes ⇒ review; warnings NEVER reject;
//   - rule precedence (lifecycle > P3 > hard failure > circumbinary >
//     warnings > rung);
//   - determinism (same input ⇒ same classification + codes);
//   - minimal mu-audit pair scanner.
//
// All checks are explicit result inspections (no assert) and remain active
// in Release.

#include "review/review_policy.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_checks = 0;
int g_failures = 0;

void report(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

#define CHECK(cond) report(static_cast<bool>(cond), #cond)
#define CHECK_MSG(cond, msg) report(static_cast<bool>(cond), msg)

using kepler::review::CandidateInput;
using kepler::review::CandidateResult;
using kepler::review::CandidateWarning;
using kepler::review::Classification;
using kepler::review::classify_candidate;
using kepler::review::has_circumbinary_designation;
using kepler::review::parse_mu_audit_pairs;
namespace reason = kepler::review::reason;
using kepler::review::to_string;

bool has_code(const CandidateResult& result, std::string_view code) {
    for (const std::string& existing : result.reason_codes) {
        if (existing == code) {
            return true;
        }
    }
    return false;
}

// A fully clean, policy-passing P1 candidate (the preflight DB shape).
CandidateInput clean_input() {
    CandidateInput input;
    input.solution_id = 1;
    input.subject_key = "Kepler-0000 b";
    input.solution_key = "pscomppars:k1007-004:Kepler-0000 b";
    input.coherence_status = "coherent";
    input.selected_rung = "P1_derived";
    input.lifecycle_status = "draft";
    input.semi_major_axis_m = 1.5e11;
    input.eccentricity = 0.01;
    input.inclination_deg = 89.9;
    input.lon_asc_node_deg = 45.0;
    input.arg_periapsis_deg = 120.0;
    input.mean_anomaly_at_epoch_deg = 200.0;
    input.epoch_game_us = 0;
    input.mu_m3_s2 = 1.0e20;
    input.mu_source = "derived_from_relative_orbit";
    input.canonical_hash = std::string(64, 'a');
    input.provenance_rows = 8;
    input.inclination_provenance_class = "observed";
    input.inclination_reference_frame = "sky";
    input.mean_anomaly_provenance_class = "derived";
    input.planet_body_id = 10;
    input.planet_body_matches = 1;
    input.star_body_id = 20;
    input.star_count = 1;
    return input;
}

void test_clean_candidate() {
    const CandidateResult result = classify_candidate(clean_input());
    CHECK_MSG(result.classification == Classification::Activatable,
              "clean candidate is activatable");
    CHECK_MSG(has_code(result, reason::kOk), "clean candidate carries EL-OK");
}

void test_lifecycle_gate() {
    CandidateInput input = clean_input();
    input.lifecycle_status = "applied";
    const CandidateResult result = classify_candidate(input);
    CHECK_MSG(result.classification == Classification::Excluded,
              "non-draft is excluded");
    CHECK(has_code(result, reason::kLifecycleNonDraft));

    input.lifecycle_status = "superseded";
    CHECK(classify_candidate(input).classification ==
          Classification::Excluded);
    input.lifecycle_status = "rejected";
    CHECK(classify_candidate(input).classification ==
          Classification::Excluded);

    // Lifecycle beats everything: even a P3 draft-state mismatch excludes.
    input.selected_rung = "P3_deferred";
    const CandidateResult excluded = classify_candidate(input);
    CHECK_MSG(excluded.classification == Classification::Excluded,
              "lifecycle gate precedes rung gate");
    CHECK_MSG(!has_code(excluded, reason::kP3Deferred),
              "excluded candidate does not carry EL-P3-DEFERRED");
}

void test_rung_gates() {
    CandidateInput input = clean_input();
    // P3 never activates — even with otherwise perfect elements.
    input.selected_rung = "P3_deferred";
    const CandidateResult deferred = classify_candidate(input);
    CHECK_MSG(deferred.classification == Classification::Deferred,
              "P3 is deferred");
    CHECK(has_code(deferred, reason::kP3Deferred));

    // P2 with the rung enabled (OD-4 default): activatable, flagged.
    input.selected_rung = "P2_fallback";
    input.p2_rung_enabled = true;
    const CandidateResult p2_on = classify_candidate(input);
    CHECK_MSG(p2_on.classification == Classification::Activatable,
              "P2 enabled is activatable");
    CHECK_MSG(has_code(p2_on, reason::kW03P2Fallback),
              "P2 enabled is flagged WARN-W03-P2-FALLBACK");

    // P2 with the rung disabled: review, never silent activation.
    input.p2_rung_enabled = false;
    const CandidateResult p2_off = classify_candidate(input);
    CHECK_MSG(p2_off.classification == Classification::ReviewRequired,
              "P2 disabled routes to review");
    CHECK(has_code(p2_off, reason::kP2Disabled));

    // Unknown rung is a hard diagnostic failure.
    input.selected_rung = "P9_mystery";
    input.p2_rung_enabled = true;
    const CandidateResult unknown = classify_candidate(input);
    CHECK_MSG(unknown.classification == Classification::Rejected,
              "unknown rung is rejected");
    CHECK(has_code(unknown, reason::kUnknownRung));
}

void test_element_gates() {
    CandidateInput input = clean_input();
    input.eccentricity.reset();
    const CandidateResult missing = classify_candidate(input);
    CHECK_MSG(missing.classification == Classification::Rejected,
              "missing element is rejected");
    CHECK(has_code(missing, reason::kElementsMissing));

    input = clean_input();
    input.eccentricity = 1.0; // ck_sol_e: e < 1
    CHECK(has_code(classify_candidate(input), reason::kElementsRange));

    input = clean_input();
    input.eccentricity = -0.5;
    CHECK(has_code(classify_candidate(input), reason::kElementsRange));

    input = clean_input();
    input.semi_major_axis_m = -1.0; // ck_sol_a: a > 0
    CHECK(has_code(classify_candidate(input), reason::kElementsRange));

    input = clean_input();
    input.mu_m3_s2 = 0.0; // ck_sol_mu: mu > 0
    CHECK(has_code(classify_candidate(input), reason::kElementsRange));

    input = clean_input();
    input.epoch_game_us = -1; // ck_sol_epoch: epoch >= 0
    CHECK(has_code(classify_candidate(input), reason::kElementsRange));

    input = clean_input();
    input.mean_anomaly_at_epoch_deg = 360.0; // ck_sol_m0: M0 < 360
    CHECK(has_code(classify_candidate(input), reason::kElementsRange));

    input = clean_input();
    input.inclination_deg = 181.0;
    CHECK(has_code(classify_candidate(input), reason::kElementsRange));

    // epoch_game_us = 0 is the legal E0 convention, not a failure.
    input = clean_input();
    input.epoch_game_us = 0;
    CHECK_MSG(classify_candidate(input).classification ==
                  Classification::Activatable,
              "epoch_game_us=0 (E0) is legal");
}

void test_phase_gate() {
    // Period alone never determines phase: an untraceable M0 fails closed.
    CandidateInput input = clean_input();
    input.mean_anomaly_provenance_class.reset();
    const CandidateResult untraceable = classify_candidate(input);
    CHECK_MSG(untraceable.classification == Classification::Rejected,
              "untraceable phase is rejected");
    CHECK(has_code(untraceable, reason::kPhaseMissing));

    input.mean_anomaly_provenance_class = "observed"; // not a legal M0 source
    CHECK(has_code(classify_candidate(input), reason::kPhaseMissing));

    // Both legal traceable sources pass.
    input.mean_anomaly_provenance_class = "generated";
    CHECK_MSG(classify_candidate(input).classification ==
                  Classification::Activatable,
              "generated M0 (R-CMP-M0-2) is traceable");
    input.mean_anomaly_provenance_class = "derived";
    CHECK(classify_candidate(input).classification ==
          Classification::Activatable);
}

void test_frame_gate() {
    CandidateInput input = clean_input();
    // Observed inclination must stay sky-frame verbatim.
    input.inclination_reference_frame = "system_plane";
    const CandidateResult conflict = classify_candidate(input);
    CHECK_MSG(conflict.classification == Classification::Rejected,
              "observed sky inclination reinterpreted is rejected");
    CHECK(has_code(conflict, reason::kFrameConflict));

    // Generated inclination must be labelled system_plane.
    input = clean_input();
    input.inclination_provenance_class = "generated";
    input.inclination_reference_frame = "sky";
    CHECK(has_code(classify_candidate(input), reason::kFrameConflict));

    // The honest generated shape passes.
    input.inclination_reference_frame = "system_plane";
    CHECK_MSG(classify_candidate(input).classification ==
                  Classification::Activatable,
              "generated system_plane inclination passes");

    // Fail-closed: frame metadata missing entirely.
    input = clean_input();
    input.inclination_reference_frame.reset();
    CHECK(has_code(classify_candidate(input), reason::kFrameConflict));
}

void test_binding_gates() {
    CandidateInput input = clean_input();
    input.planet_body_id.reset();
    const CandidateResult no_planet = classify_candidate(input);
    CHECK_MSG(no_planet.classification == Classification::Rejected,
              "missing planet body is rejected");
    CHECK(has_code(no_planet, reason::kNoPlanetBody));
    CHECK_MSG(!has_code(no_planet, reason::kAmbiguousPlanet),
              "zero matches is not ambiguity");

    input.planet_body_matches = 2; // two bodies share the designation
    const CandidateResult ambiguous = classify_candidate(input);
    CHECK(has_code(ambiguous, reason::kAmbiguousPlanet));
    CHECK_MSG(!has_code(ambiguous, reason::kNoPlanetBody),
              "ambiguous binding reports ambiguity, not absence");

    input = clean_input();
    input.star_count = 0;
    CHECK(has_code(classify_candidate(input), reason::kNoStar));

    input = clean_input();
    input.star_count = 2;
    CHECK(has_code(classify_candidate(input), reason::kAmbiguousStar));
}

void test_circumbinary() {
    // Designation detection: two-uppercase pair token + planet letter.
    CHECK(has_circumbinary_designation("BEBOP-4 AB b"));
    CHECK(has_circumbinary_designation("2MASS J01033563-5515561 AB b"));
    CHECK(has_circumbinary_designation("KIC-123 AC c"));
    // Single-letter host components are NOT circumbinary markers.
    CHECK(!has_circumbinary_designation("55 Cnc B b"));
    CHECK(!has_circumbinary_designation("16 Cyg B b"));
    CHECK(!has_circumbinary_designation("Kepler-32 b"));
    CHECK(!has_circumbinary_designation("BD-10 3166 b"));
    CHECK(!has_circumbinary_designation("BEBOP-4 b"));
    CHECK(!has_circumbinary_designation("AB b")); // needs a host token
    CHECK(!has_circumbinary_designation(""));
    CHECK(!has_circumbinary_designation("Kepler-1007 b"));

    // Incomplete two-star representation routes to review — never a silent
    // single-star binding, never an invented barycenter.
    CandidateInput input = clean_input();
    input.subject_key = "BEBOP-4 AB b";
    input.solution_key = "pscomppars:k1007-004:BEBOP-4 AB b";
    const CandidateResult circumbinary = classify_candidate(input);
    CHECK_MSG(circumbinary.classification == Classification::ReviewRequired,
              "circumbinary with one star routes to review");
    CHECK(has_code(circumbinary, reason::kCircumbinaryIncomplete));

    // A two-star system without a barycenter body is ambiguous under the
    // single-parent schema (BIND-AMBIGUOUS hard failure) — the binding gate
    // precedes and subsumes the circumbinary review routing.
    input.star_count = 2;
    const CandidateResult two_stars = classify_candidate(input);
    CHECK_MSG(two_stars.classification == Classification::Rejected,
              "two-star system without barycenter is a binding failure");
    CHECK(has_code(two_stars, reason::kAmbiguousStar));
    CHECK_MSG(!has_code(two_stars, reason::kCircumbinaryIncomplete),
              "binding failure precedes circumbinary routing");

    // Hard failures precede the circumbinary routing (policy §5 order).
    input = clean_input();
    input.subject_key = "BEBOP-4 AB b";
    input.eccentricity.reset();
    const CandidateResult hard = classify_candidate(input);
    CHECK_MSG(hard.classification == Classification::Rejected,
              "hard failure precedes circumbinary routing");
    CHECK_MSG(!has_code(hard, reason::kCircumbinaryIncomplete),
              "rejected candidate does not carry the review code");
}

void test_provenance_gates() {
    CandidateInput input = clean_input();
    input.provenance_rows = 7;
    const CandidateResult short_prov = classify_candidate(input);
    CHECK_MSG(short_prov.classification == Classification::Rejected,
              "incomplete provenance is rejected");
    CHECK(has_code(short_prov, reason::kProvIncomplete));

    input = clean_input();
    input.mu_source.reset();
    CHECK(has_code(classify_candidate(input), reason::kProvIncomplete));

    // Approximate mu sources route to review (none exist in the current DB).
    input = clean_input();
    input.mu_source = "generated";
    const CandidateResult generated_mu = classify_candidate(input);
    CHECK_MSG(generated_mu.classification == Classification::ReviewRequired,
              "generated mu routes to review");
    CHECK(has_code(generated_mu, reason::kMuApproximate));

    input.mu_source = "estimated";
    CHECK(classify_candidate(input).classification ==
          Classification::ReviewRequired);

    // Recorded derived sources are the legal, clean shapes.
    input.mu_source = "derived_from_parent_mass";
    CHECK(classify_candidate(input).classification ==
          Classification::Activatable);
    input.mu_source = "catalog_gm";
    CHECK(classify_candidate(input).classification ==
          Classification::Activatable);
}

void test_warning_routing() {
    // W-01 subclasses come from the pinned audit artifact (enrichment).
    struct SubclassCase {
        const char* audit_class;
        std::string_view expected_code;
    };
    const std::vector<SubclassCase> subclasses = {
        {"consistent_within_uncertainty", reason::kW01WithinUncertainty},
        {"explainable_catalog_mismatch_mixed_sources", reason::kW01MixedSource},
        {"explainable_catalog_mismatch_binary_host", reason::kW01BinaryHost},
        {"unresolved", reason::kW01Unresolved},
        {nullptr, reason::kW01Unclassified},
    };
    for (const SubclassCase& subclass : subclasses) {
        CandidateInput input = clean_input();
        input.warnings.push_back(
            CandidateWarning{"W-01", std::nullopt});
        if (subclass.audit_class != nullptr) {
            input.audit_class = subclass.audit_class;
        }
        const CandidateResult result = classify_candidate(input);
        CHECK_MSG(result.classification == Classification::ReviewRequired,
                  "W-01 routes to review");
        CHECK_MSG(has_code(result, subclass.expected_code),
                  "W-01 carries its subclass code");
        // Warnings NEVER reject (REQ-012-002; policy C §7).
        CHECK_MSG(result.classification != Classification::Rejected,
                  "warning never rejects");
    }

    // W-06 low-quality Tperi routes to review.
    CandidateInput input = clean_input();
    input.warnings.push_back(CandidateWarning{"W-06", std::nullopt});
    const CandidateResult w06 = classify_candidate(input);
    CHECK_MSG(w06.classification == Classification::ReviewRequired,
              "W-06 routes to review");
    CHECK(has_code(w06, reason::kW06LowQualityTperi));

    // W-05 alone is informational: it never forces review by itself.
    input = clean_input();
    input.warnings.push_back(CandidateWarning{"W-05", std::nullopt});
    const CandidateResult w05 = classify_candidate(input);
    CHECK_MSG(w05.classification == Classification::Activatable,
              "W-05 alone stays activatable (informational)");
    CHECK(has_code(w05, reason::kW05ZeroUncertainty));

    // W-05 co-occurring with W-01 still routes via W-01.
    input.warnings.push_back(CandidateWarning{"W-01", std::nullopt});
    CHECK(classify_candidate(input).classification ==
          Classification::ReviewRequired);

    // Unknown warning codes fail safe: review, never exclusion.
    input = clean_input();
    input.warnings.push_back(CandidateWarning{"W-99", std::nullopt});
    const CandidateResult unknown = classify_candidate(input);
    CHECK_MSG(unknown.classification == Classification::ReviewRequired,
              "unknown warning routes to review");
    CHECK(has_code(unknown, reason::kUnknownWarning));

    // Multiple warnings accumulate codes.
    input = clean_input();
    input.warnings.push_back(CandidateWarning{"W-01", std::nullopt});
    input.warnings.push_back(CandidateWarning{"W-06", std::nullopt});
    input.audit_class = "unresolved";
    const CandidateResult both = classify_candidate(input);
    CHECK(both.classification == Classification::ReviewRequired);
    CHECK_MSG(has_code(both, reason::kW01Unresolved) &&
                  has_code(both, reason::kW06LowQualityTperi),
              "multiple warning codes accumulate");
}

void test_determinism() {
    CandidateInput input = clean_input();
    input.warnings.push_back(CandidateWarning{"W-01", std::nullopt});
    input.audit_class = "unresolved";
    const CandidateResult first = classify_candidate(input);
    const CandidateResult second = classify_candidate(input);
    CHECK_MSG(first.classification == second.classification,
              "classification is deterministic");
    CHECK_MSG(first.reason_codes == second.reason_codes,
              "reason codes are deterministic");
    CHECK_MSG(first.diagnostics == second.diagnostics,
              "diagnostics are deterministic");
}

void test_to_string() {
    CHECK(to_string(Classification::Activatable) == "activatable");
    CHECK(to_string(Classification::ReviewRequired) == "review_required");
    CHECK(to_string(Classification::Deferred) == "deferred");
    CHECK(to_string(Classification::Rejected) == "rejected");
    CHECK(to_string(Classification::Excluded) == "excluded");
}

void test_audit_pair_scanner() {
    // Shape of the pinned K1007-008 artifact: flat objects with a nested
    // reflinks object and notes array; "planet" precedes "classification".
    const std::string sample = R"([
  {
    "system": "11 UMi",
    "planet": "11 UMi b",
    "rel_diff": 0.35,
    "notes": [],
    "reflinks": {
      "st_mass": "STASSUN_ET_AL__2017"
    },
    "mixed_source": false,
    "classification": "consistent_within_uncertainty"
  },
  {
    "system": "Kepler-32",
    "planet": "Kepler-32 c",
    "notes": ["a note with {braces} and \"quotes\""],
    "classification": "unresolved"
  }
])";
    const auto pairs = parse_mu_audit_pairs(sample);
    CHECK_MSG(pairs.size() == 2, "scanner finds both audit objects");
    if (pairs.size() == 2) {
        CHECK_MSG(pairs[0].first == "11 UMi b", "first planet name");
        CHECK_MSG(pairs[0].second == "consistent_within_uncertainty",
                  "first classification");
        CHECK_MSG(pairs[1].first == "Kepler-32 c", "second planet name");
        CHECK_MSG(pairs[1].second == "unresolved", "second classification");
    }
    CHECK(parse_mu_audit_pairs("").empty());
    CHECK(parse_mu_audit_pairs("[]").empty());
    CHECK(parse_mu_audit_pairs(R"([{"planet": "x b"}])").empty());
}

} // namespace

int main() {
    test_clean_candidate();
    test_lifecycle_gate();
    test_rung_gates();
    test_element_gates();
    test_phase_gate();
    test_frame_gate();
    test_binding_gates();
    test_circumbinary();
    test_provenance_gates();
    test_warning_routing();
    test_determinism();
    test_to_string();
    test_audit_pair_scanner();

    std::cout << "kepler_validation_review: " << g_checks << " checks, "
              << g_failures << " failures\n";
    if (g_failures != 0) {
        std::cout << "KEPLER-1007: review policy validation FAILED\n";
        return EXIT_FAILURE;
    }
    std::cout << "KEPLER-1007: review policy validation verified\n";
    return EXIT_SUCCESS;
}
