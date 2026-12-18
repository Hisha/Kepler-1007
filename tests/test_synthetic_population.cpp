#include "sim/kepler_propagation.hpp"
#include "universe_generation/population.hpp"
#include "universe_generation/universe_generation.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <future>
#include <iostream>
#include <limits>
#include <numbers>
#include <unordered_set>
#include <string>
#include <vector>

namespace {

using kepler::universe_generation::population::Architecture;
using kepler::universe_generation::population::Body;
using kepler::universe_generation::population::BodyRole;
using kepler::universe_generation::population::Config;
using kepler::universe_generation::population::GenerationConstants;
using kepler::universe_generation::population::SystemInput;
using kepler::universe_generation::population::SystemPopulation;

int checks = 0;
int failures = 0;

void check(bool condition, const char* name) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << name << '\n';
    }
}

GenerationConstants constants() {
    return GenerationConstants{
        6.67430e-11, 1.98847e30, 6.957e8, 5.9722e24,
        1.495978707e11, 3.828e26};
}

SystemInput input_for(std::uint64_t ordinal) {
    kepler::universe_generation::Config v1_config;
    const auto v1 = kepler::universe_generation::generate_system(
        ordinal, v1_config);
    return SystemInput{ordinal, v1.stable_key, v1.canonical_hash,
                       v1.star_mass_kg, v1.star_radius_m,
                       v1.star_temperature_k};
}

bool generate(const SystemInput& input, const Config& config,
              SystemPopulation& result) {
    std::string error;
    if (!kepler::universe_generation::population::generate_system_population(
            input, config, constants(), result, error)) {
        std::cerr << "unexpected generation failure: " << error << '\n';
        return false;
    }
    return true;
}

const Body* find_role(const SystemPopulation& result, BodyRole role) {
    const auto it = std::find_if(
        result.bodies.begin(), result.bodies.end(),
        [role](const Body& body) { return body.role == role; });
    return it == result.bodies.end() ? nullptr : &*it;
}

std::vector<const Body*> planets(const SystemPopulation& result) {
    std::vector<const Body*> out;
    for (const Body& body : result.bodies) {
        if (body.role == BodyRole::Planet) out.push_back(&body);
    }
    std::sort(out.begin(), out.end(), [](const Body* lhs, const Body* rhs) {
        return lhs->orbit->semi_major_axis_m < rhs->orbit->semi_major_axis_m;
    });
    return out;
}

void check_finite_body(const Body& body) {
    check(body.confidence_tier == "P2", "generated-body-confidence-p2");
    check(std::isfinite(body.mass_kg) && body.mass_kg > 0.0,
          "generated-body-positive-mass");
    check(std::isfinite(body.radius_m) && body.radius_m > 0.0,
          "generated-body-positive-radius");
    if (body.role == BodyRole::Planet) {
        check(body.orbit.has_value(), "generated-planet-has-orbit");
        check(std::isfinite(body.equilibrium_temperature_k.value_or(
                                std::numeric_limits<double>::quiet_NaN())) &&
                  body.equilibrium_temperature_k.value_or(0.0) > 0.0,
              "generated-planet-positive-temperature-proxy");
        double low_mass_earth = 0.0;
        double high_mass_earth = 0.0;
        double density = 0.0;
        switch (body.planet_class) {
        case kepler::universe_generation::population::PlanetClass::Rocky:
            low_mass_earth = 0.1;
            high_mass_earth = 2.0;
            density = 5500.0;
            break;
        case kepler::universe_generation::population::PlanetClass::SuperEarth:
            low_mass_earth = 2.0;
            high_mass_earth = 10.0;
            density = 4500.0;
            break;
        case kepler::universe_generation::population::PlanetClass::Neptunian:
            low_mass_earth = 10.0;
            high_mass_earth = 100.0;
            density = 1600.0;
            break;
        case kepler::universe_generation::population::PlanetClass::Giant:
            low_mass_earth = 100.0;
            high_mass_earth = 1000.0;
            density = 1300.0;
            break;
        }
        const double mass_earth = body.mass_kg / 5.9722e24;
        check(mass_earth >= low_mass_earth && mass_earth <= high_mass_earth,
              "planet-mass-in-class-range");
        check(body.assumed_density_kg_m3 == density,
              "planet-density-matches-class-policy");
        const double expected_radius =
            std::cbrt(3.0 * body.mass_kg /
                      (4.0 * std::numbers::pi_v<double> * density));
        check(std::abs(body.radius_m - expected_radius) <
                  expected_radius * 1.0e-12,
              "planet-radius-matches-density-policy");
    }
    if (body.orbit) {
        const auto& orbit = *body.orbit;
        check(std::isfinite(orbit.semi_major_axis_m) &&
                  orbit.semi_major_axis_m > 0.0,
              "orbit-positive-semimajor-axis");
        check(std::isfinite(orbit.eccentricity) &&
                  orbit.eccentricity >= 0.0 && orbit.eccentricity < 1.0,
              "orbit-eccentricity-range");
        check(std::isfinite(orbit.mu_m3_s2) && orbit.mu_m3_s2 > 0.0,
              "orbit-positive-mu");
        check(std::isfinite(orbit.period_seconds) &&
                  orbit.period_seconds > 0.0,
              "orbit-positive-period");
        check(orbit.epoch_game_us == 0, "generated-epoch-is-stable-zero");
    }
}

