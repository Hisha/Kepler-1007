// K1007-013 Phase 1: offline moon-population preview CLI (REQ-013-003 and
// the offline subset of REQ-013-005). Pure/offline — NO SDK, NO database,
// NO network, NO clock, NO environment values: it reads an explicitly
// provided TSV dump of planet inputs and runs the production pure core
// (src/moons/moon_plan.cpp) over it. The default behavior is the
// non-mutating preview; the guarded real-DB apply path is the separate
// Phase 2 vehicle and reuses the exact same core.
//
// Input TSV (one row per existing planet, tab-separated, no header; the
// NULL convention matches `mariadb --batch --skip-column-names`), columns
// in this exact order:
//    1  system_designation      (non-empty)
//    2  planet_designation      (non-empty)
//    3  has_active_orbit        (0|1)
//    4  has_planet_mass         (0|1)
//    5  planet_mass_kg          (NULL when flag 4 is 0)
//    6  has_planet_radius       (0|1)
//    7  planet_radius_m         (NULL when flag 6 is 0)
//    8  has_host_mass           (0|1)
//    9  host_mass_kg            (NULL when flag 8 is 0)
//   10  parent_is_single_star   (0|1)
//   11  semi_major_axis_m       (NULL when flag 3 is 0)
//   12  eccentricity            (NULL when flag 3 is 0)
//   13  mu_m3_s2                (NULL when flag 3 is 0)
//   14  epoch_game_us           (NULL when flag 3 is 0)
//
// Semantic validity (NaN mass, e >= 1, non-positive mu, ...) is NOT checked
// here: such rows are injected into the core, which fails closed PER PLANET
// with a documented skip reason code and never blocks the run
// (REQ-013-002/003). Only structural TSV errors (field count, flag tokens,
// NULL/flag consistency, unreadable numbers, empty dump) fail the whole
// run — fail closed, never a partial dump.
//
// Physical constants are the V001-seeded game_constants values (the same
// values the Phase 2 apply path reads from the database). They are NOT CLI
// knobs: overriding them would diverge from the pinned run identity.
//
// Usage:
//   kepler1007-moon-preview --planets <tsv> [--moons-out <tsv>]
//                           [--outcomes-out <tsv>]
//
// Outputs:
//   - moon dump TSV (default stdout, or --moons-out): one row per generated
//     moon in (system, planet, ladder_index) order — the deterministic,
//     byte-comparable scientific content used by the rebuild comparison
//     (REQ-013-008). Doubles render shortest-round-trip (std::format "{}"),
//     byte-stable and round-trip safe. Columns (tab-separated, header row):
//       system_designation  planet_designation  designation_number
//       moon_local_designation  moon_seed  ladder_index  mass_kg  radius_m
//       semi_major_axis_m  eccentricity  inclination_deg  lon_asc_node_deg
//       arg_periapsis_deg  mean_anomaly_at_epoch_deg  epoch_game_us
//       mu_m3_s2  orbital_period_seconds  assumed_parent_radius  0/1
//       large_satellite_exception  0/1  warnings (';'-joined)
//       canonical_hash
//   - outcomes dump TSV (--outcomes-out, optional): one row per planet
//     (decision, reason code, notes, moon count, inputs hash, planet
//     subseed, band index; NULL for absent values). Columns:
//       system_designation  planet_designation  decision  reason_code
//       notes  moon_count  inputs_hash  planet_subseed
//       population_band_index
//   - human summary (stderr): run identity (generator/algorithm/policy/seed/
//     config identity/constants), decision counts, skip-reason histogram,
//     per-system and per-planet counts, physical-check totals, batch hash.
//
// Physical checks recomputed independently of the core's internal
// validation (fail closed, exit 4 on any violation): moon mass bounds and
// mass-ratio ceiling, eccentricity/inclination bounds, mu = G(M_p + M_m),
// Kepler III period coherence, sibling apoapsis/periapsis non-crossing,
// epoch inheritance, per-band count caps, ladder/designation order, and
// warning-code consistency. Roche/Hill clearances are enforced per
// candidate inside the core and independently verified by
// kepler_validation_moons; recomputing the density-tier geometry here would
// duplicate core logic and risk divergence, so it is deliberately not
// repeated.
//
// Exit codes: 0 success; 2 usage; 3 input/parse failure; 4 physical-check
// violation (cannot happen with a correct core; a nonzero exit here is a
// release-blocking defect).

#include "moons/moon_plan.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "generation/rng.hpp"

