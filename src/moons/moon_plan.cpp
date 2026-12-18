// K1007-013: pure deterministic moon-population core implementation.
// See moon_plan.hpp and assignments/K1007-013/moon-generation-policy.md.

#include "moons/moon_plan.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <string>
#include <utility>

#include "catalog/sha256.hpp"
#include "generation/canonical.hpp"
#include "generation/orbital_math.hpp"
#include "generation/rng.hpp"

namespace kepler::moons {
namespace {

constexpr double kFourThirdsPi = 4.0 * generation::kPi / 3.0;

// Render a double or <none> (generation/canonical.hpp convention).
std::string opt_double(bool present, double value) {
    return present ? std::format("{}", value) : std::string("<none>");
}

// Canonical planet-input text (moon_population_outcomes.inputs_hash input;
// pure input state only — run/config identity lives in the run triple).
std::string canonical_planet_inputs(const MoonPlanetInput& in) {
    std::string text;
    text += "moon-planet-inputs-v1\n";
    text += std::format("system={}\n", generation::escape_identity(in.system_designation));
    text += std::format("parent={}\n", generation::escape_identity(in.planet_designation));
    text += std::format("has_active_orbit={}\n", in.has_active_orbit ? 1 : 0);
    text += std::format("planet_mass_kg={}\n",
                        opt_double(in.has_planet_mass, in.planet_mass_kg));
    text += std::format("planet_radius_m={}\n",
                        opt_double(in.has_planet_radius, in.planet_radius_m));
    text += std::format("semi_major_axis_m={}\n",
                        opt_double(in.has_active_orbit, in.semi_major_axis_m));
    text += std::format("eccentricity={}\n",
                        opt_double(in.has_active_orbit, in.eccentricity));
    text += std::format("mu_m3_s2={}\n",
                        opt_double(in.has_active_orbit, in.mu_m3_s2));
    text += std::format("epoch_game_us={}\n",
                        in.has_active_orbit
                            ? std::format("{}", in.epoch_game_us)
                            : std::string("<none>"));
    text += std::format("has_host_mass={}\n", in.has_host_mass ? 1 : 0);
    text += std::format("host_mass_kg={}\n",
                        opt_double(in.has_host_mass, in.host_mass_kg));
    text += std::format("parent_is_single_star={}\n",
                        in.parent_is_single_star ? 1 : 0);
    return text;
}

// Per-moon canonical text (policy §6). Field order is part of
// algorithm_version; identity fields are escaped so content cannot forge
// record boundaries.
std::string canonical_moon_text(const MoonPlanetInput& in,
                                const GeneratedMoon& moon,
                                const MoonConfig& config,
                                const std::string& config_identity,
                                double parent_radius_effective,
                                bool parent_radius_assumed) {
    std::string text;
    text += "moon-canonical-v1\n";
    text += std::format("policy={}\n", config.policy_version);
    text += std::format("algorithm={}\n", config.algorithm_version);
    text += std::format("config={}\n", config_identity);
    text += std::format("system={}\n",
                        generation::escape_identity(in.system_designation));
    text += std::format("parent={}\n",
                        generation::escape_identity(in.planet_designation));
    text += std::format("index={}\n", moon.ladder_index);
    text += std::format("moon_seed={}\n", moon.moon_seed);
    text += std::format("mass_kg={}\n", moon.mass_kg);
    text += std::format("radius_m={}\n", moon.radius_m);
    text += std::format("semi_major_axis_m={}\n", moon.semi_major_axis_m);
    text += std::format("eccentricity={}\n", moon.eccentricity);
    text += std::format("inclination_deg={}\n", moon.inclination_deg);
    text += std::format("lon_asc_node_deg={}\n", moon.lon_asc_node_deg);
    text += std::format("arg_periapsis_deg={}\n", moon.arg_periapsis_deg);
    text += std::format("mean_anomaly_at_epoch_deg={}\n",
                        moon.mean_anomaly_at_epoch_deg);
    text += std::format("epoch_game_us={}\n", moon.epoch_game_us);
    text += std::format("mu_m3_s2={}\n", moon.mu_m3_s2);
    text += std::format("parent_semi_major_axis_m={}\n", in.semi_major_axis_m);
    text += std::format("parent_eccentricity={}\n", in.eccentricity);
    text += std::format("parent_mass_kg={}\n", in.planet_mass_kg);
    text += std::format("parent_radius_m={}\n",
                        parent_radius_assumed
                            ? std::format("assumed:{}", parent_radius_effective)
                            : std::format("{}", parent_radius_effective));
    text += std::format("parent_mu_m3_s2={}\n", in.mu_m3_s2);
    text += std::format("host_mass_kg={}\n", in.host_mass_kg);
    return text;
}

// Finite and > 0 (masses, mu, periods).
bool finite_positive(double v) { return std::isfinite(v) && v > 0.0; }

} // namespace

std::string moon_local_designation(std::string_view system_designation,
                                   std::size_t designation_number) {
    return std::format("{}-M{:02d}", system_designation, designation_number);
}

std::string moon_display_name(std::string_view system_designation,
                              std::size_t designation_number) {
    return std::format("{} moon {}", system_designation, designation_number);
}

bool generate_moon_population(const std::vector<MoonPlanetInput>& planets,
                              const MoonConfig& config,
                              const MoonConstants& constants,
                              MoonPopulationResult& result_out,
                              std::string& error_out) {
    // ── 1. Fail-closed config/constant validation ────────────────────────
    if (!config.validate(error_out)) {
        return false;
    }
    if (!finite_positive(constants.gravitational_constant_m3_kg1_s2)) {
        error_out = "MoonConstants.gravitational_constant must be finite and > 0";
        return false;
    }
    if (!finite_positive(constants.earth_mass_kg)) {
        error_out = "MoonConstants.earth_mass_kg must be finite and > 0";
        return false;
    }

    // ── 2. Deterministic input order (policy §2) ─────────────────────────
    std::vector<const MoonPlanetInput*> sorted;
    sorted.reserve(planets.size());
    for (const auto& in : planets) {
        if (in.system_designation.empty() || in.planet_designation.empty()) {
            error_out = "planet input with empty system/planet designation";
            return false;
        }
        sorted.push_back(&in);
    }
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const MoonPlanetInput* a, const MoonPlanetInput* b) {
                         if (a->system_designation != b->system_designation) {
                             return a->system_designation <
                                    b->system_designation;
                         }
                         return a->planet_designation < b->planet_designation;
                     });
    for (std::size_t k = 1; k < sorted.size(); ++k) {
        if (sorted[k]->system_designation == sorted[k - 1]->system_designation &&
            sorted[k]->planet_designation == sorted[k - 1]->planet_designation) {
            error_out = "duplicate planet input: '" +
                        sorted[k]->system_designation + "' / '" +
                        sorted[k]->planet_designation + "'";
            return false;
        }
    }

    const std::string config_identity = config.config_identity();
    result_out = MoonPopulationResult{};
    result_out.config_identity = config_identity;
    result_out.seed = config.seed;

    // Per-system contiguous moon designation counters (policy §6): k runs
    // 1..N over a system's surviving moons in processing order (systems by
    // internal_designation, planets by local_designation), so
    // "<system>-M<k>" stays UNIQUE within a system under the existing
    // uq_bodies_system_designation constraint. Keyed by designation, never
    // iterated, so ordering is deterministic.
    std::map<std::string, std::size_t> system_moon_count;

    // ── 3. Per-planet generation (policy §3–§5) ──────────────────────────
    for (const MoonPlanetInput* in_ptr : sorted) {
        const MoonPlanetInput& in = *in_ptr;
        PlanetMoonOutcome outcome;
        outcome.system_designation = in.system_designation;
        outcome.planet_designation = in.planet_designation;
        outcome.inputs_hash = catalog::Sha256::hex_of(canonical_planet_inputs(in));

        // Per-planet subseed: pinned derivation over the run identity, the
        // config identity and the planet's natural identity (policy §4).
        const std::string subseed_identity =
            std::format("{}|{}|{}", config_identity, in.system_designation,
                        in.planet_designation);
        outcome.planet_subseed = generation::derive_system_subseed(
            config.seed, "k1007-moons-v1", config.generator_key,
            config.algorithm_version, subseed_identity);

        // ── Eligibility gates (checked in this documented order; the
        //    first violation decides the reason code) ──
        if (!in.has_active_orbit) {
            outcome.decision = MoonOutcomeDecision::Skipped;
            outcome.reason_code = "parent_not_activated";
            result_out.outcomes.push_back(std::move(outcome));
            continue;
        }
        if (!in.has_planet_mass || !finite_positive(in.planet_mass_kg)) {
            outcome.decision = MoonOutcomeDecision::Skipped;
            outcome.reason_code = "parent_mass_unavailable";
            result_out.outcomes.push_back(std::move(outcome));
            continue;
        }
        if (!in.has_host_mass || !finite_positive(in.host_mass_kg)) {
            outcome.decision = MoonOutcomeDecision::Skipped;
            outcome.reason_code = "host_mass_unavailable";
            result_out.outcomes.push_back(std::move(outcome));
            continue;
        }
        if (!in.parent_is_single_star) {
            outcome.decision = MoonOutcomeDecision::Skipped;
            outcome.reason_code = "host_hierarchy_ambiguous";
            result_out.outcomes.push_back(std::move(outcome));
            continue;
        }
        if (!finite_positive(in.semi_major_axis_m) ||
            !std::isfinite(in.eccentricity) || in.eccentricity < 0.0 ||
            in.eccentricity >= 1.0 || !finite_positive(in.mu_m3_s2) ||
            in.epoch_game_us < 0) {
            outcome.decision = MoonOutcomeDecision::Skipped;
            outcome.reason_code = "parent_orbit_invalid";
            result_out.outcomes.push_back(std::move(outcome));
            continue;
        }

        // ── Population band classification (policy §3.1) ──
        const double mass_earth = in.planet_mass_kg / constants.earth_mass_kg;
        int band_index = -1;
        for (std::size_t k = 0; k < config.bands.size(); ++k) {
            const PopulationBand& band = config.bands[k];
            if (mass_earth >= band.min_mass_earth &&
                (band.max_mass_earth == 0.0 ||
                 mass_earth < band.max_mass_earth)) {
                band_index = static_cast<int>(k);
                break;
            }
        }
        if (band_index < 0) {
            outcome.decision = MoonOutcomeDecision::Skipped;
            outcome.reason_code = "no_population_band";
            result_out.outcomes.push_back(std::move(outcome));
            continue;
        }
        outcome.population_band_index = band_index;
        const PopulationBand& band = config.bands[static_cast<std::size_t>(band_index)];

        // ── Stability geometry (policy §3.2/§3.4) ──
        // Hill radius at periapsis (conservative).
        const double hill_radius =
            in.semi_major_axis_m * (1.0 - in.eccentricity) *
            std::cbrt(in.planet_mass_kg / (3.0 * in.host_mass_kg));
        if (!std::isfinite(hill_radius) || hill_radius <= 0.0) {
            outcome.decision = MoonOutcomeDecision::Skipped;
            outcome.reason_code = "hill_sphere_too_small";
            result_out.outcomes.push_back(std::move(outcome));
            continue;
        }
        const double r_out = config.hill_outer_fraction * hill_radius;

        // Effective planet radius: observed (P0/P1) or the documented P2
        // assumed tier (policy §3.4). The assumption is recorded, never
        // fabricated into an observed value.
        bool parent_radius_assumed = false;
        double planet_radius_effective = 0.0;
        if (in.has_planet_radius && finite_positive(in.planet_radius_m)) {
            planet_radius_effective = in.planet_radius_m;
        } else {
            parent_radius_assumed = true;
            const double assumed_density =
                mass_earth >= config.giant_density_threshold_earth
                    ? config.giant_planet_assumed_density
                    : config.rocky_planet_assumed_density;
            planet_radius_effective =
                std::cbrt(3.0 * in.planet_mass_kg /
                          (kFourThirdsPi * assumed_density));
        }
        if (!finite_positive(planet_radius_effective)) {
            outcome.decision = MoonOutcomeDecision::Skipped;
            outcome.reason_code = "parent_radius_invalid";
            result_out.outcomes.push_back(std::move(outcome));
            continue;
        }

        // Moon density tier (policy §3.3): icy for giant-class parents,
        // rocky below the documented threshold.
        const double moon_density =
            mass_earth >= config.icy_moon_threshold_earth
                ? config.icy_moon_density
                : config.rocky_moon_density;

        // Fluid Roche distance with the planet's mean density; the inner
        // limit is the clearance-applied minimum periapsis.
        const double planet_density =
            in.planet_mass_kg /
            (kFourThirdsPi * planet_radius_effective *
             planet_radius_effective * planet_radius_effective);
        const double roche_distance =
            config.roche_fluid_coefficient * planet_radius_effective *
            std::cbrt(planet_density / moon_density);
        const double a_min_periapsis =
            config.roche_clearance_factor * roche_distance;

        if (!(r_out > a_min_periapsis)) {
            outcome.decision = MoonOutcomeDecision::Skipped;
            outcome.reason_code = "no_stable_slot";
            result_out.outcomes.push_back(std::move(outcome));
            continue;
        }

        // ── Count and anchor draws (policy §3.1/§3.2) ──
        generation::SeededStream planet_stream(outcome.planet_subseed);
        const double u_count = planet_stream.uniform_unit();
        std::size_t drawn_count = band.probabilities.size() - 1;
        {
            double cumulative = 0.0;
            for (std::size_t k = 0; k < band.probabilities.size(); ++k) {
                cumulative += band.probabilities[k];
                if (cumulative > u_count) {
                    drawn_count = k;
                    break;
                }
            }
        }
        drawn_count = std::min(drawn_count, band.max_moons);

        const double u_anchor = planet_stream.uniform_range(
            config.outer_anchor_margin_min, config.outer_anchor_margin_max);
        const double a_outermost = r_out / u_anchor;

        // Ladder fit: slots sit at a_outermost / spacing^k for
        // k = 0..n-1 (index 0 innermost => the outermost slot is the
        // anchor itself). Trim to the largest n whose innermost slot
        // still clears the Roche limit (policy §5 — never crammed, never
        // padded). If not even the anchor slot clears, no slot fits at
        // all and the planet takes the zero-moon path below.
        std::size_t fitting_count = 0;
        {
            double a = a_outermost;
            while (fitting_count < drawn_count && a >= a_min_periapsis) {
                ++fitting_count;
                a /= config.sibling_spacing_factor;
            }
        }
        const std::size_t effective_count = fitting_count;

        // ── Candidate generation + bounded validation (policy §5) ──
        std::size_t dropped_count = 0;
        outcome.moons.reserve(effective_count);
        for (std::size_t i = 0; i < effective_count; ++i) {
            const std::uint64_t moon_seed =
                generation::derive_body_subseed(outcome.planet_subseed, i);
            generation::SeededStream moon_stream(moon_seed);

            GeneratedMoon moon;
            moon.moon_seed = moon_seed;
            moon.ladder_index = i;
            moon.epoch_game_us = in.epoch_game_us;
            moon.assumed_parent_radius = parent_radius_assumed;

            bool accepted = false;
            for (std::size_t attempt = 0;
                 attempt <= config.max_candidate_retries && !accepted;
                 ++attempt) {
                // Fixed draw order (policy §4; part of algorithm_version).
                const double u_band = moon_stream.uniform_unit();
                const bool large_band = u_band >= config.regular_q_fraction;
                const double q_lo =
                    large_band ? config.large_q_min : config.regular_q_min;
                const double q_hi =
                    large_band ? config.large_q_max : config.regular_q_max;
                const double u_q = moon_stream.uniform_unit();
                // Log-uniform mass ratio (policy §3.3):
                // q = exp(ln q_lo + u (ln q_hi - ln q_lo)).
                const double q = std::exp(std::log(q_lo) +
                                          u_q * (std::log(q_hi) -
                                                 std::log(q_lo)));
                const double u_e = moon_stream.uniform_unit();
                const double e = u_e * config.max_eccentricity;
                const double u_inc = moon_stream.uniform_unit();
                const double inclination = u_inc * config.max_inclination_deg;
                const double node = moon_stream.uniform_angle_deg();
                const double argp = moon_stream.uniform_angle_deg();
                const double mean_anomaly = moon_stream.uniform_angle_deg();

                const double moon_mass = q * in.planet_mass_kg;
                const double moon_radius = std::cbrt(
                    3.0 * moon_mass / (kFourThirdsPi * moon_density));

                // Ladder position by repeated division (only correctly
                // rounded +-*/ ops — no pow; orbital_math §floating-point
                // policy). Index 0 is innermost: a_i = a_outer /
                // spacing^(effective_count-1-i).
                double a = a_outermost;
                for (std::size_t step = 0;
                     step < effective_count - 1 - i; ++step) {
                    a /= config.sibling_spacing_factor;
                }

                const double mu = generation::mu_from_parent_mass(
                    constants.gravitational_constant_m3_kg1_s2,
                    in.planet_mass_kg, moon_mass);
                const double period =
                    generation::period_seconds_from_semi_major_axis(mu, a);

                // ── Validation (fail-closed per moon; REQ-013-003) ──
                const bool valid =
                    q < 1.0 &&
                    finite_positive(moon_mass) && finite_positive(moon_radius) &&
                    finite_positive(a) && std::isfinite(e) &&
                    std::isfinite(inclination) && std::isfinite(node) &&
                    std::isfinite(argp) && std::isfinite(mean_anomaly) &&
                    a * (1.0 - e) >= a_min_periapsis &&
                    a * (1.0 + e) <= r_out &&
                    moon_radius < planet_radius_effective &&
                    finite_positive(mu) && finite_positive(period);
                if (!valid) {
                    continue; // redraw within the bounded budget
                }

                moon.mass_kg = moon_mass;
                moon.radius_m = moon_radius;
                moon.semi_major_axis_m = a;
                moon.eccentricity = e;
                moon.inclination_deg = inclination;
                moon.lon_asc_node_deg = node;
                moon.arg_periapsis_deg = argp;
                moon.mean_anomaly_at_epoch_deg = mean_anomaly;
                moon.mu_m3_s2 = mu;
                moon.orbital_period_seconds = period;
                moon.large_satellite_exception = large_band;
                accepted = true;
            }

            if (!accepted) {
                ++dropped_count;
                continue; // recorded below; the planet continues
            }

            moon.warnings.reserve(5);
            if (parent_radius_assumed) {
                moon.warnings.push_back("parent_radius_assumed");
            }
            if (moon.large_satellite_exception) {
                moon.warnings.push_back("large_satellite_exception");
            }
            moon.warnings.push_back("density_assumed");
            moon.warnings.push_back("inclination_plane_assumed");
            moon.warnings.push_back("synthetic_phase");

            moon.canonical_text = canonical_moon_text(
                in, moon, config, config_identity, planet_radius_effective,
                parent_radius_assumed);
            moon.canonical_hash =
                catalog::Sha256::hex_of(moon.canonical_text);
            outcome.moons.push_back(std::move(moon));
        }

        // ── Designation numbers: contiguous per SYSTEM over surviving
        //    moons in processing order (policy §6: "<system>-M<k>",
        //    UNIQUE within system by uq_bodies_system_designation; retry
        //    gaps are not reflected in names; the stable run identity is
        //    moon_seed). Presentation identity only. ──
        for (std::size_t k = 0; k < outcome.moons.size(); ++k) {
            outcome.moons[k].designation_number =
                ++system_moon_count[in.system_designation];
        }

        // ── Deterministic bounded notes + decision (policy §5) ──
        std::vector<std::string> notes;
        if (effective_count < drawn_count) {
            notes.push_back(std::format("trimmed_to_fit_stability:requested={};kept={}",
                                        drawn_count, effective_count));
        }
        if (dropped_count > 0) {
            notes.push_back(std::format("dropped_after_retry_budget:count={}",
                                        dropped_count));
        }
        for (std::size_t k = 0; k < notes.size(); ++k) {
            if (k > 0) {
                outcome.notes += ";";
            }
            outcome.notes += notes[k];
        }
        outcome.decision = outcome.moons.empty()
                               ? MoonOutcomeDecision::ZeroMoons
                               : MoonOutcomeDecision::MoonsGenerated;
        result_out.outcomes.push_back(std::move(outcome));
    }

    // ── 4. Batch hash (policy §6): header + all canonical texts in
    //        (system, planet, ladder-index) order — outcomes are already
    //        sorted and moons are index-ascending. ──
    std::string batch_text = "k1007-moon-batch-v1\n";
    for (const PlanetMoonOutcome& outcome : result_out.outcomes) {
        for (const GeneratedMoon& moon : outcome.moons) {
            batch_text += moon.canonical_text;
        }
    }
    result_out.batch_hash = catalog::Sha256::hex_of(batch_text);
    error_out.clear();
    return true;
}

} // namespace kepler::moons