void check_barycentric_pair(const SystemPopulation& result) {
    const Body* primary = find_role(result, BodyRole::PrimaryStar);
    const Body* secondary = find_role(result, BodyRole::SecondaryStar);
    const Body* barycenter = find_role(result, BodyRole::Barycenter);
    check(primary && secondary && primary->orbit && secondary->orbit,
          "binary-component-orbits-present");
    if (!(primary && secondary && primary->orbit && secondary->orbit)) return;
    const double total_mass = primary->mass_kg + secondary->mass_kg;
    const double mass_ratio = secondary->mass_kg / primary->mass_kg;
    const double separation = primary->orbit->semi_major_axis_m +
                              secondary->orbit->semi_major_axis_m;
    check(mass_ratio >= 0.20 && mass_ratio <= 0.80,
          "binary-mass-ratio-in-policy-range");
    check(separation >= 0.05 * 1.495978707e11 &&
              separation <= 20.0 * 1.495978707e11,
          "binary-separation-in-policy-range");
    check(primary->orbit->eccentricity >= 0.0 &&
              primary->orbit->eccentricity <= 0.35,
          "binary-eccentricity-in-policy-range");
    check(primary->orbit->inclination_deg >= 0.0 &&
              primary->orbit->inclination_deg <= 10.0,
          "binary-inclination-in-policy-range");
    check(barycenter && barycenter->mass_kg == total_mass,
          "barycenter-mass-equals-component-total");
    check(secondary->radius_m > 0.0 && secondary->temperature_k >= 1000.0 &&
              secondary->luminosity_w > 0.0 &&
              !secondary->spectral_class.empty(),
          "secondary-stellar-properties-present");
    const double axis_sum = primary->orbit->semi_major_axis_m +
                            secondary->orbit->semi_major_axis_m;
    check(std::abs(primary->mass_kg * primary->orbit->semi_major_axis_m -
                   secondary->mass_kg *
                       secondary->orbit->semi_major_axis_m) <
              total_mass * axis_sum * 1e-12,
          "binary-barycentric-semimajor-axis-ratio");
    check(std::abs(primary->orbit->period_seconds -
                   secondary->orbit->period_seconds) <
              primary->orbit->period_seconds * 1e-12,
          "binary-common-period");
    check(primary->orbit->mean_anomaly_at_epoch_deg ==
              secondary->orbit->mean_anomaly_at_epoch_deg &&
              std::abs(std::remainder(
                           secondary->orbit->argument_periapsis_deg -
                               primary->orbit->argument_periapsis_deg,
                           360.0)) - 180.0 < 1.0e-12,
          "binary-opposition-uses-periapsis-rotation");

    for (const std::int64_t time_us :
         {0LL, 63'198'000'000'000LL, 1'000'000'000'000'000LL}) {
        kepler::sim::Vec3d p{};
        kepler::sim::Vec3d s{};
        std::string error;
        const auto& po = *primary->orbit;
        const auto& so = *secondary->orbit;
        const kepler::sim::KeplerElements pe{
            po.semi_major_axis_m, po.eccentricity, po.inclination_deg,
            po.longitude_ascending_node_deg, po.argument_periapsis_deg,
            po.mean_anomaly_at_epoch_deg, po.epoch_game_us, po.mu_m3_s2};
        const kepler::sim::KeplerElements se{
            so.semi_major_axis_m, so.eccentricity, so.inclination_deg,
            so.longitude_ascending_node_deg, so.argument_periapsis_deg,
            so.mean_anomaly_at_epoch_deg, so.epoch_game_us, so.mu_m3_s2};
        check(kepler::sim::propagate_position(pe, time_us, p, error),
              "primary-propagation-succeeds");
        error.clear();
        check(kepler::sim::propagate_position(se, time_us, s, error),
              "secondary-propagation-succeeds");
        const double residual = std::sqrt(
            std::pow(primary->mass_kg * p.x + secondary->mass_kg * s.x, 2) +
            std::pow(primary->mass_kg * p.y + secondary->mass_kg * s.y, 2) +
            std::pow(primary->mass_kg * p.z + secondary->mass_kg * s.z, 2));
        const double scale = total_mass * axis_sum;
        check(std::isfinite(residual) && residual <= scale * 1e-10,
              "barycentric-center-of-mass-remains-zero");
    }
}

} // namespace