namespace {

constexpr int kExitUsage = 2;
constexpr int kExitInput = 3;
constexpr int kExitPhysical = 4;

// V001-seeded game_constants values
// (migrations/V001__foundation.sql: gravitational_constant, earth_mass_kg).
constexpr double kSeededGravitationalConstant = 6.67430e-11;
constexpr double kSeededEarthMassKg = 5.9722e24;

struct Args {
    std::filesystem::path planets_path;
    std::filesystem::path moons_out;
    std::filesystem::path outcomes_out;
};

bool parse_args(int argc, char** argv, Args& out) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto next_value = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "kepler1007-moon-preview: " << name
                          << " requires a value\n";
                std::exit(kExitUsage);
            }
            return argv[++i];
        };
        if (arg == "--planets") {
            out.planets_path = next_value("--planets");
        } else if (arg == "--moons-out") {
            out.moons_out = next_value("--moons-out");
        } else if (arg == "--outcomes-out") {
            out.outcomes_out = next_value("--outcomes-out");
        } else {
            std::cerr << "kepler1007-moon-preview: unknown argument '"
                      << arg << "'\n";
            std::exit(kExitUsage);
        }
    }
    if (out.planets_path.empty()) {
        std::cerr << "kepler1007-moon-preview: --planets <tsv> is required\n";
        std::exit(kExitUsage);
    }
    return true;
}

// Splits a TSV line on tabs. Returns false when the line does not have
// exactly `expected` fields.
bool split_tsv(std::string_view line, std::size_t expected,
               std::vector<std::string_view>& fields_out) {
    fields_out.clear();
    std::size_t start = 0;
    while (true) {
        const std::size_t tab = line.find('\t', start);
        if (tab == std::string_view::npos) {
            fields_out.push_back(line.substr(start));
            break;
        }
        fields_out.push_back(line.substr(start, tab - start));
        start = tab + 1;
    }
    // A trailing '\r' (if the caller did not strip it) would land in the
    // last field; trim one defensively.
    if (!fields_out.empty()) {
        std::string_view& last = fields_out.back();
        if (!last.empty() && last.back() == '\r') {
            last.remove_suffix(1);
        }
    }
    return fields_out.size() == expected;
}

bool parse_double(std::string_view text, double& out) {
    if (text.empty()) {
        return false;
    }
    char* end = nullptr;
    const double parsed = std::strtod(std::string(text).c_str(), &end);
    if (end == nullptr || *end != '\0') {
        return false;
    }
    out = parsed;
    return true;
}

bool parse_int64(std::string_view text, std::int64_t& out) {
    if (text.empty()) {
        return false;
    }
    char* end = nullptr;
    const long long parsed =
        std::strtoll(std::string(text).c_str(), &end, 10);
    if (errno != 0 || end == nullptr || *end != '\0') {
        return false;
    }
    out = static_cast<std::int64_t>(parsed);
    return true;
}

bool parse_flag(std::string_view text, int& out) {
    if (text == "0") {
        out = 0;
        return true;
    }
    if (text == "1") {
        out = 1;
        return true;
    }
    return false;
}

// An absent payload is spelled NULL (mariadb batch convention) or empty.
bool is_absent_payload(std::string_view text) {
    return text.empty() || text == "NULL";
}

const char* decision_token(kepler::moons::MoonOutcomeDecision decision) {
    switch (decision) {
        case kepler::moons::MoonOutcomeDecision::MoonsGenerated:
            return "moons_generated";
        case kepler::moons::MoonOutcomeDecision::ZeroMoons:
            return "zero_moons";
        case kepler::moons::MoonOutcomeDecision::Skipped:
            return "skipped";
    }
    return "unknown";
}

std::string join_warnings(const std::vector<std::string>& warnings) {
    std::string joined;
    for (std::size_t k = 0; k < warnings.size(); ++k) {
        if (k > 0) {
            joined += ';';
        }
        joined += warnings[k];
    }
    return joined;
}

} // namespace

