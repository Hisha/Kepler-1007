#pragma once

// K1007-012 Phase 1: deterministic scientific eligibility classification
// (REQ-012-002/003; `scientific-activation-policy.md` §3–§5).
//
// Pure policy module: classification depends ONLY on the database state
// collected in CandidateInput (plus, optionally, the pinned K1007-008
// audit subclass used for report enrichment). No database, no SDK, no
// file I/O here — offline testable (kepler_validation_review).
//
// Hard rules preserved from the approved upstream policy:
//   - P3 never activates (EL-P3-DEFERRED).
//   - Warnings route to owner review; they are NEVER automatic rejection
//     (REQ-012-002; K1007-009 policy C §7).
//   - Missing identity/phase/frame data blocks the candidate with a
//     diagnostic; bodies are never invented (REQ-012-005).
//   - Classification is not approval: the manifest decision starts pending
//     and activation stays behind the REQ-012-004 gate.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kepler::review {

enum class Classification {
    Activatable,    // passes every gate; eligible for manifest approval
    ReviewRequired, // unresolved scientific diagnostic; owner must decide
    Deferred,       // P3 rung or owner deferral; never activates
    Rejected,       // hard validation failure (diagnostic, not punitive)
    Excluded,       // not in the activation pass (e.g. non-draft lifecycle)
};

std::string_view to_string(Classification classification);

// Stable reason-code vocabulary (policy §3–§5). The manifest and the
// candidate report consume exactly these strings.
namespace reason {
inline constexpr std::string_view kOk = "EL-OK";
inline constexpr std::string_view kP3Deferred = "EL-P3-DEFERRED";
inline constexpr std::string_view kP2Disabled = "EL-P2-DISABLED";
inline constexpr std::string_view kUnknownRung = "EL-UNKNOWN-RUNG";
inline constexpr std::string_view kLifecycleNonDraft = "LIFECYCLE-NON-DRAFT";
inline constexpr std::string_view kElementsMissing = "VAL-ELEMENTS-MISSING";
inline constexpr std::string_view kElementsRange = "VAL-ELEMENTS-RANGE";
inline constexpr std::string_view kPhaseMissing = "VAL-PHASE-MISSING";
inline constexpr std::string_view kEpochMissing = "VAL-EPOCH-MISSING";
inline constexpr std::string_view kFrameConflict = "VAL-FRAME-CONFLICT";
inline constexpr std::string_view kNoPlanetBody = "BIND-NO-PLANET-BODY";
inline constexpr std::string_view kAmbiguousPlanet = "BIND-AMBIGUOUS-PLANET";
inline constexpr std::string_view kNoStar = "BIND-NO-STAR";
inline constexpr std::string_view kAmbiguousStar = "BIND-AMBIGUOUS";
inline constexpr std::string_view kCircumbinaryIncomplete =
    "BIND-CIRCUMBINARY-INCOMPLETE";
inline constexpr std::string_view kProvIncomplete = "PROV-INCOMPLETE";
inline constexpr std::string_view kW01MixedSource = "WARN-W01-MIXED-SOURCE";
inline constexpr std::string_view kW01BinaryHost = "WARN-W01-BINARY-HOST";
inline constexpr std::string_view kW01Unresolved = "WARN-W01-UNRESOLVED";
inline constexpr std::string_view kW01WithinUncertainty =
    "WARN-W01-WITHIN-UNCERTAINTY";
inline constexpr std::string_view kW01Unclassified = "WARN-W01-UNCLASSIFIED";
inline constexpr std::string_view kW05ZeroUncertainty =
    "WARN-W05-ZERO-UNCERTAINTY";
inline constexpr std::string_view kW06LowQualityTperi =
    "WARN-W06-LOW-QUALITY-TPERI";
inline constexpr std::string_view kMuApproximate = "WARN-MU-APPROXIMATE";
inline constexpr std::string_view kW03P2Fallback = "WARN-W03-P2-FALLBACK";
inline constexpr std::string_view kUnknownWarning = "WARN-UNKNOWN";
} // namespace reason

// One orbit_scientific_warnings row for the candidate (V006 shape).
struct CandidateWarning {
    std::string code;                          // W-01 … W-06 vocabulary
    std::optional<std::string> inputs_summary; // diagnostic detail (<= 512)
};

// The complete database state the classifier consumes for one draft.
struct CandidateInput {
    std::int64_t solution_id{0}; // informational only; identity is the key
    std::string subject_key;     // catalog pl_name identity (canonical part)
    std::string solution_key;    // "<namespace>:<subject_key>" canonical id
    std::string coherence_status; // coherent | mixed_source | incomplete
    std::string selected_rung;    // P0_observed | P1_derived | P2_fallback
                                  // | P3_deferred
    std::string lifecycle_status; // draft | reviewed | approved | applied |
                                  // superseded | rejected
    std::optional<double> semi_major_axis_m;
    std::optional<double> eccentricity;
    std::optional<double> inclination_deg;
    std::optional<double> lon_asc_node_deg;
    std::optional<double> arg_periapsis_deg;
    std::optional<double> mean_anomaly_at_epoch_deg;
    std::optional<std::int64_t> epoch_game_us;
    std::optional<double> mu_m3_s2;
    std::optional<std::string> mu_source;
    std::string canonical_hash; // V004 content identity (64 hex)
    std::int64_t provenance_rows{0}; // orbit_element_provenance count (want 8)
    std::optional<std::string>
        inclination_provenance_class; // observed | generated (V4 frame check)
    std::optional<std::string> inclination_reference_frame; // sky|system_plane
    std::optional<std::string>
        mean_anomaly_provenance_class; // derived (R-CMP-M0-1) | generated
                                       // (R-CMP-M0-2); V2 phase traceability
    std::optional<std::int64_t> planet_body_id; // unique planet body, if any
    std::int64_t planet_body_matches{0}; // planet-body matches for the key
    std::optional<std::int64_t> star_body_id;   // sole star of the system
    std::int64_t star_count{0}; // star bodies in the planet's system
    std::vector<CandidateWarning> warnings;
    std::optional<std::string>
        audit_class; // K1007-008 subclass (enrichment; never routing by itself)
    bool p2_rung_enabled{true}; // OD-4 run configuration (P2 rung switch)
};

struct CandidateResult {
    Classification classification{Classification::Excluded};
    std::vector<std::string> reason_codes; // stable vocabulary above
    std::vector<std::string> diagnostics;  // human-readable detail (bounded)
};

// True when the subject designation states a circumbinary orbit of a
// multi-component pair ("… AB b", "… AC b", "… BC b" — a two-uppercase-letter
// component token directly before the planet letter). Single-letter component
// designations ("55 Cnc B b", "16 Cyg B b") are NOT circumbinary markers.
bool has_circumbinary_designation(std::string_view subject_key);

// Extracts (planet, classification) pairs from the flat K1007-008
// mu-classification.json artifact (read-only enrichment; never routing by
// itself). Within each object the "planet" field precedes the single
// "classification" field; pairs are returned in file order. Deliberately a
// minimal targeted scanner, not a general JSON parser.
std::vector<std::pair<std::string, std::string>>
parse_mu_audit_pairs(std::string_view json_text);

// Applies the policy §5 ordered rules to one candidate. Deterministic and
// pure: identical input always yields identical classification + codes.
CandidateResult classify_candidate(const CandidateInput& input);

} // namespace kepler::review