int main() {
    using namespace kepler::universe_generation::population;
    std::string error;
    Config defaults;
    GenerationConstants physical = constants();
    check(defaults.validate(error), "default-policy-valid");
    check(physical.validate(error), "default-constants-valid");
    const std::string original_identity = defaults.identity(physical);
    Config changed = defaults;
    changed.seed += 1;
    check(original_identity != changed.identity(physical),
          "seed-changes-config-identity");
    changed = defaults;
    changed.binary_fraction = 0.2;
    check(original_identity != changed.identity(physical),
          "policy-parameter-changes-config-identity");
    GenerationConstants changed_constants = physical;
    changed_constants.solar_mass_kg *= 1.001;
    check(original_identity != defaults.identity(changed_constants),
          "physical-constant-changes-config-identity");
    changed = defaults;
    changed.policy_version += "-next";
    check(original_identity != changed.identity(physical),
          "policy-version-changes-config-identity");
    changed = defaults;
    changed.maximum_planets = 16;
    check(!changed.validate(error), "planet-cap-above-15-rejected");
    changed = defaults;
    changed.binary_fraction = std::numeric_limits<double>::quiet_NaN();
    check(!changed.validate(error), "nan-policy-value-rejected");
    changed = defaults;
    changed.seed = UINT64_MAX;
    check(!changed.validate(error), "oversized-seed-rejected");

    const SystemInput single_input = input_for(102);
    const auto v1_primary =
        kepler::universe_generation::generate_system(
            single_input.ordinal, kepler::universe_generation::Config{});
    Config single = defaults;
    single.binary_fraction = 0.0;
    SystemPopulation first;
    SystemPopulation repeated;
    check(generate(single_input, single, first), "single-system-generated");
    check(generate(single_input, single, repeated),
          "single-system-repeat-generated");
    check(first.canonical_text == repeated.canonical_text &&
              first.canonical_hash == repeated.canonical_hash,
          "identical-inputs-produce-identical-canonical-output");
    check(first.config_identity == single.identity(physical),
          "canonical-config-identity-recorded");
    check(first.architecture == Architecture::SingleStar,
          "single-star-architecture-selected");
    check(find_role(first, BodyRole::PrimaryStar) != nullptr,
          "primary-star-retained");
    const Body* retained_primary = find_role(first, BodyRole::PrimaryStar);
    check(retained_primary &&
              retained_primary->mass_kg == v1_primary.star_mass_kg &&
              retained_primary->radius_m == v1_primary.star_radius_m &&
              retained_primary->temperature_k == v1_primary.star_temperature_k,
          "v1-primary-physical-properties-unchanged");
    check(first.canonical_hash.size() == 64,
          "aggregate-canonical-sha256-present");
    Config next_policy = single;
    next_policy.policy_version += "-next";
    SystemPopulation next_policy_result;
    check(generate(single_input, next_policy, next_policy_result),
          "next-policy-system-generated");
    check(next_policy_result.canonical_hash != first.canonical_hash &&
              next_policy_result.system_seed != first.system_seed,
          "policy-version-domain-separates-system-output");

    std::vector<std::pair<std::string, std::string>> forward_hashes;
    std::vector<std::pair<std::string, std::string>> reverse_hashes;
    for (std::uint64_t ordinal = 102; ordinal < 134; ++ordinal) {
        SystemPopulation sample;
        check(generate(input_for(ordinal), single, sample),
              "forward-order-system-generated");
        forward_hashes.emplace_back(sample.stable_key, sample.canonical_hash);
    }
    for (std::uint64_t ordinal = 134; ordinal-- > 102;) {
        SystemPopulation sample;
        check(generate(input_for(ordinal), single, sample),
              "reverse-order-system-generated");
        reverse_hashes.emplace_back(sample.stable_key, sample.canonical_hash);
    }
    std::sort(forward_hashes.begin(), forward_hashes.end());
    std::sort(reverse_hashes.begin(), reverse_hashes.end());
    check(forward_hashes == reverse_hashes,
          "shuffled-system-order-does-not-change-content");
    std::vector<std::future<std::vector<std::pair<std::string, std::string>>>>
        scheduled_runs;
    for (std::uint64_t worker = 0; worker < 8; ++worker) {
        scheduled_runs.push_back(std::async(
            std::launch::async, [worker, &single, &physical]() {
                std::vector<std::pair<std::string, std::string>> output;
                for (std::uint64_t ordinal = 102 + worker; ordinal < 134;
                     ordinal += 8) {
                    SystemPopulation sample;
                    std::string local_error;
                    if (!kepler::universe_generation::population::
                            generate_system_population(
                                input_for(ordinal), single, physical, sample,
                                local_error)) {
                        return std::vector<
                            std::pair<std::string, std::string>>{};
                    }
                    output.emplace_back(sample.stable_key,
                                        sample.canonical_hash);
                }
                return output;
            }));
    }
    std::vector<std::pair<std::string, std::string>> scheduled_hashes;
    bool scheduled_generation_ok = true;
    for (auto& run : scheduled_runs) {
        auto output = run.get();
        scheduled_generation_ok =
            scheduled_generation_ok && !output.empty();
        scheduled_hashes.insert(scheduled_hashes.end(), output.begin(),
                                output.end());
    }
    std::sort(scheduled_hashes.begin(), scheduled_hashes.end());
    check(scheduled_generation_ok && scheduled_hashes == forward_hashes,
          "concurrent-scheduling-does-not-change-content");

    Config zero_population = single;
    zero_population.single_count_intercept = 0.01;
    zero_population.count_real_estate_coefficient = 0.0;
    zero_population.count_host_mass_coefficient = 0.0;
    zero_population.poisson_mean_min = 0.01;
    zero_population.poisson_mean_max = 0.01;
    bool found_zero = false;
    bool found_positive = false;
    for (std::uint64_t ordinal = 102; ordinal < 512; ++ordinal) {
        SystemPopulation sample;
        check(generate(input_for(ordinal), zero_population, sample),
              "single-series-system-generated");
        const auto ps = planets(sample);
        check(ps.size() <= kMaximumPlanetsPerSystem,
              "planet-population-under-hard-cap");
        if (sample.requested_planet_count == 0) {
            found_zero = sample.outcome_code == "planet_population_zero" &&
                         sample.reason_codes.size() == 1;
        }
        SystemPopulation typical;
        check(generate(input_for(ordinal), single, typical),
              "default-population-system-generated");
        std::unordered_set<std::string> stable_keys;
        bool stable_keys_unique = true;
        for (const Body& body : typical.bodies) {
            stable_keys_unique =
                stable_keys.insert(body.stable_key).second && stable_keys_unique;
        }
        check(stable_keys_unique,
              "generated-system-has-no-duplicate-stable-body-keys");
        const auto typical_planets = planets(typical);
        if (!typical_planets.empty()) found_positive = true;
        for (const Body* planet : typical_planets) check_finite_body(*planet);
        for (const Body* planet : typical_planets) {
            const auto parent = std::find_if(
                typical.bodies.begin(), typical.bodies.end(),
                [&](const Body& body) {
                    return body.stable_key == planet->orbit->parent_key;
                });
            check(parent != typical.bodies.end(), "planet-parent-exists");
            if (parent == typical.bodies.end()) continue;
            const double expected_mu =
                physical.gravitational_constant_m3_kg1_s2 *
                (parent->mass_kg + planet->mass_kg);
            check(std::abs(planet->orbit->mu_m3_s2 - expected_mu) <
                      expected_mu * 1.0e-12,
                  "planet-orbit-mu-matches-host-mass");
            const double expected_period =
                2.0 * std::numbers::pi_v<double> *
                std::sqrt(std::pow(planet->orbit->semi_major_axis_m, 3) /
                          expected_mu);
            check(std::abs(planet->orbit->period_seconds - expected_period) <
                      expected_period * 1.0e-12,
                  "planet-period-matches-orbit-mu");
        }
        const auto ordered_planets = planets(typical);
        for (std::size_t i = 1; i < ordered_planets.size(); ++i) {
            const Body& inner = *ordered_planets[i - 1];
            const Body& outer = *ordered_planets[i];
            const auto parent = std::find_if(
                typical.bodies.begin(), typical.bodies.end(),
                [&](const Body& body) {
                    return body.stable_key == inner.orbit->parent_key;
                });
            check(parent != typical.bodies.end(),
                  "mutual-hill-host-exists");
            if (parent == typical.bodies.end()) continue;
            const double mutual_hill =
                0.5 * (inner.orbit->semi_major_axis_m +
                       outer.orbit->semi_major_axis_m) *
                std::cbrt((inner.mass_kg + outer.mass_kg) /
                          (3.0 * parent->mass_kg));
            const double delta = outer.orbit->semi_major_axis_m -
                                 inner.orbit->semi_major_axis_m;
            const double radial_clearance =
                outer.orbit->semi_major_axis_m *
                    (1.0 - outer.orbit->eccentricity) -
                inner.orbit->semi_major_axis_m *
                    (1.0 + inner.orbit->eccentricity);
            check(delta >= 10.0 * mutual_hill,
                  "adjacent-planets-mutual-hill-clearance");
            check(radial_clearance >= 10.0 * mutual_hill,
                  "adjacent-planets-non-crossing-clearance");
        }
    }
    check(found_zero, "zero-planet-population-is-evaluated");
    check(found_positive, "positive-planet-population-is-generated");

    Config maximum = single;
    maximum.single_outer_limit_au = 1000.0;
    maximum.single_count_intercept = 15.0;
    maximum.count_real_estate_coefficient = 0.0;
    maximum.count_host_mass_coefficient = 0.0;
    maximum.poisson_mean_min = 15.0;
    maximum.poisson_mean_max = 15.0;
    maximum.minimum_mutual_hill_clearance = 2.0;
    bool found_fifteen = false;
    for (std::uint64_t ordinal = 102; ordinal < 512 && !found_fifteen;
         ++ordinal) {
        SystemPopulation sample;
        if (!generate(input_for(ordinal), maximum, sample)) continue;
        const auto ps = planets(sample);
        found_fifteen = ps.size() == 15 &&
                        sample.requested_planet_count == 15;
        if (found_fifteen) {
            check(std::is_sorted(
                      ps.begin(), ps.end(),
                      [](const Body* lhs, const Body* rhs) {
                          return lhs->orbit->semi_major_axis_m <
                                 rhs->orbit->semi_major_axis_m;
                      }),
                  "maximum-planets-ordered");
            for (const Body* planet : ps) check_finite_body(*planet);
        }
    }
    check(found_fifteen, "fifteen-planet-capacity-fixture");

    Config crowded = single;
    crowded.binary_fraction = 0.0;
    crowded.single_inner_floor_au = 0.03;
    crowded.single_outer_limit_au = 0.031;
    crowded.single_count_intercept = 15.0;
    crowded.count_real_estate_coefficient = 0.0;
    crowded.count_host_mass_coefficient = 0.0;
    crowded.poisson_mean_min = 15.0;
    crowded.poisson_mean_max = 15.0;
    crowded.maximum_planets = 15;
    crowded.minimum_mutual_hill_clearance = 100.0;
    crowded.candidate_attempts = 1;
    SystemPopulation crowded_result;
    check(generate(input_for(108), crowded, crowded_result),
          "crowded-orbit-space-evaluated");
    check(crowded_result.requested_planet_count > 0 &&
              planets(crowded_result).size() <
                  crowded_result.requested_planet_count &&
              std::find(crowded_result.reason_codes.begin(),
                        crowded_result.reason_codes.end(),
                        "planet_population_trimmed") !=
                  crowded_result.reason_codes.end() &&
              crowded_result.outcome_code ==
                  "planet_candidate_budget_exhausted",
          "near-collision-population-rejected-with-reason");

    Config s_type_config = defaults;
    s_type_config.binary_fraction = 1.0;
    s_type_config.minimum_binary_separation_au = 20.0;
    s_type_config.maximum_binary_separation_au = 20.0;
    s_type_config.maximum_binary_eccentricity = 0.0;
    SystemPopulation s_type;
    check(generate(input_for(105), s_type_config, s_type),
          "s-type-binary-generated");
    check(s_type.architecture == Architecture::BinarySType,
          "wide-binary-selects-s-type-stable-zone");
    check(find_role(s_type, BodyRole::Barycenter) != nullptr,
          "s-type-binary-has-barycenter");
    check_barycentric_pair(s_type);

    const auto s_planets = planets(s_type);
    const Body* s_primary = find_role(s_type, BodyRole::PrimaryStar);
    const Body* s_secondary = find_role(s_type, BodyRole::SecondaryStar);
    if (s_primary && s_secondary) {
        const double separation = s_primary->orbit->semi_major_axis_m +
                                  s_secondary->orbit->semi_major_axis_m;
        const double fraction = s_secondary->mass_kg /
                                (s_primary->mass_kg + s_secondary->mass_kg);
        const double stable_edge =
            s_type_config.s_type_stability_margin *
            s_type_critical_radius_ratio(fraction, 0.0) * separation;
        for (const Body* planet : s_planets) {
            check(planet->orbit->parent_key == s_primary->stable_key,
                  "s-type-planet-orbits-primary-component");
            check(planet->orbit->semi_major_axis_m *
                          (1.0 + planet->orbit->eccentricity) <=
                      stable_edge,
                  "s-type-planet-inside-conservative-boundary");
        }
    }

    Config p_type_config = defaults;
    p_type_config.binary_fraction = 1.0;
    p_type_config.minimum_binary_separation_au = 0.05;
    p_type_config.maximum_binary_separation_au = 0.05;
    p_type_config.maximum_binary_eccentricity = 0.0;
    SystemPopulation p_type;
    check(generate(input_for(106), p_type_config, p_type),
          "close-binary-p-type-generated");
    check(p_type.architecture == Architecture::BinaryPType,
          "close-binary-selects-p-type-stable-zone");
    check_barycentric_pair(p_type);
    const Body* p_primary = find_role(p_type, BodyRole::PrimaryStar);
    const Body* p_secondary = find_role(p_type, BodyRole::SecondaryStar);
    if (p_primary && p_secondary) {
        const double separation = p_primary->orbit->semi_major_axis_m +
                                  p_secondary->orbit->semi_major_axis_m;
        const double fraction = p_secondary->mass_kg /
                                (p_primary->mass_kg + p_secondary->mass_kg);
        const double stable_edge =
            p_type_config.p_type_stability_margin *
            p_type_critical_radius_ratio(fraction, 0.0) * separation;
        for (const Body* planet : planets(p_type)) {
            check(planet->orbit->parent_key == p_type.stable_key + "-AB",
                  "p-type-planet-orbits-barycenter");
            check(planet->orbit->semi_major_axis_m *
                          (1.0 - planet->orbit->eccentricity) >=
                      stable_edge,
                  "p-type-planet-outside-conservative-boundary");
        }
    }

    Config no_zone_config = p_type_config;
    no_zone_config.binary_outer_limit_au = 0.1;
    SystemPopulation no_zone;
    check(generate(input_for(107), no_zone_config, no_zone),
          "binary-without-planet-zone-evaluated");
    check(no_zone.architecture == Architecture::BinaryNoStableZone &&
              no_zone.outcome_code == "binary_no_stable_zone" &&
              planets(no_zone).empty(),
          "binary-without-zone-records-zero-planets");
    check_barycentric_pair(no_zone);

    const auto invalid_s = s_type_critical_radius_ratio(
        std::numeric_limits<double>::quiet_NaN(), 0.0);
    const auto invalid_p = p_type_critical_radius_ratio(0.2, 1.0);
    check(std::isnan(invalid_s) && std::isnan(invalid_p),
          "invalid-binary-stability-inputs-return-nan");

    SystemInput bad_input = single_input;
    bad_input.stable_key = "SYN-0000103";
    SystemPopulation unchanged;
    check(!generate_system_population(bad_input, single, physical, unchanged,
                                      error),
          "stable-key-ordinal-mismatch-rejected");
    bad_input = single_input;
    bad_input.v1_canonical_hash = "not-a-hash";
    check(!generate_system_population(bad_input, single, physical, unchanged,
                                      error),
          "invalid-v1-hash-rejected");
    bad_input = single_input;
    bad_input.primary_mass_kg =
        std::numeric_limits<double>::infinity();
    check(!generate_system_population(bad_input, single, physical, unchanged,
                                      error),
          "infinite-primary-mass-rejected");
    bad_input = single_input;
    bad_input.primary_temperature_k = 7200.0;
    check(!generate_system_population(bad_input, single, physical, unchanged,
                                      error),
          "primary-temperature-upper-bound-rejected");
    bad_input = single_input;
    bad_input.primary_radius_m *= 1.01;
    check(!generate_system_population(bad_input, single, physical, unchanged,
                                      error),
          "inconsistent-primary-radius-rejected");
    unchanged.canonical_hash = "preserve-on-failure";
    bad_input = single_input;
    bad_input.stable_key = "wrong-key";
    check(!generate_system_population(bad_input, single, physical, unchanged,
                                      error) &&
              unchanged.canonical_hash == "preserve-on-failure",
          "failed-generation-does-not-mutate-output");
    GenerationConstants bad_constants = physical;
    bad_constants.gravitational_constant_m3_kg1_s2 = -1.0;
    check(!generate_system_population(single_input, single, bad_constants,
                                      unchanged, error),
          "negative-physical-constant-rejected");

    GenerationConstants overflowing_constants = physical;
    overflowing_constants.gravitational_constant_m3_kg1_s2 = 1.0e308;
    SystemPopulation nonfinite_candidate;
    bool found_nonfinite_candidate = false;
    for (std::uint64_t ordinal = 102; ordinal < 120 &&
                                      !found_nonfinite_candidate;
         ++ordinal) {
        const auto candidate_input = input_for(ordinal);
        check(generate_system_population(candidate_input, maximum,
                                         overflowing_constants,
                                         nonfinite_candidate, error),
              "nonfinite-candidate-rejected-with-system-outcome");
        found_nonfinite_candidate =
            nonfinite_candidate.requested_planet_count > 0;
    }
    check(found_nonfinite_candidate &&
              planets(nonfinite_candidate).empty() &&
              std::find(nonfinite_candidate.reason_codes.begin(),
                        nonfinite_candidate.reason_codes.end(),
                        "planet_candidate_nonfinite") !=
                  nonfinite_candidate.reason_codes.end(),
          "invalid-orbit-mu-recorded-as-nonfinite-candidate");

    const auto s_formula = s_type_critical_radius_ratio(0.25, 0.0);
    const auto p_formula = p_type_critical_radius_ratio(0.25, 0.0);
    check(std::isfinite(s_formula) && s_formula > 0.0 && s_formula < 1.0,
          "s-type-critical-formula-in-domain");
    check(std::isfinite(p_formula) && p_formula > 1.0,
          "p-type-critical-formula-in-domain");

    std::cout << "synthetic population: checks=" << checks
              << " failures=" << failures
              << " sample_hash=" << first.canonical_hash
              << " s_type_planets=" << s_planets.size()
              << " p_type_planets=" << planets(p_type).size()
              << " max_planets_found=" << (found_fifteen ? "yes" : "no")
              << '\n';
    return failures == 0 ? 0 : 1;
}