int main(int argc, char** argv) {
    Args args;
    parse_args(argc, argv, args);

    std::ifstream input(args.planets_path);
    if (!input) {
        std::cerr << "kepler1007-moon-preview: cannot open planets dump '"
                  << args.planets_path.string() << "'\n";
        return kExitInput;
    }

    // ── 1. Parse the planet dump (structural errors fail the run) ────────
    std::vector<kepler::moons::MoonPlanetInput> planets;
    std::string line;
    std::size_t line_number = 0;
    std::vector<std::string_view> fields;
    while (std::getline(input, line)) {
        ++line_number;
        if (line.empty()) {
            continue; // tolerate blank separator lines
        }
        if (!split_tsv(line, 14, fields)) {
            std::cerr << "kepler1007-moon-preview: line " << line_number
                      << " does not have 14 tab-separated fields\n";
            return kExitInput;
        }
        kepler::moons::MoonPlanetInput in;
        int flag = -1;
        // 1-2: designations (non-empty enforced by the core, which fails
        // the whole run closed on an empty designation).
        in.system_designation = std::string(fields[0]);
        in.planet_designation = std::string(fields[1]);
        // 3-5: active orbit flag + planet mass.
        if (!parse_flag(fields[2], flag)) {
            std::cerr << "kepler1007-moon-preview: line " << line_number
                      << " field 3 (has_active_orbit) must be 0 or 1\n";
            return kExitInput;
        }
        in.has_active_orbit = (flag == 1);
        if (!parse_flag(fields[3], flag)) {
            std::cerr << "kepler1007-moon-preview: line " << line_number
                      << " field 4 (has_planet_mass) must be 0 or 1\n";
            return kExitInput;
        }
        in.has_planet_mass = (flag == 1);
        if (in.has_planet_mass) {
            if (!parse_double(fields[4], in.planet_mass_kg)) {
                std::cerr << "kepler1007-moon-preview: line " << line_number
                          << " field 5 (planet_mass_kg) is unreadable\n";
                return kExitInput;
            }
        } else if (!is_absent_payload(fields[4])) {
            std::cerr << "kepler1007-moon-preview: line " << line_number
                      << " field 5 must be NULL when has_planet_mass = 0\n";
            return kExitInput;
        }
        // 6-7: planet radius.
        if (!parse_flag(fields[5], flag)) {
            std::cerr << "kepler1007-moon-preview: line " << line_number
                      << " field 6 (has_planet_radius) must be 0 or 1\n";
            return kExitInput;
        }
        in.has_planet_radius = (flag == 1);
        if (in.has_planet_radius) {
            if (!parse_double(fields[6], in.planet_radius_m)) {
                std::cerr << "kepler1007-moon-preview: line " << line_number
                          << " field 7 (planet_radius_m) is unreadable\n";
                return kExitInput;
            }
        } else if (!is_absent_payload(fields[6])) {
            std::cerr << "kepler1007-moon-preview: line " << line_number
                      << " field 7 must be NULL when has_planet_radius = 0\n";
            return kExitInput;
        }
        // 8-9: host mass.
        if (!parse_flag(fields[7], flag)) {
            std::cerr << "kepler1007-moon-preview: line " << line_number
                      << " field 8 (has_host_mass) must be 0 or 1\n";
            return kExitInput;
        }
        in.has_host_mass = (flag == 1);
        if (in.has_host_mass) {
            if (!parse_double(fields[8], in.host_mass_kg)) {
                std::cerr << "kepler1007-moon-preview: line " << line_number
                          << " field 9 (host_mass_kg) is unreadable\n";
                return kExitInput;
            }
        } else if (!is_absent_payload(fields[8])) {
            std::cerr << "kepler1007-moon-preview: line " << line_number
                      << " field 9 must be NULL when has_host_mass = 0\n";
            return kExitInput;
        }
        // 10: single-star parent.
        if (!parse_flag(fields[9], flag)) {
            std::cerr << "kepler1007-moon-preview: line " << line_number
                      << " field 10 (parent_is_single_star) must be 0 or 1\n";
            return kExitInput;
        }
        in.parent_is_single_star = (flag == 1);
        // 11-14: active-orbit elements.
        if (in.has_active_orbit) {
            if (!parse_double(fields[10], in.semi_major_axis_m) ||
                !parse_double(fields[11], in.eccentricity) ||
                !parse_double(fields[12], in.mu_m3_s2) ||
                !parse_int64(fields[13], in.epoch_game_us)) {
                std::cerr << "kepler1007-moon-preview: line " << line_number
                          << " has an unreadable active-orbit element\n";
                return kExitInput;
            }
        } else {
            for (std::size_t k = 10; k <= 13; ++k) {
                if (!is_absent_payload(fields[k])) {
                    std::cerr << "kepler1007-moon-preview: line "
                              << line_number << " field " << (k + 1)
                              << " must be NULL when has_active_orbit = 0\n";
                    return kExitInput;
                }
            }
        }
        planets.push_back(in);
    }

    if (planets.empty()) {
        std::cerr << "kepler1007-moon-preview: planets dump is empty\n";
        return kExitInput;
    }

    // ── 2. Run the production pure core ──────────────────────────────────
    kepler::moons::MoonConfig config; // the pinned K1007-013 default config
    kepler::moons::MoonConstants constants;
    constants.gravitational_constant_m3_kg1_s2 = kSeededGravitationalConstant;
    constants.earth_mass_kg = kSeededEarthMassKg;

    kepler::moons::MoonPopulationResult result;
    std::string error;
    if (!kepler::moons::generate_moon_population(planets, config, constants,
                                                 result, error)) {
        std::cerr << "kepler1007-moon-preview: generation failed: " << error
                  << '\n';
        return kExitInput;
    }

    // ── 3. Independent physical checks (fail closed) ─────────────────────
    // The outcomes are sorted by (system, planet); the input dump is NOT
    // assumed sorted, so resolve each parent input by its natural key.
    std::map<std::pair<std::string, std::string>,
             const kepler::moons::MoonPlanetInput*>
        input_by_key;
    for (const auto& in : planets) {
        input_by_key.emplace(std::make_pair(in.system_designation,
                                            in.planet_designation),
                             &in);
    }

    std::size_t checks_run = 0;
    std::size_t violations = 0;
    std::vector<std::string> violation_samples; // bounded: first 5 only
    auto check = [&](bool ok, const std::string& what) {
        ++checks_run;
        if (!ok) {
            ++violations;
            if (violation_samples.size() < 5) {
                violation_samples.push_back(what);
            }
        }
    };

    // Relative closeness (the checks below recompute physics independently
    // of the core; tiny operation-order differences are tolerated, real
    // violations are orders of magnitude larger).
    const auto rel_close = [](double a, double b, double tol) {
        if (!std::isfinite(a) || !std::isfinite(b)) {
            return false;
        }
        const double scale = std::max(std::fabs(a), std::fabs(b));
        return scale > 0.0 ? std::fabs(a - b) <= tol * scale
                           : std::fabs(a - b) <= tol;
    };

    constexpr double kFourThirdsPi = 4.0 * 3.14159265358979323846 / 3.0;

    // Outcome ordering: strictly ascending (system, planet).
    for (std::size_t k = 1; k < result.outcomes.size(); ++k) {
        const auto& prev = result.outcomes[k - 1];
        const auto& cur = result.outcomes[k];
        check(std::make_pair(prev.system_designation,
                             prev.planet_designation) <
                  std::make_pair(cur.system_designation,
                                 cur.planet_designation),
              "outcome ordering violation at index " + std::to_string(k));
    }

    // Per-system cumulative moon counter: designations are contiguous per
    // system (policy §6), not per planet — a system's second moon-bearing
    // planet continues the numbering (M01..Mk across all its planets).
    std::map<std::string, std::size_t> system_moon_seen;
    for (const kepler::moons::PlanetMoonOutcome& outcome : result.outcomes) {
        const std::string where =
            outcome.system_designation + "/" + outcome.planet_designation;
        const auto input_it = input_by_key.find(
            std::make_pair(outcome.system_designation,
                           outcome.planet_designation));
        check(input_it != input_by_key.end(),
              "no input for outcome " + where);
        if (input_it == input_by_key.end()) {
            continue;
        }
        const kepler::moons::MoonPlanetInput& in = *input_it->second;

        // ── Decision consistency ──
        switch (outcome.decision) {
            case kepler::moons::MoonOutcomeDecision::Skipped:
                check(!outcome.reason_code.empty() &&
                          outcome.moons.empty(),
                      "skipped outcome " + where +
                          " needs a reason code and no moons");
                break;
            case kepler::moons::MoonOutcomeDecision::ZeroMoons:
                check(outcome.reason_code.empty() && outcome.moons.empty(),
                      "zero_moons outcome " + where +
                          " needs no reason code and no moons");
                break;
            case kepler::moons::MoonOutcomeDecision::MoonsGenerated:
                check(outcome.reason_code.empty() &&
                          !outcome.moons.empty(),
                      "moons_generated outcome " + where +
                          " needs moons and no reason code");
                break;
        }

        // ── Band consistency ──
        const int band_index = outcome.population_band_index;
        // -1 (no band) is legal for planets skipped before classification;
        // any non-negative index must address a configured band.
        check(band_index >= -1 &&
                  (band_index < 0 ||
                   static_cast<std::size_t>(band_index) < config.bands.size()),
              "band index out of range for " + where);
        if (band_index >= 0) {
            // The recorded band must be the first window containing the
            // planet's mass (policy §3.1).
            const double mass_earth =
                in.planet_mass_kg / constants.earth_mass_kg;
            int expected_band = -1;
            for (std::size_t b = 0; b < config.bands.size(); ++b) {
                const kepler::moons::PopulationBand& band = config.bands[b];
                if (mass_earth >= band.min_mass_earth &&
                    (band.max_mass_earth == 0.0 ||
                     mass_earth < band.max_mass_earth)) {
                    expected_band = static_cast<int>(b);
                    break;
                }
            }
            check(band_index == expected_band,
                  "band classification mismatch for " + where);
        }

        // ── Subseed / input-hash identity (pinned derivation) ──
        const std::string subseed_identity =
            std::format("{}|{}|{}", result.config_identity,
                        outcome.system_designation,
                        outcome.planet_designation);
        check(outcome.planet_subseed ==
                  kepler::generation::derive_system_subseed(
                      config.seed, "k1007-moons-v1", config.generator_key,
                      config.algorithm_version, subseed_identity),
              "planet subseed derivation mismatch for " + where);
        check(outcome.inputs_hash.size() == 64,
              "inputs_hash not sha256-hex for " + where);

        if (outcome.moons.empty()) {
            continue; // nothing further to verify
        }

        // ── Per-band cap ──
        if (band_index >= 0) {
            check(outcome.moons.size() <=
                      config.bands[static_cast<std::size_t>(band_index)]
                          .max_moons,
                  "band cap exceeded for " + where);
        }

        // ── Stability geometry recomputed independently ──
        const double hill_radius =
            in.semi_major_axis_m * (1.0 - in.eccentricity) *
            std::cbrt(in.planet_mass_kg / (3.0 * in.host_mass_kg));
        const double r_out = config.hill_outer_fraction * hill_radius;
        bool parent_radius_assumed = false;
        double planet_radius_effective = 0.0;
        if (in.has_planet_radius && std::isfinite(in.planet_radius_m) &&
            in.planet_radius_m > 0.0) {
            planet_radius_effective = in.planet_radius_m;
        } else {
            parent_radius_assumed = true;
            const double mass_earth =
                in.planet_mass_kg / constants.earth_mass_kg;
            const double assumed_density =
                mass_earth >= config.giant_density_threshold_earth
                    ? config.giant_planet_assumed_density
                    : config.rocky_planet_assumed_density;
            planet_radius_effective = std::cbrt(
                3.0 * in.planet_mass_kg /
                (kFourThirdsPi * assumed_density));
        }
        const double mass_earth = in.planet_mass_kg / constants.earth_mass_kg;
        const double moon_density =
            mass_earth >= config.icy_moon_threshold_earth
                ? config.icy_moon_density
                : config.rocky_moon_density;
        const double planet_density =
            in.planet_mass_kg /
            (kFourThirdsPi * planet_radius_effective *
             planet_radius_effective * planet_radius_effective);
        const double roche_distance =
            config.roche_fluid_coefficient * planet_radius_effective *
            std::cbrt(planet_density / moon_density);
        const double a_min_periapsis =
            config.roche_clearance_factor * roche_distance;

        // ── Per-moon checks ──
        std::size_t previous_ladder_index = 0;
        double previous_apoapsis_m = 0.0;
        for (std::size_t k = 0; k < outcome.moons.size(); ++k) {
            const kepler::moons::GeneratedMoon& moon = outcome.moons[k];
            const std::string moon_where =
                where + " moon " + std::to_string(k);

            // Mass ratio within the union of the documented bands, and the
            // large-satellite flag consistent with the drawn band (the
            // regular band is strictly below large_q_min, the large band at
            // or above it; 1e-9 relative tolerance absorbs one rounding
            // step in q -> mass -> q round trip).
            const double q = moon.mass_kg / in.planet_mass_kg;
            check(q >= config.regular_q_min * (1.0 - 1e-9) &&
                      q <= config.large_q_max * (1.0 + 1e-9),
                  "mass ratio out of documented bands for " + moon_where);
            if (q < config.large_q_min * (1.0 - 1e-9)) {
                check(!moon.large_satellite_exception,
                      "regular-band moon flagged large for " + moon_where);
            } else if (q > config.large_q_min * (1.0 + 1e-9)) {
                check(moon.large_satellite_exception,
                      "large-band moon not flagged for " + moon_where);
            }

            // Bounds.
            check(std::isfinite(moon.mass_kg) && moon.mass_kg > 0.0 &&
                      std::isfinite(moon.radius_m) && moon.radius_m > 0.0 &&
                      std::isfinite(moon.semi_major_axis_m) &&
                      moon.semi_major_axis_m > 0.0 &&
                      std::isfinite(moon.mu_m3_s2) && moon.mu_m3_s2 > 0.0 &&
                      std::isfinite(moon.orbital_period_seconds) &&
                      moon.orbital_period_seconds > 0.0,
                  "non-positive/non-finite physical quantity for " +
                      moon_where);
            check(moon.eccentricity >= 0.0 &&
                      moon.eccentricity <=
                          config.max_eccentricity * (1.0 + 1e-12),
                  "eccentricity bound violated for " + moon_where);
            check(moon.inclination_deg >= 0.0 &&
                      moon.inclination_deg <= config.max_inclination_deg,
                  "inclination bound violated for " + moon_where);
            check(moon.lon_asc_node_deg >= 0.0 && moon.lon_asc_node_deg < 360.0 &&
                      moon.arg_periapsis_deg >= 0.0 &&
                      moon.arg_periapsis_deg < 360.0 &&
                      moon.mean_anomaly_at_epoch_deg >= 0.0 &&
                      moon.mean_anomaly_at_epoch_deg < 360.0,
                  "angle out of [0, 360) for " + moon_where);

            // mu = G (M_planet + M_moon) and Kepler III coherence.
            check(rel_close(moon.mu_m3_s2,
                            constants.gravitational_constant_m3_kg1_s2 *
                                (in.planet_mass_kg + moon.mass_kg),
                            1e-12),
                  "mu coherence violated for " + moon_where);
            const double period_expected =
                2.0 * 3.14159265358979323846 *
                std::sqrt(moon.semi_major_axis_m *
                              moon.semi_major_axis_m *
                              moon.semi_major_axis_m /
                          moon.mu_m3_s2);
            check(rel_close(moon.orbital_period_seconds, period_expected,
                            1e-9),
                  "Kepler III coherence violated for " + moon_where);

            // Roche clearance and Hill outer bound.
            check(moon.semi_major_axis_m * (1.0 - moon.eccentricity) >=
                      a_min_periapsis * (1.0 - 1e-9),
                  "Roche clearance violated for " + moon_where);
            check(moon.semi_major_axis_m * (1.0 + moon.eccentricity) <=
                      r_out * (1.0 + 1e-9),
                  "Hill outer bound violated for " + moon_where);
            check(moon.radius_m < planet_radius_effective,
                  "moon larger than parent for " + moon_where);

            // Epoch inheritance.
            check(moon.epoch_game_us == in.epoch_game_us,
                  "epoch not inherited for " + moon_where);

            // Stable per-moon seed derivation.
            check(moon.moon_seed == kepler::generation::derive_body_subseed(
                                        outcome.planet_subseed,
                                        moon.ladder_index),
                  "moon_seed derivation mismatch for " + moon_where);

            // Ladder order: strictly ascending across surviving moons; the
            // ladder index MAY gap (a slot dropped after the retry budget,
            // including slot 0 — policy §5/§6, core contract "may gap"), so
            // only monotonicity is asserted here (the tool cannot observe
            // the drawn count, hence no upper bound is checkable).
            check(k == 0 || moon.ladder_index > previous_ladder_index,
                  "ladder order violated for " + moon_where);
            check(moon.designation_number ==
                      ++system_moon_seen[outcome.system_designation],
                  "designation number not contiguous per system for " +
                      moon_where);
            if (k > 0) {
                check(moon.semi_major_axis_m *
                          (1.0 - moon.eccentricity) >=
                          previous_apoapsis_m * (1.0 - 1e-9),
                      "sibling apoapsis/periapsis crossing for " +
                          moon_where);
            }
            previous_ladder_index = moon.ladder_index;
            previous_apoapsis_m =
                moon.semi_major_axis_m * (1.0 + moon.eccentricity);

            // assumed-parent-radius flag consistency.
            check(moon.assumed_parent_radius == parent_radius_assumed,
                  "assumed_parent_radius flag mismatch for " + moon_where);

            // Warning codes: exact documented order and content.
            std::vector<std::string> expected_warnings;
            if (parent_radius_assumed) {
                expected_warnings.push_back("parent_radius_assumed");
            }
            if (moon.large_satellite_exception) {
                expected_warnings.push_back("large_satellite_exception");
            }
            expected_warnings.push_back("density_assumed");
            expected_warnings.push_back("inclination_plane_assumed");
            expected_warnings.push_back("synthetic_phase");
            check(moon.warnings == expected_warnings,
                  "warning list mismatch for " + moon_where);

            // Canonical hash sanity.
            check(moon.canonical_hash.size() == 64,
                  "canonical_hash not sha256-hex for " + moon_where);
        }
    }

    if (violations > 0) {
        std::cerr << "kepler1007-moon-preview: " << violations
                  << " physical-check violation(s) in " << checks_run
                  << " checks:";
        for (const std::string& sample : violation_samples) {
            std::cerr << "\n  - " << sample;
        }
        std::cerr << '\n';
        return kExitPhysical;
    }

    // ── 4. Deterministic dumps ───────────────────────────────────────────
    std::ofstream moons_file;
    std::ostream* moons_out = &std::cout;
    if (!args.moons_out.empty()) {
        moons_file.open(args.moons_out, std::ios::out | std::ios::trunc);
        if (!moons_file) {
            std::cerr << "kepler1007-moon-preview: cannot open output '"
                      << args.moons_out.string() << "'\n";
            return kExitInput;
        }
        moons_out = &moons_file;
    }
    (*moons_out)
        << "system_designation\tplanet_designation"
                 << "\tdesignation_number\tmoon_local_designation"
                 << "\tmoon_seed\tladder_index\tmass_kg\tradius_m"
                 << "\tsemi_major_axis_m\teccentricity\tinclination_deg"
                 << "\tlon_asc_node_deg\targ_periapsis_deg"
                 << "\tmean_anomaly_at_epoch_deg\tepoch_game_us"
                 << "\tmu_m3_s2\torbital_period_seconds"
                 << "\tassumed_parent_radius\tlarge_satellite_exception"
                 << "\twarnings\tcanonical_hash\n";
    for (const kepler::moons::PlanetMoonOutcome& outcome : result.outcomes) {
        for (const kepler::moons::GeneratedMoon& moon : outcome.moons) {
            (*moons_out)
                << outcome.system_designation << '\t'
                << outcome.planet_designation << '\t'
                << moon.designation_number << '\t'
                << kepler::moons::moon_local_designation(
                       outcome.system_designation, moon.designation_number)
                << '\t' << moon.moon_seed << '\t' << moon.ladder_index
                << '\t' << std::format("{}", moon.mass_kg) << '\t'
                << std::format("{}", moon.radius_m) << '\t'
                << std::format("{}", moon.semi_major_axis_m) << '\t'
                << std::format("{}", moon.eccentricity) << '\t'
                << std::format("{}", moon.inclination_deg) << '\t'
                << std::format("{}", moon.lon_asc_node_deg) << '\t'
                << std::format("{}", moon.arg_periapsis_deg) << '\t'
                << std::format("{}", moon.mean_anomaly_at_epoch_deg) << '\t'
                << moon.epoch_game_us << '\t' << std::format("{}", moon.mu_m3_s2)
                << '\t' << std::format("{}", moon.orbital_period_seconds)
                << '\t' << (moon.assumed_parent_radius ? 1 : 0) << '\t'
                << (moon.large_satellite_exception ? 1 : 0) << '\t'
                << join_warnings(moon.warnings) << '\t'
                << moon.canonical_hash << '\n';
        }
    }
    moons_out->flush();
    if (!*moons_out) {
        std::cerr << "kepler1007-moon-preview: write failure on moons dump\n";
        return kExitInput;
    }

    if (!args.outcomes_out.empty()) {
        std::ofstream outcomes_stream(
            args.outcomes_out, std::ios::out | std::ios::trunc);
        if (!outcomes_stream) {
            std::cerr << "kepler1007-moon-preview: cannot open outcomes dump '"
                      << args.outcomes_out.string() << "'\n";
            return kExitInput;
        }
        outcomes_stream
            << "system_designation\tplanet_designation\tdecision"
            << "\treason_code\tnotes\tmoon_count\tinputs_hash"
            << "\tplanet_subseed\tpopulation_band_index\n";
        for (const kepler::moons::PlanetMoonOutcome& outcome :
             result.outcomes) {
            outcomes_stream
                << outcome.system_designation << '\t'
                << outcome.planet_designation << '\t'
                << decision_token(outcome.decision) << '\t'
                << (outcome.reason_code.empty() ? std::string("NULL")
                                                : outcome.reason_code)
                << '\t'
                << (outcome.notes.empty() ? std::string("NULL") : outcome.notes)
                << '\t' << outcome.moons.size() << '\t' << outcome.inputs_hash
                << '\t' << outcome.planet_subseed << '\t'
                << (outcome.population_band_index < 0
                        ? std::string("NULL")
                        : std::to_string(outcome.population_band_index))
                << '\n';
        }
        outcomes_stream.flush();
        if (!outcomes_stream) {
            std::cerr
                << "kepler1007-moon-preview: write failure on outcomes dump\n";
            return kExitInput;
        }
    }

    // ── 5. Human summary (stderr; the dumps carry the content) ───────────
    std::size_t count_generated = 0;
    std::size_t count_zero = 0;
    std::size_t count_skipped = 0;
    std::size_t total_moons = 0;
    std::map<std::string, std::size_t> moons_per_band;
    std::map<std::string, std::size_t> moons_per_system;
    std::map<std::string, std::size_t> skip_reasons;
    std::map<std::string, std::size_t> note_kinds;
    for (const kepler::moons::PlanetMoonOutcome& outcome : result.outcomes) {
        switch (outcome.decision) {
            case kepler::moons::MoonOutcomeDecision::MoonsGenerated:
                ++count_generated;
                break;
            case kepler::moons::MoonOutcomeDecision::ZeroMoons:
                ++count_zero;
                break;
            case kepler::moons::MoonOutcomeDecision::Skipped:
                ++count_skipped;
                ++skip_reasons[outcome.reason_code];
                break;
        }
        total_moons += outcome.moons.size();
        moons_per_system[outcome.system_designation] += outcome.moons.size();
        if (outcome.population_band_index >= 0) {
            moons_per_band[config.bands[static_cast<std::size_t>(
                               outcome.population_band_index)]
                               .name] += outcome.moons.size();
        }
        if (!outcome.notes.empty()) {
            // Histogram on the note kind (before the ':' payload).
            const std::string::size_type colon = outcome.notes.find(':');
            note_kinds[outcome.notes.substr(0, colon)] += 1;
        }
    }

    std::cerr << "kepler1007-moon-preview: run identity\n"
              << "  generator_key=" << config.generator_key
              << " algorithm_version=" << config.algorithm_version
              << " policy_version=" << config.policy_version << '\n'
              << "  seed=" << result.seed
              << " config_identity=" << result.config_identity << '\n'
              << "  constants: G=" << std::format("{}", constants.gravitational_constant_m3_kg1_s2)
              << " earth_mass_kg=" << std::format("{}", constants.earth_mass_kg)
              << '\n'
              << "  planets=" << planets.size()
              << " outcomes=" << result.outcomes.size() << '\n'
              << "  decisions: moons_generated=" << count_generated
              << " zero_moons=" << count_zero << " skipped=" << count_skipped
              << '\n'
              << "  total_moons=" << total_moons << '\n';
    for (const auto& [band_name, count] : moons_per_band) {
        std::cerr << "    band " << band_name << ": " << count << " moons\n";
    }
    if (!skip_reasons.empty()) {
        std::cerr << "  skip reasons:";
        for (const auto& [reason, count] : skip_reasons) {
            std::cerr << ' ' << reason << '=' << count;
        }
        std::cerr << '\n';
    }
    if (!note_kinds.empty()) {
        std::cerr << "  notes:";
        for (const auto& [kind, count] : note_kinds) {
            std::cerr << ' ' << kind << '=' << count;
        }
        std::cerr << '\n';
    }
    std::cerr << "  physical checks: " << checks_run << " run, 0 violations\n"
              << "  batch_hash=" << result.batch_hash << '\n';

    std::cerr << "  per-system moon counts:\n";
    for (const auto& [system, count] : moons_per_system) {
        std::cerr << "    " << system << ": " << count << '\n';
    }
    std::cerr << "  per-planet outcomes:\n";
    for (const kepler::moons::PlanetMoonOutcome& outcome : result.outcomes) {
        std::cerr << "    " << outcome.system_designation << " "
                  << outcome.planet_designation << ": ";
        switch (outcome.decision) {
            case kepler::moons::MoonOutcomeDecision::MoonsGenerated:
                std::cerr << outcome.moons.size() << " moons";
                if (!outcome.notes.empty()) {
                    std::cerr << " (" << outcome.notes << ')';
                }
                break;
            case kepler::moons::MoonOutcomeDecision::ZeroMoons:
                std::cerr << "zero_moons";
                break;
            case kepler::moons::MoonOutcomeDecision::Skipped:
                std::cerr << "skipped (" << outcome.reason_code << ')';
                break;
        }
        std::cerr << '\n';
    }

    return 0;
}