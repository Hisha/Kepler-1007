#pragma once

// K1007-007: observed-orbit completion drafts (REQ-007-003/004/005).
//
// Implements K1007-006 generation-rules §2 (R-CMP-A1/A2/A3, P1/P3, E1/E2,
// I1/I2, OM1, W1, M0-1/M0-2, EP1, MU1/MU2, PROV, REC) as pure functions of
// (catalog inputs, config, seed). Data priority governs every rule:
// preserve observations > derive from observations > generate plausible
// assumptions. No rule replaces an observed value.
//
// Per-property provenance (R10 / reference-frame §4): every completed
// element carries an ElementProvenance record shape-identical to the
// proposed `orbit_element_provenance` DDL (schema-review §6.3), including
// the four-way observed/derived/estimated/generated class and the reference
// frame (sky / system_plane / unspecified-completion). The tables are
// deliberately NOT created (assignment §1).
//
// State bookkeeping (§2.5): Completed / Uncompleted (fail-closed, no scale
// element) / Blocked (unexpected data condition — validation failure,
// unexpected unit). Excluded systems (eligibility stage) produce no drafts
// at all; their planets are covered by the eligibility decision records.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "generation/config.hpp"
#include "generation/eligibility.hpp"
#include "generation/observations.hpp"

namespace kepler::generation {

// ── Provenance vocabulary (mirrors the proposed DDL enums exactly) ────────

enum class ProvenanceClass { Observed, Derived, Estimated, Generated };
enum class ReferenceFrame { NotApplicable, Sky, SystemPlane, UnspecifiedCompletion };

// Stable string tokens (canonical text + future DB enum values).
std::string_view to_string(ProvenanceClass value);
std::string_view to_string(ReferenceFrame value);

// The eight `orbits` element columns (schema-review §6.3 element_key ENUM).
inline constexpr std::array<const char*, 8> kElementKeys = {
    "semi_major_axis_m",       "eccentricity",
    "inclination_deg",         "lon_asc_node_deg",
    "arg_periapsis_deg",       "mean_anomaly_at_epoch_deg",
    "epoch_game_us",           "mu_m3_s2",
};

// Per-element provenance record (future `orbit_element_provenance` row).
struct ElementProvenance {
    std::string element_key;
    ProvenanceClass provenance_class{ProvenanceClass::Generated};
    std::optional<std::string> source_observation_key; // required when observed
    std::optional<std::string> formula_id;             // required when derived
    ReferenceFrame reference_frame{ReferenceFrame::NotApplicable};
    std::optional<std::string> assumption_note;
    std::optional<double> uncertainty;
    std::optional<std::string> uncertainty_kind;

    // Shape CHECKs mirroring the DDL (ck_oep_observed/derived/generated):
    //   observed  => source observation key required;
    //   derived   => formula id required (a derived row MAY also carry its
    //                primary input observation key, as the DDL permits);
    //   generated/estimated => neither source nor formula.
    bool valid_shape() const {
        if (provenance_class == ProvenanceClass::Observed) {
            return source_observation_key.has_value() &&
                   !source_observation_key->empty();
        }
        if (provenance_class == ProvenanceClass::Derived) {
            return formula_id.has_value() && !formula_id->empty();
        }
        return !source_observation_key.has_value() && !formula_id.has_value();
    }
};

// ── Stable reason codes for draft states ──────────────────────────────────

inline constexpr const char* kReasonNoScaleElement = "no_scale_element";
inline constexpr const char* kReasonElementValidation = "element_validation";
// kReasonUnexpectedUnit / kReasonHostMassUnavailable: shared with
// eligibility.hpp (same stable strings).

enum class DraftState { Completed, Uncompleted, Blocked };

std::string_view to_string(DraftState value);

// One planet's completion outcome (future `orbits` row + its per-element
// provenance, in memory only — no persistence in this assignment).
struct OrbitDraft {
    std::string planet;
    std::string system;
    DraftState state{DraftState::Blocked};
    std::string reason; // Uncompleted/Blocked carry the reason code (+ detail)

    // Element values (SI/game units; canonical ranges enforced before a
    // draft reaches Completed).
    double semi_major_axis_m{0};
    double eccentricity{0};
    double inclination_deg{0};
    double lon_asc_node_deg{0};
    double arg_periapsis_deg{0};
    double mean_anomaly_at_epoch_deg{0};
    std::int64_t epoch_game_us{0}; // 0 by convention (R-CMP-EP1)
    double mu_m3_s2{0};
    std::string mu_source; // derived_from_relative_orbit | derived_from_parent_mass

    // R-CMP-REC: first-present observed input in the fixed order
    // [pl_orbsmax, pl_orbper, pl_orbtper, pl_orbeccen, pl_orbincl]
    // (future `derived_from_observation_id` binding point).
    std::string dominant_observation_key;

    // Exactly 8 entries (kElementKeys order) for Completed drafts; empty
    // for Uncompleted/Blocked (no fabricated provenance for missing data).
    std::vector<ElementProvenance> elements;

    // Deterministic quality/consistency flags: mu_crosscheck_mismatch,
    // low_quality_tperi, normalization_guard:<element>, ... (never values
    // changed by a flag — preservation outranks consistency).
    std::vector<std::string> flags;

    // Derived values that are not stored elements (e.g., P derived under
    // R-CMP-P1), recorded with formula id and inputs.
    std::vector<std::string> derived_value_notes;

    // REQ-007-005 run context: algorithm version + config identity + seed +
    // the subseeds actually used (future generation_runs linkage).
    std::string run_context;
};

// Completes observed orbits for every planet of every ELIGIBLE system.
//
// Determinism (REQ-007-006): iteration is over canonical (hostname-
// ascending, pl_name-ascending) vectors only; every random draw comes from
// the per-body seeded stream
//   system_subseed = derive_system_subseed(seed, "k1007-gen-v1",
//                       generator_key, algorithm_version, hostname)
//   body_subseed   = derive_body_subseed(system_subseed, planet_index)
// and the per-planet draw ORDER is fixed and versioned: [generated i] ->
// [Omega] -> [omega unless canonical] -> [generated M0].
//
// No global RNG, no clock, no locale-sensitive formatting, no hidden I/O,
// no unordered-container iteration in output order.
std::vector<OrbitDraft> complete_observed_orbits(
    const GenerationInputs& inputs, const EligibilityResult& eligibility,
    const GenerationConfig& config, const GenerationConstants& constants,
    std::uint64_t seed);

} // namespace kepler::generation