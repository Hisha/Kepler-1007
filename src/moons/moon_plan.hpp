#pragma once

// K1007-013: pure deterministic moon-population core (REQ-013-003).
//
// NO database, NO SDK, NO network, NO clock, NO environment values: the
// entire population is a pure function of
//   (sorted planet inputs, MoonConfig, MoonConstants).
//
// Design of record: assignments/K1007-013/moon-generation-policy.md. Any
// deviation from that document must be recorded there BEFORE code lands.
//
// Determinism contract (policy §4/§7):
//   - inputs are processed in (system_designation, planet_designation)
//     byte-ascending order, so row IDs / SQL iteration order / thread
//     scheduling cannot affect output;
//   - every random draw comes from the pinned K1007-007 machinery
//     (generation/rng.hpp: mt19937_64 + splitmix64 + FNV-1a, fixed call
//     order which is part of algorithm_version);
//   - candidate generation and validation are separated; a failing
//     candidate is redrawn within a bounded deterministic retry budget
//     (MoonConfig::max_candidate_retries) and otherwise dropped with a
//     recorded note — never crammed to hit a count;
//   - doubles are rendered with std::format shortest-round-trip for all
//     canonical texts (generation/canonical.hpp convention).

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "moons/config.hpp"

namespace kepler::moons {

// Per-planet terminal decision (schema: moon_population_outcomes.decision).
enum class MoonOutcomeDecision {
    MoonsGenerated, // >= 1 moon survived validation
    ZeroMoons,      // eligible planet; deterministic draw/trim yielded 0
    Skipped,        // structurally ineligible; reason_code is set
};

// One planet's input state, injected read-only by the caller (preview CLI
// TSV, DB dump, or test fixture). "has_*" flags distinguish a known value
// from an absent one; the payload fields are only meaningful when the
// corresponding flag is true. NaN payloads with a true flag are invalid
// input and fail closed per planet (never for the whole run).
struct MoonPlanetInput {
    std::string system_designation; // systems.internal_designation
    std::string planet_designation; // planet local_designation
    bool has_active_orbit{false};   // planet has an activated orbit row
    bool has_planet_mass{false};
    double planet_mass_kg{0.0};
    bool has_planet_radius{false}; // NASA radius; false => P2 assumed tier
    double planet_radius_m{0.0};
    bool has_host_mass{false};
    double host_mass_kg{0.0};
    bool parent_is_single_star{true}; // false => barycenter/unresolved pair
    // Active-orbit fields (valid only when has_active_orbit):
    double semi_major_axis_m{0.0};
    double eccentricity{0.0};
    double mu_m3_s2{0.0};
    std::int64_t epoch_game_us{0};
};

// One generated moon (pure definition; no row IDs — identity is the
// natural (system, parent, index) key plus moon_seed).
struct GeneratedMoon {
    std::uint64_t moon_seed{0};     // per-moon subseed (stable run identity)
    std::size_t ladder_index{0};    // 0-based, innermost-first; may gap
    std::size_t designation_number{0}; // 1-based contiguous per system after drops
    double mass_kg{0.0};
    double radius_m{0.0};
    double semi_major_axis_m{0.0};
    double eccentricity{0.0};
    double inclination_deg{0.0};
    double lon_asc_node_deg{0.0};
    double arg_periapsis_deg{0.0};
    double mean_anomaly_at_epoch_deg{0.0};
    std::int64_t epoch_game_us{0}; // shared with the parent planet's epoch
    double mu_m3_s2{0.0};          // G * (M_planet + M_moon)
    double orbital_period_seconds{0.0};
    bool assumed_parent_radius{false};      // P2 radius tier was used
    bool large_satellite_exception{false};  // q >= regular band
    // Deterministic ordered warning codes (policy §3.3/§6):
    // [parent_radius_assumed?] [large_satellite_exception?]
    // density_assumed, inclination_plane_assumed, synthetic_phase.
    std::vector<std::string> warnings;
    std::string canonical_text;             // policy §6 record
    std::string canonical_hash;             // sha256 of canonical_text
};

// One planet's outcome (schema: moon_population_outcomes row).
struct PlanetMoonOutcome {
    std::string system_designation;
    std::string planet_designation;
    MoonOutcomeDecision decision{MoonOutcomeDecision::Skipped};
    std::string reason_code; // set only when Skipped
    std::string notes;       // deterministic, bounded (trim/drop records)
    std::vector<GeneratedMoon> moons;
    std::string inputs_hash; // sha256 of the canonical planet-input text
    std::uint64_t planet_subseed{0};
    int population_band_index{-1}; // index into MoonConfig::bands, -1 = none
};

// Whole-run result. `outcomes` is sorted by (system, planet) ascending.
struct MoonPopulationResult {
    std::string config_identity; // sha256 of the canonical config text
    std::uint64_t seed{0};
    std::string batch_hash; // sha256 over all canonical texts (policy §6);
                            // defined even for an empty population
    std::vector<PlanetMoonOutcome> outcomes;
};

// Moon local designation: "<system>-M<k>", k 1-based zero-padded to 2
// (policy §6). systems.internal_designation is VARCHAR(32), so the result
// always fits celestial_bodies.local_designation VARCHAR(64).
std::string moon_local_designation(std::string_view system_designation,
                                   std::size_t designation_number);

// Moon display name: "<system> moon <k>" (policy §6).
std::string moon_display_name(std::string_view system_designation,
                              std::size_t designation_number);

// The pure population engine. `planets` may be in ANY order (it is sorted
// internally); duplicates of (system, planet) are a caller error and fail
// closed. Returns false with a deterministic first-violation message only
// for config/constant/duplicate-input errors; per-planet bad input NEVER
// fails the run (it produces a skipped outcome).
bool generate_moon_population(const std::vector<MoonPlanetInput>& planets,
                              const MoonConfig& config,
                              const MoonConstants& constants,
                              MoonPopulationResult& result_out,
                              std::string& error_out);

} // namespace kepler::moons