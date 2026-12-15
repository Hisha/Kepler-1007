// K1007-004 Phase B: normalization implementation (see normalize.hpp).

#include "catalog/normalize.hpp"

#include <charconv>
#include <cmath>
#include <map>
#include <set>

namespace kepler::catalog {
namespace {

struct ColumnBound {
    std::string_view column;
    double lo;
    double hi;
    bool exclusive_hi{false};
};

// Conservative sanity bounds (mapping §5.6 columns). Wide enough for every
// observed value in the investigated snapshot; tight enough to catch unit
// mistakes and corruption. Uncertainty columns encode the D-ERRSIGN
// convention: err1 ∈ [0, hi] (positive/upper), err2 ∈ [lo, 0] (negative/
// lower) — verified table-wide 2026-12-14 (progress log #10), so a sign
// violation fails the property.
const ColumnBound kColumnBounds[] = {
    // system-scoped
    {"sy_snum", 0, 100},
    {"sy_pnum", 0, 10000},
    {"ra", 0, 360},
    {"dec", -90, 90},
    {"sy_dist", 0, 1e8},
    {"sy_disterr1", 0, 1e8},
    {"sy_disterr2", -1e8, 0},
    {"sy_plx", -1e4, 1e4},
    {"sy_plxerr1", 0, 1e4},
    {"sy_plxerr2", -1e4, 0},
    {"disc_year", 1900, 2100},
    // star-scoped
    {"st_teff", 0, 1e6},
    {"st_tefferr1", 0, 1e6},
    {"st_tefferr2", -1e6, 0},
    {"st_mass", 0, 1e4},
    {"st_masserr1", 0, 1e4},
    {"st_masserr2", -1e4, 0},
    {"st_rad", 0, 1e6},
    {"st_raderr1", 0, 1e6},
    {"st_raderr2", -1e6, 0},
    // st_lum is log10(L/L☉) — negative values are valid (K1007-004
    // corrective review; observed snapshot range [-6.09, 3.8]).
    {"st_lum", -20, 20},
    {"st_lumerr1", 0, 40},  // dex-scale 1σ
    {"st_lumerr2", -40, 0}, // dex-scale 2σ side
    {"st_met", -20, 20},
    {"st_meterr1", 0, 20},
    {"st_meterr2", -20, 0},
    // planet-scoped
    // pl_orbper bound widened for genuine wide-imaging companions
    // (e.g. COCONUTS-2 b: 4.02e8 d, a = 7506 AU — a real published
    // value; K1007-004 corrective review). 1e12 d ≈ 2.7 Gyr.
    {"pl_orbper", 0, 1e12},
    {"pl_orbpererr1", 0, 1e12},
    {"pl_orbpererr2", -1e12, 0},
    {"pl_orbsmax", 0, 1e5},
    {"pl_orbsmaxerr1", 0, 1e5},
    {"pl_orbsmaxerr2", -1e5, 0},
    {"pl_orbeccen", 0, 1.0, true}, // eccentricity must be < 1
    {"pl_orbeccenerr1", 0, 1},
    {"pl_orbeccenerr2", -1, 0},
    {"pl_orbtper", 2.0e6, 2.6e6}, // full BJD (observed 2.44e6–2.46e6)
    {"pl_orbtpererr1", 0, 1e6},
    {"pl_orbtpererr2", -1e6, 0},
    {"pl_orbincl", 0, 180},
    {"pl_orbinclerr1", 0, 180},
    {"pl_orbinclerr2", -180, 0},
    {"pl_rade", 0, 1e4},
    {"pl_radeerr1", 0, 1e4},
    {"pl_radeerr2", -1e4, 0},
    {"pl_bmasse", 0, 1e5},
    {"pl_bmasseerr1", 0, 1e5},
    {"pl_bmasseerr2", -1e5, 0},
    {"pl_eqt", 0, 1e5},
    {"pl_eqterr1", 0, 1e5},
    {"pl_eqterr2", -1e5, 0},
};

const ColumnBound* find_bounds(std::string_view column) {
    for (const ColumnBound& bound : kColumnBounds) {
        if (bound.column == column) {
            return &bound;
        }
    }
    return nullptr;
}

bool is_ascii_text(std::string_view text) {
    for (const char c : text) {
        if (static_cast<unsigned char>(c) >= 0x80U) {
            return false;
        }
    }
    return true;
}

// Unit literal marker for unitless properties (maps to a NULL unit column).
constexpr const char* kNoUnit = nullptr;

// Parsed state of one numeric source parameter.
struct ParsedParam {
    bool present{false}; // non-empty source value
    bool ok{false};      // parsed within bounds
    double value{0};
    std::string reason; // "malformed" | "out_of_bounds"
};

} // namespace

StrictDouble parse_double_strict(std::string_view text,
                                 std::string_view column) {
    StrictDouble result;
    if (text.empty()) {
        result.reason = "malformed";
        return result;
    }
    const ColumnBound* bounds = find_bounds(column);
    if (bounds == nullptr) {
        // No registered bounds: the column is not a numeric snapshot
        // parameter. Fail closed rather than parse unbounded.
        result.reason = "malformed";
        return result;
    }
    if (!is_ascii_text(text)) {
        result.reason = "malformed";
        return result;
    }
    const char* first = text.data();
    const char* last = text.data() + text.size();
    double value = 0;
    const auto conversion = std::from_chars(first, last, value);
    if (conversion.ec != std::errc() || conversion.ptr != last) {
        result.reason = "malformed";
        return result;
    }
    if (!std::isfinite(value)) {
        result.reason = "malformed";
        return result;
    }
    const bool within =
        value >= bounds->lo &&
        (bounds->exclusive_hi ? value < bounds->hi : value <= bounds->hi);
    if (!within) {
        result.reason = "out_of_bounds";
        return result;
    }
    result.ok = true;
    result.value = value;
    return result;
}

namespace {

// Strict parse of one source cell against a column's bounds.
ParsedParam parse_param(const std::string& raw, std::string_view column) {
    ParsedParam parsed;
    if (raw.empty()) {
        return parsed; // present=false: the documented missing state
    }
    parsed.present = true;
    const StrictDouble strict = parse_double_strict(raw, column);
    parsed.ok = strict.ok;
    parsed.value = strict.value;
    parsed.reason = strict.reason;
    return parsed;
}

} // namespace

bool normalize_system(const SelectedSystem& system, const Snapshot& snapshot,
                      const UnitConstants& constants,
                      SystemNormalization& out,
                      std::vector<PropertyRejection>& rejections,
                      std::string& error_out) {
    out = SystemNormalization();
    out.hostname = system.hostname;

    // ── Identity validation (fail closed; identity-critical).
    if (system.hostname.empty() || !is_ascii_text(system.hostname) ||
        system.hostname.size() > 32) {
        error_out = "invalid hostname for normalization: '" +
                    system.hostname + "' (ascii, 1..32 chars required)";
        return false;
    }
    {
        std::set<std::string> seen;
        for (const SelectedPlanet& planet : system.planets) {
            if (planet.pl_name.empty() ||
                !is_ascii_text(planet.pl_name) ||
                planet.pl_name.size() > 64) {
                error_out = "invalid pl_name '" + planet.pl_name +
                            "' in system '" + system.hostname +
                            "' (ascii, 1..64 chars required)";
                return false;
            }
            if (!seen.insert(planet.pl_name).second) {
                error_out = "duplicate pl_name '" + planet.pl_name +
                            "' in system '" + system.hostname + "'";
                return false;
            }
        }
    }

    // ── Column index map (header was validated by parse_snapshot_csv).
    std::map<std::string_view, int> column_ids;
    for (std::size_t i = 0; i < snapshot.columns.size(); ++i) {
        column_ids[snapshot.columns[i]] = static_cast<int>(i);
    }
    const auto get = [&column_ids](const std::vector<std::string>& row,
                                   std::string_view name) -> std::string {
        const auto it = column_ids.find(name);
        if (it == column_ids.end() ||
            static_cast<std::size_t>(it->second) >= row.size()) {
            return std::string();
        }
        return row[static_cast<std::size_t>(it->second)];
    };

    const auto reject = [&](const std::string& pl_name,
                            std::string_view column,
                            const std::string& reason,
                            const std::string& detail) {
        rejections.push_back(
            {system.hostname, pl_name, std::string(column), reason, detail});
    };

    // Rows of this system, in snapshot order (selection guarantees
    // row_indices ascending and non-empty). Every index is validated:
    // a dangling index is a caller defect — fail closed.
    if (system.row_indices.empty()) {
        error_out = "system '" + system.hostname + "' has no snapshot rows";
        return false;
    }
    std::vector<const std::vector<std::string>*> rows;
    rows.reserve(system.row_indices.size());
    for (std::size_t index : system.row_indices) {
        if (index >= snapshot.rows.size()) {
            error_out = "system '" + system.hostname +
                        "' references snapshot row " +
                        std::to_string(index) + " out of range (" +
                        std::to_string(snapshot.rows.size()) + " rows)";
            return false;
        }
        rows.push_back(&snapshot.rows[index]);
    }
    const std::vector<std::string>& first_row = *rows.front();

    // planet.row_index is the planet row's index in the snapshot (not a
    // position within row_indices). Resolve it directly and verify the
    // row belongs to this system (pinned column 0 = hostname).
    auto planet_row =
        [&](const SelectedPlanet& planet)
            -> const std::vector<std::string>* {
        if (planet.row_index >= snapshot.rows.size()) {
            error_out = "planet '" + planet.pl_name +
                        "' references snapshot row " +
                        std::to_string(planet.row_index) +
                        " out of range (" +
                        std::to_string(snapshot.rows.size()) + " rows)";
            return nullptr;
        }
        const std::vector<std::string>& row = snapshot.rows[planet.row_index];
        if (row.empty() || row[0] != system.hostname) {
            error_out = "planet '" + planet.pl_name +
                        "' row is not part of system '" + system.hostname +
                        "'";
            return nullptr;
        }
        return &row;
    };

    // ── Star body (mapping §5.4). R7 guarantees the host parameters are
    // byte-consistent across the class, so the first row represents all.
    BodyRecord& star = out.star;
    star.is_star = true;
    star.display_name = system.hostname;

    const ParsedParam st_mass = parse_param(get(first_row, "st_mass"), "st_mass");
    const ParsedParam st_rad = parse_param(get(first_row, "st_rad"), "st_rad");
    const ParsedParam st_lum = parse_param(get(first_row, "st_lum"), "st_lum");
    const ParsedParam st_teff = parse_param(get(first_row, "st_teff"), "st_teff");
    // No rejection here: emit_numeric below is the single rejection site
    // for these values (K1007-004 corrective review — the previous explicit
    // pre-check rejected every bad value twice, once here and once in
    // emit_numeric, inflating the ledger and mislabelling reasons).
    // Body fields: converted value, strictly positive (schema CHECK), else
    // NULL + 'unknown' (quality derived by the importer). §8 conversions.
    if (st_mass.ok && st_mass.value > 0) {
        star.mass_kg = convert_solar_mass_to_kg(st_mass.value, constants);
    }
    if (st_rad.ok && st_rad.value > 0) {
        star.radius_m = convert_solar_radius_to_m(st_rad.value, constants);
    }
    if (st_lum.ok) {
        // st_lum is log10(L/L☉): every in-bounds value (including
        // negative) converts to a strictly positive wattage; the former
        // `value > 0` guard belonged to the incorrect linear reading.
        star.luminosity_w =
            convert_log10_luminosity_to_w(st_lum.value, constants);
    }
    if (st_teff.ok && st_teff.value > 0) {
        star.temperature_k = st_teff.value;
    }
    const std::string spectype = get(first_row, "st_spectype");
    if (!spectype.empty()) {
        if (is_ascii_text(spectype) && spectype.size() <= 16) {
            star.spectral_class = spectype;
        }
        // else: NULL spectral_class; the source value is preserved in the
        // star observation below (mapping §5.4).
    }

    // ── Planet bodies (mapping §5.4).
    for (const SelectedPlanet& planet : system.planets) {
        const std::vector<std::string>* row_ptr = planet_row(planet);
        if (row_ptr == nullptr) {
            return false;
        }
        const std::vector<std::string>& row = *row_ptr;
        BodyRecord body;
        body.local_designation = planet.pl_name;
        body.display_name = planet.pl_name;
        const ParsedParam masse =
            parse_param(get(row, "pl_bmasse"), "pl_bmasse");
        const ParsedParam rade = parse_param(get(row, "pl_rade"), "pl_rade");
        // No rejection here: the planet-scoped emit_numeric below is the
        // single rejection site for pl_bmasse/pl_rade (K1007-004
        // corrective review — previously every bad value was rejected
        // twice).
        if (masse.ok && masse.value > 0) {
            body.mass_kg = convert_earth_mass_to_kg(masse.value, constants);
        }
        if (rade.ok && rade.value > 0) {
            body.radius_m = convert_earth_radius_to_m(rade.value, constants);
        }
        // temperature/luminosity/spectral_class stay NULL + 'unknown':
        // pl_eqt is modeled (observations only, §6.3); no planet
        // luminosity exists in the snapshot.
        out.planets.push_back(std::move(body));
    }

    // ── Observation emitters (mapping §5.6). `unit` is a unit literal or
    // kNoUnit (nullptr) for unitless properties.
    const auto emit_not_reported = [&](ObservationScope scope,
                                       const std::string& external_id,
                                       std::string_view column,
                                       const char* unit) {
        ObservationRecord record;
        record.scope = scope;
        record.external_object_id = external_id;
        record.property_key = std::string(column);
        if (unit != nullptr) {
            record.unit = unit;
        }
        record.value_status = "not_reported";
        out.observations.push_back(std::move(record));
    };

    const auto emit_numeric = [&](ObservationScope scope,
                                  const std::string& external_id,
                                  const std::string& pl_name_for_reject,
                                  std::string_view column,
                                  const ParsedParam& value,
                                  const ParsedParam& err1,
                                  const ParsedParam& err2,
                                  const char* unit) {
        if (!value.present) {
            emit_not_reported(scope, external_id, column, unit);
            return;
        }
        if (!value.ok) {
            // Single rejection site per property (K1007-004 corrective
            // review). Values from `consistent()` carry the reason
            // "inconsistent_system_parameter" — keep it rather than
            // mislabelling an inter-row disagreement as malformed.
            reject(pl_name_for_reject, column,
                   value.reason == "inconsistent_system_parameter"
                       ? "inconsistent_system_parameter"
                       : "malformed_number",
                   value.reason);
            return;
        }
        ObservationRecord record;
        record.scope = scope;
        record.external_object_id = external_id;
        record.property_key = std::string(column);
        record.value_double = value.value;
        if (unit != nullptr) {
            record.unit = unit;
        }
        record.value_status = "reported";
        if (err1.present) {
            if (!err1.ok) {
                reject(pl_name_for_reject, std::string(column) + "_err1",
                       "malformed_number", err1.reason);
            } else {
                record.uncertainty = err1.value; // D-ERRSIGN: positive sigma
            }
        }
        out.observations.push_back(std::move(record));
        // Asymmetric lower bound: raw reported (negative) value as its own
        // row, only when present and non-zero (D-ERRSIGN).
        if (err2.present) {
            if (!err2.ok) {
                reject(pl_name_for_reject, std::string(column) + "_err2",
                       "malformed_number", err2.reason);
            } else if (err2.value != 0.0) {
                ObservationRecord extra;
                extra.scope = scope;
                extra.external_object_id = external_id;
                extra.property_key = std::string(column) + "_err2";
                extra.value_double = err2.value;
                if (unit != nullptr) {
                    extra.unit = unit;
                }
                extra.value_status = "reported";
                out.observations.push_back(std::move(extra));
            }
        }
    };

    const auto emit_text = [&](ObservationScope scope,
                               const std::string& external_id,
                               const std::string& pl_name_for_reject,
                               std::string_view column,
                               const std::string& raw) {
        if (raw.empty()) {
            emit_not_reported(scope, external_id, column, nullptr);
            return;
        }
        if (raw.size() > 255) {
            reject(pl_name_for_reject, column, "text_too_long",
                   "value exceeds the 255-char target column");
            return;
        }
        ObservationRecord record;
        record.scope = scope;
        record.external_object_id = external_id;
        record.property_key = std::string(column);
        record.value_text = raw;
        record.value_status = "reported";
        out.observations.push_back(std::move(record));
    };

    // ── System-scoped observations. System parameters that are not
    // covered by selection rule R7 (ra/dec/sy_dist/sy_plx/disc_year/
    // discoverymethod/disc_facility) must be byte-consistent across the
    // class; disagreement is surfaced as a property rejection, never
    // guessed.
    const auto consistent = [&](std::string_view column) -> ParsedParam {
        std::set<std::string> distinct;
        for (const auto* row : rows) {
            distinct.insert(get(*row, column));
        }
        if (distinct.size() > 1) {
            ParsedParam invalid;
            invalid.present = true;
            invalid.ok = false;
            invalid.reason = "inconsistent_system_parameter";
            return invalid;
        }
        return parse_param(*distinct.begin(), column);
    };
    const auto consistent_text = [&](std::string_view column,
                                     std::string& out_value) -> bool {
        std::set<std::string> distinct;
        for (const auto* row : rows) {
            distinct.insert(get(*row, column));
        }
        if (distinct.size() > 1) {
            return false;
        }
        out_value = *distinct.begin();
        return true;
    };

    // Numeric system parameters (unit NULL: sy_snum/sy_pnum carry no unit;
    // ra/dec/disc_year have their own below). Rejection of inconsistent
    // values happens once, inside emit_numeric (K1007-004 corrective
    // review — the explicit pre-checks below were removed because they
    // rejected every inconsistent parameter a second time).
    {
        const ParsedParam sy_snum = consistent("sy_snum");
        emit_numeric(ObservationScope::System, system.hostname, "", "sy_snum",
                     sy_snum, ParsedParam{}, ParsedParam{}, kNoUnit);

        const ParsedParam sy_pnum = consistent("sy_pnum");
        emit_numeric(ObservationScope::System, system.hostname, "", "sy_pnum",
                     sy_pnum, ParsedParam{}, ParsedParam{}, kNoUnit);
    }
    {
        static constexpr const char* kDeg = "deg";
        const ParsedParam ra = consistent("ra");
        emit_numeric(ObservationScope::System, system.hostname, "", "ra", ra,
                     ParsedParam{}, ParsedParam{}, kDeg);
        const ParsedParam dec = consistent("dec");
        emit_numeric(ObservationScope::System, system.hostname, "", "dec", dec,
                     ParsedParam{}, ParsedParam{}, kDeg);
    }
    {
        static constexpr const char* kPc = "pc";
        static constexpr const char* kMas = "mas";
        const ParsedParam dist = consistent("sy_dist");
        ParsedParam dist_err1;
        ParsedParam dist_err2;
        if (dist.present && dist.ok) {
            dist_err1 = parse_param(get(first_row, "sy_disterr1"), "sy_disterr1");
            dist_err2 = parse_param(get(first_row, "sy_disterr2"), "sy_disterr2");
        }
        emit_numeric(ObservationScope::System, system.hostname, "", "sy_dist",
                     dist, dist_err1, dist_err2, kPc);
        const ParsedParam plx = consistent("sy_plx");
        ParsedParam plx_err1;
        ParsedParam plx_err2;
        if (plx.present && plx.ok) {
            plx_err1 = parse_param(get(first_row, "sy_plxerr1"), "sy_plxerr1");
            plx_err2 = parse_param(get(first_row, "sy_plxerr2"), "sy_plxerr2");
        }
        emit_numeric(ObservationScope::System, system.hostname, "", "sy_plx",
                     plx, plx_err1, plx_err2, kMas);
    }
    {
        static constexpr const char* kYr = "yr";
        const ParsedParam disc_year = consistent("disc_year");
        emit_numeric(ObservationScope::System, system.hostname, "",
                     "disc_year", disc_year, ParsedParam{}, ParsedParam{},
                     kYr);
    }
    {
        std::string method;
        if (!consistent_text("discoverymethod", method)) {
            reject("", "discoverymethod", "inconsistent_system_parameter",
                   "value differs across planet rows");
        } else {
            emit_text(ObservationScope::System, system.hostname, "",
                      "discoverymethod", method);
        }
        std::string facility;
        if (!consistent_text("disc_facility", facility)) {
            reject("", "disc_facility", "inconsistent_system_parameter",
                   "value differs across planet rows");
        } else {
            emit_text(ObservationScope::System, system.hostname, "",
                      "disc_facility", facility);
        }
        // System-scoped reflinks (ra/sy_dist/sy_plx have no uncertainty,
        // so their reflinks come from the first row like the values).
        emit_text(ObservationScope::System, system.hostname, "", "ra_reflink",
                  get(first_row, "ra_reflink"));
        emit_text(ObservationScope::System, system.hostname, "",
                  "sy_dist_reflink", get(first_row, "sy_dist_reflink"));
        emit_text(ObservationScope::System, system.hostname, "",
                  "sy_plx_reflink", get(first_row, "sy_plx_reflink"));
    }

    // ── Star-scoped observations (external_object_id = hostname; the
    // importer binds subject_body_id to the star body).
    {
        const auto star_row = first_row;
        static constexpr const char* kK = "K";
        static constexpr const char* kSolarMass = "solar_mass";
        static constexpr const char* kSolarRadius = "solar_radius";
        static constexpr const char* kSolarLum = "solar_luminosity";
        static constexpr const char* kFeH = "[Fe/H]";

        emit_numeric(ObservationScope::Star, system.hostname, "", "st_teff",
                     st_teff,
                     parse_param(get(star_row, "st_tefferr1"), "st_tefferr1"),
                     parse_param(get(star_row, "st_tefferr2"), "st_tefferr2"),
                     kK);
        emit_numeric(ObservationScope::Star, system.hostname, "", "st_mass",
                     st_mass,
                     parse_param(get(star_row, "st_masserr1"), "st_masserr1"),
                     parse_param(get(star_row, "st_masserr2"), "st_masserr2"),
                     kSolarMass);
        emit_numeric(ObservationScope::Star, system.hostname, "", "st_rad",
                     st_rad,
                     parse_param(get(star_row, "st_raderr1"), "st_raderr1"),
                     parse_param(get(star_row, "st_raderr2"), "st_raderr2"),
                     kSolarRadius);
        emit_numeric(ObservationScope::Star, system.hostname, "", "st_lum",
                     st_lum,
                     parse_param(get(star_row, "st_lumerr1"), "st_lumerr1"),
                     parse_param(get(star_row, "st_lumerr2"), "st_lumerr2"),
                     kSolarLum);
        const ParsedParam met = parse_param(get(star_row, "st_met"), "st_met");
        // No rejection here: emit_numeric below is the single rejection
        // site for st_met (K1007-004 corrective review).
        emit_numeric(ObservationScope::Star, system.hostname, "", "st_met",
                     met,
                     parse_param(get(star_row, "st_meterr1"), "st_meterr1"),
                     parse_param(get(star_row, "st_meterr2"), "st_meterr2"),
                     kFeH);
        emit_text(ObservationScope::Star, system.hostname, "", "st_spectype",
                  spectype);
        emit_text(ObservationScope::Star, system.hostname, "",
                  "st_teff_reflink", get(star_row, "st_teff_reflink"));
        emit_text(ObservationScope::Star, system.hostname, "",
                  "st_mass_reflink", get(star_row, "st_mass_reflink"));
        emit_text(ObservationScope::Star, system.hostname, "",
                  "st_rad_reflink", get(star_row, "st_rad_reflink"));
        emit_text(ObservationScope::Star, system.hostname, "",
                  "st_spectype_reflink", get(star_row, "st_spectype_reflink"));
        emit_text(ObservationScope::Star, system.hostname, "",
                  "st_lum_reflink", get(star_row, "st_lum_reflink"));
        emit_text(ObservationScope::Star, system.hostname, "",
                  "st_met_reflink", get(star_row, "st_met_reflink"));
    }

    // ── Planet-scoped observations (external_object_id = pl_name).
    for (const SelectedPlanet& planet : system.planets) {
        const std::vector<std::string>* row_ptr = planet_row(planet);
        if (row_ptr == nullptr) {
            return false;
        }
        const std::vector<std::string>& row = *row_ptr;
        const std::string& pl_name = planet.pl_name;
        static constexpr const char* kDay = "day";
        static constexpr const char* kAu = "AU";
        static constexpr const char* kBjd = "BJD";
        static constexpr const char* kDeg = "deg";
        static constexpr const char* kEarthRadius = "earth_radius";
        static constexpr const char* kEarthMass = "earth_mass";
        static constexpr const char* kK = "K";

        const ParsedParam orbper = parse_param(get(row, "pl_orbper"), "pl_orbper");
        emit_numeric(ObservationScope::Planet, pl_name, pl_name, "pl_orbper",
                     orbper,
                     parse_param(get(row, "pl_orbpererr1"), "pl_orbpererr1"),
                     parse_param(get(row, "pl_orbpererr2"), "pl_orbpererr2"),
                     kDay);
        const ParsedParam orbsmax =
            parse_param(get(row, "pl_orbsmax"), "pl_orbsmax");
        emit_numeric(ObservationScope::Planet, pl_name, pl_name, "pl_orbsmax",
                     orbsmax,
                     parse_param(get(row, "pl_orbsmaxerr1"), "pl_orbsmaxerr1"),
                     parse_param(get(row, "pl_orbsmaxerr2"), "pl_orbsmaxerr2"),
                     kAu);
        const ParsedParam eccen =
            parse_param(get(row, "pl_orbeccen"), "pl_orbeccen");
        emit_numeric(ObservationScope::Planet, pl_name, pl_name,
                     "pl_orbeccen", eccen,
                     parse_param(get(row, "pl_orbeccenerr1"), "pl_orbeccenerr1"),
                     parse_param(get(row, "pl_orbeccenerr2"), "pl_orbeccenerr2"),
                     kNoUnit);
        const ParsedParam tper = parse_param(get(row, "pl_orbtper"), "pl_orbtper");
        emit_numeric(ObservationScope::Planet, pl_name, pl_name, "pl_orbtper",
                     tper,
                     parse_param(get(row, "pl_orbtpererr1"), "pl_orbtpererr1"),
                     parse_param(get(row, "pl_orbtpererr2"), "pl_orbtpererr2"),
                     kBjd);
        const ParsedParam incl =
            parse_param(get(row, "pl_orbincl"), "pl_orbincl");
        emit_numeric(ObservationScope::Planet, pl_name, pl_name,
                     "pl_orbincl", incl,
                     parse_param(get(row, "pl_orbinclerr1"), "pl_orbinclerr1"),
                     parse_param(get(row, "pl_orbinclerr2"), "pl_orbinclerr2"),
                     kDeg);
        const ParsedParam rade = parse_param(get(row, "pl_rade"), "pl_rade");
        emit_numeric(ObservationScope::Planet, pl_name, pl_name, "pl_rade",
                     rade,
                     parse_param(get(row, "pl_radeerr1"), "pl_radeerr1"),
                     parse_param(get(row, "pl_radeerr2"), "pl_radeerr2"),
                     kEarthRadius);
        const ParsedParam masse =
            parse_param(get(row, "pl_bmasse"), "pl_bmasse");
        emit_numeric(ObservationScope::Planet, pl_name, pl_name, "pl_bmasse",
                     masse,
                     parse_param(get(row, "pl_bmasseerr1"), "pl_bmasseerr1"),
                     parse_param(get(row, "pl_bmasseerr2"), "pl_bmasseerr2"),
                     kEarthMass);
        const ParsedParam eqt = parse_param(get(row, "pl_eqt"), "pl_eqt");
        emit_numeric(ObservationScope::Planet, pl_name, pl_name, "pl_eqt", eqt,
                     parse_param(get(row, "pl_eqterr1"), "pl_eqterr1"),
                     parse_param(get(row, "pl_eqterr2"), "pl_eqterr2"), kK);

        // pl_controv_flag: text "0"/"1" exactly as reported (mapping
        // §5.6); anything else is an unexpected value → rejection.
        const std::string flag = get(row, "pl_controv_flag");
        if (flag.empty()) {
            emit_not_reported(ObservationScope::Planet, pl_name,
                              "pl_controv_flag", kNoUnit);
        } else if (flag == "0" || flag == "1") {
            ObservationRecord record;
            record.scope = ObservationScope::Planet;
            record.external_object_id = pl_name;
            record.property_key = "pl_controv_flag";
            record.value_text = flag;
            record.value_status = "reported";
            out.observations.push_back(std::move(record));
        } else {
            reject(pl_name, "pl_controv_flag", "unexpected_flag_value",
                   "expected '0' or '1' as reported");
        }

        emit_text(ObservationScope::Planet, pl_name, pl_name,
                  "pl_orbper_reflink", get(row, "pl_orbper_reflink"));
        emit_text(ObservationScope::Planet, pl_name, pl_name,
                  "pl_orbsmax_reflink", get(row, "pl_orbsmax_reflink"));
        emit_text(ObservationScope::Planet, pl_name, pl_name,
                  "pl_orbeccen_reflink", get(row, "pl_orbeccen_reflink"));
        emit_text(ObservationScope::Planet, pl_name, pl_name,
                  "pl_orbtper_reflink", get(row, "pl_orbtper_reflink"));
        emit_text(ObservationScope::Planet, pl_name, pl_name,
                  "pl_orbincl_reflink", get(row, "pl_orbincl_reflink"));
        emit_text(ObservationScope::Planet, pl_name, pl_name,
                  "pl_rade_reflink", get(row, "pl_rade_reflink"));
        emit_text(ObservationScope::Planet, pl_name, pl_name,
                  "pl_bmasse_reflink", get(row, "pl_bmasse_reflink"));
        emit_text(ObservationScope::Planet, pl_name, pl_name,
                  "pl_eqt_reflink", get(row, "pl_eqt_reflink"));
    }

    return true;
}

} // namespace kepler::catalog
