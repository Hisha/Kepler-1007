#pragma once

// K1007-004 Phase B: snapshot row → target record normalization
// (catalog-mapping-and-selection.md §5.4/§5.6, decision register
// D-ERRSIGN/D-CONSTRAINTS/D-IDENTITY).
//
// Pure computation: no I/O, no DB. The importer consumes these records.
//
// Numeric policy (TST3):
//   - strict parsing: full consumption, decimal or scientific notation,
//     no inf/nan, no partial acceptance;
//   - every numeric column has conservative sanity bounds (documented
//     below); uncertainty columns additionally encode the D-ERRSIGN
//     convention in their bounds: err1 columns are [0, hi], err2 columns
//     are [lo, 0] — a sign violation fails the property;
//   - empty source value = the documented missing state, NOT a parse
//     failure: the parameter still gets a row with value_status
//     'not_reported' (NULL ≠ zero, made explicit);
//   - malformed or out-of-bounds NON-EMPTY values are property-level
//     rejections with reasons (fail closed, IMP4/IMP6): the observation
//     is not written and the dependent body field stays NULL/'unknown'.
//     The rest of the system continues to import.
//
// Identity policy: non-ASCII or over-length pl_name/hostname are identity-
// critical and abort the whole normalization (fail closed) rather than
// silently dropping a confirmed planet.
//
// Body conversion policy (mapping §5.4):
//   - conversion factors come from UnitConstants (loaded from the seeded
//     game_constants table at import time; fail closed if missing);
//   - a body physical field is set only when the converted value is
//     strictly positive (celestial_bodies CHECK constraints), with quality
//     'measured'; otherwise NULL + 'unknown';
//   - the star's spectral_class is stored only when ASCII and ≤ 16 chars;
//     the source value is always preserved in observations;
//   - planets get mass_kg/radius_m only; temperature/luminosity stay
//     NULL/'unknown' (pl_eqt is modeled → observations only, §6.3).

#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "catalog/csv_parser.hpp"
#include "catalog/selection.hpp"

namespace kepler::catalog {

// ── Strict numeric parsing ───────────────────────────────────────────────

struct StrictDouble {
    bool ok{false};
    double value{0};
    std::string reason; // empty when ok; else "malformed"|"out_of_bounds"
};

// Parses `text` as a double under the sanity bounds registered for
// `column`. Unknown columns fail closed ("malformed" — no registered
// bounds means the caller passed a non-numeric column).
StrictDouble parse_double_strict(std::string_view text,
                                 std::string_view column);

// ── Unit conversion constants ────────────────────────────────────────────

// The five game_constants factors required by the mapping (§5.4). Loaded
// from the seeded table at import time; never hardcoded here.
struct UnitConstants {
    double solar_mass_kg{0};
    double earth_mass_kg{0};
    double earth_radius_m{0};
    double solar_radius_m{0};
    double solar_luminosity_w{0};
};

// ── Unit conversions (§8: pure, unit-tested) ──────────────────────────────

inline double convert_solar_mass_to_kg(double solar_masses,
                                       const UnitConstants& constants) {
    return solar_masses * constants.solar_mass_kg;
}
inline double convert_earth_mass_to_kg(double earth_masses,
                                       const UnitConstants& constants) {
    return earth_masses * constants.earth_mass_kg;
}
inline double convert_solar_radius_to_m(double solar_radii,
                                        const UnitConstants& constants) {
    return solar_radii * constants.solar_radius_m;
}
inline double convert_earth_radius_to_m(double earth_radii,
                                        const UnitConstants& constants) {
    return earth_radii * constants.earth_radius_m;
}
// st_lum is reported in log10(L/L☉) (decisive evidence: 3371/6147 non-empty
// snapshot values are negative, min −6.09; Stefan–Boltzmann consistency
// median |st_lum − SB| = 0.028 dex under log10 vs 0.863 under a linear
// reading — K1007-004 corrective review). The conversion is therefore
// 10^st_lum × solar_luminosity_w, not a linear multiply.
inline double convert_log10_luminosity_to_w(double log10_solar_luminosity,
                                            const UnitConstants& constants) {
    return std::pow(10.0, log10_solar_luminosity) *
           constants.solar_luminosity_w;
}

// ── Normalized target records ────────────────────────────────────────────

// A celestial_bodies row. Quality is derived per field: value present ⇒
// 'measured', absent ⇒ NULL + 'unknown' (mapping §5.4). `is_star` bodies
// carry an empty local_designation (NULL column; the star is located by
// (system_id, type_key='star'), D-IDENTITY).
struct BodyRecord {
    bool is_star{false};
    std::string local_designation; // empty => NULL (stars)
    std::string display_name;
    std::optional<double> mass_kg;
    std::optional<double> radius_m;
    std::optional<double> luminosity_w;
    std::optional<double> temperature_k;
    std::string spectral_class; // empty => NULL
};

// Observation scope decides which subject ids the importer binds:
//   System: subject_system_id set, subject_body_id NULL
//   Star:   both set (the system's star body)
//   Planet: both set (the system's planet body)
enum class ObservationScope { System, Star, Planet };

// A catalog_observations row (mapping §5.6). quality='reported',
// observed_at NULL are fixed by the mapping; ingest_batch is added by the
// importer. uncertainty is the D-ERRSIGN sigma (err1, positive) for main
// rows; '<col>_err2' rows carry the raw reported (negative) value as
// value_double with no uncertainty of their own.
struct ObservationRecord {
    ObservationScope scope{ObservationScope::System};
    std::string external_object_id; // hostname (System/Star) or pl_name
    std::string property_key;
    std::optional<double> value_double;
    std::optional<std::string> value_text;
    std::optional<std::string> unit;
    std::optional<double> uncertainty;
    std::string value_status; // "reported" | "not_reported"
};

// Property-level rejection (malformed/out-of-bounds value, unexpected
// flag, over-long text). The reason is recorded; the value is skipped.
struct PropertyRejection {
    std::string hostname;
    std::string pl_name;   // empty for system/star-scoped values
    std::string property;  // source column name
    std::string reason;    // "malformed_number"|"out_of_bounds"|...
    std::string detail;    // safe context (column + row, no raw dumps)
};

struct SystemNormalization {
    std::string hostname;
    BodyRecord star;
    std::vector<BodyRecord> planets; // ascending by pl_name
    std::vector<ObservationRecord> observations;
};

// Normalizes one selected system: the star body, every planet body, and
// every observation row of the mapping (§5.6).
//
// Fail-closed (returns false, `error_out`): identity violations —
// non-ASCII or over-length hostname/pl_name, or duplicate pl_name inside
// the system (snapshot contract violation). Everything else is collected
// into `rejections` and the affected value skipped.
bool normalize_system(const SelectedSystem& system, const Snapshot& snapshot,
                      const UnitConstants& constants,
                      SystemNormalization& out,
                      std::vector<PropertyRejection>& rejections,
                      std::string& error_out);

} // namespace kepler::catalog
