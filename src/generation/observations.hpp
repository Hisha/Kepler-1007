#pragma once

// K1007-007: offline generation input adapter (REQ-007-002).
//
// Maps the K1007-004 normalization output (strict parse + bounds +
// D-ERRSIGN uncertainty + unit literals — all already implemented and
// tested) into the pure DTOs consumed by eligibility and completion.
// Pure computation: no I/O, no database, no network (REQ-007-008: no fresh
// NASA data acquisition — the input is whatever validated snapshot the
// caller already holds, e.g. the pinned K1007-004 cache).
//
// Value-state contract (contracts.md §2.1):
//   Missing   — source cell empty (value_status 'not_reported'); NEVER
//               interpreted as zero;
//   Malformed — non-empty but rejected by the K1007-004 strict parser
//               (property-level rejection; the original reason is carried
//               in `note`; the value is not used and not zeroed);
//   Observed  — reported value preserved verbatim with unit literal,
//               D-ERRSIGN sigma (err1) where present, and the deterministic
//               source observation key (the future FK binding shape of
//               catalog_observations).

#include <optional>
#include <string>
#include <vector>

#include "catalog/normalize.hpp" // brings csv_parser.hpp (Snapshot) + selection.hpp

namespace kepler::generation {

enum class ValueState { Missing, Malformed, Observed };

// One catalog-derived field, state-explicit (absent != zero).
struct ObservedValue {
    ValueState state{ValueState::Missing};
    std::optional<double> value;        // Observed only
    std::optional<std::string> unit;    // unit literal; nullopt = unitless
    std::optional<double> uncertainty;  // D-ERRSIGN sigma (err1), if reported
    std::string source_observation_key; // "<scope>:<external_id>:<property>"
    std::string note;                   // Malformed: rejection reason/context
};

// One observed planet's catalog inputs (pscomppars column names kept as
// property keys; expected unit literals documented per field).
struct PlanetInputs {
    std::string pl_name;
    ObservedValue pl_orbper;   // day
    ObservedValue pl_orbsmax;  // AU
    ObservedValue pl_orbeccen; // unitless (nullopt unit)
    ObservedValue pl_orbtper;  // BJD
    ObservedValue pl_orbincl;  // deg
    ObservedValue pl_bmasse;   // earth_mass (reported M*sin i as published)
};

// One host system's catalog inputs.
struct HostInputs {
    std::string hostname;
    ObservedValue st_mass; // solar_mass
    std::vector<PlanetInputs> planets; // ascending by pl_name
};

// Whole normalized input set for the generation stages.
struct GenerationInputs {
    std::vector<HostInputs> hosts; // ascending by hostname
};

// Builds the generation inputs from a validated snapshot + its deterministic
// selection (the K1007-004 pipeline). Runs the existing normalization per
// selected system and maps observation records + property rejections into
// the DTOs above.
//
// Fail closed: a normalization identity violation (non-ASCII / over-length /
// duplicate designation — already rejected upstream by selection, so this
// should be unreachable for selection-valid input) aborts the whole adapter
// with `error_out`; it is never silently dropped.
bool build_generation_inputs(const catalog::Snapshot& snapshot,
                             const catalog::SelectionResult& selection,
                             const catalog::UnitConstants& constants,
                             GenerationInputs& out, std::string& error_out);

} // namespace kepler::generation