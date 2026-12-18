#include "asteroids/asteroid_generation.hpp"

#include "catalog/sha256.hpp"
#include "asteroids/position_projection.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <set>
#include <string>
#include <string_view>

namespace {

int failures = 0;
int checks = 0;

void check(bool condition, const char* message) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

kepler::asteroids::Constants constants() {
    return {6.67430e-11, 1.495978707e11, 1.98847e30};
}

kepler::asteroids::SystemInput single_system() {
    using namespace kepler::asteroids;
    SystemInput input;
    input.stable_key = "SYS-TEST-1";
    input.host_mode = HostMode::SingleStar;
    input.hosts.push_back(
        {"SYS-TEST-1/STAR-A", 1.98847e30, 6.957e8, 0.0, 1000.0 * 1.495978707e11});
    return input;
}

kepler::asteroids::Config fixed_field_count(std::size_t count) {
    kepler::asteroids::Config config;
    config.maximum_fields = count;
    config.field_count_probabilities.fill(0.0);
    config.field_count_probabilities[count] = 1.0;
    config.maximum_width_fraction = 0.02;
    config.minimum_width_fraction = 0.02;
    config.field_clearance_fraction = 0.0;
    config.candidate_attempts = 128;
    return config;
}

bool valid_hash(std::string_view hash) {
    return hash.size() == 64 &&
           std::all_of(hash.begin(), hash.end(), [](unsigned char ch) {
               return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
           });
}

void test_config_and_zero_outcome() {
    using namespace kepler::asteroids;
    Config config = fixed_field_count(0);
    SystemResult first;
    SystemResult second;
    std::string error;
    const auto input = single_system();
    check(generate_system(input, config, constants(), first, error),
          "zero-field generation succeeds");
    check(error.empty(), "zero-field generation has no infrastructure error");
    check(first.outcome_code == "zero_fields" &&
              first.reason_code == "zero_fields" && first.fields.empty(),
          "zero fields have explicit terminal outcome");
    check(generate_system(input, config, constants(), second, error),
          "identical zero-field rerun succeeds");
    check(first.canonical_text == second.canonical_text &&
              first.canonical_hash == second.canonical_hash,
          "zero outcome canonical identity is stable");
    check(valid_hash(first.canonical_hash), "system hash is sha256 hex");

    SystemInput missing;
    missing.stable_key = "SYS-MISSING";
    check(generate_system(missing, Config{}, constants(), first, error),
          "missing-host system produces a terminal result");
    check(first.outcome_code == "deferred" &&
              first.reason_code == "host_missing",
          "missing host is reason-coded, not omitted");
}

void test_field_and_node_boundaries() {
    using namespace kepler::asteroids;
    for (const std::size_t count : {10U, 15U}) {
        Config config = fixed_field_count(count);
        config.minimum_nodes = 10;
        config.maximum_nodes = 10;
        if (count == 15) {
            config.single_outer_limit_au = 1000.0;
            config.maximum_width_fraction = 0.02;
            config.minimum_width_fraction = 0.02;
        }
        SystemResult result;
        std::string error;
        check(generate_system(single_system(), config, constants(), result, error),
              "field boundary fixture generates");
        check(result.fields.size() <= count,
              "generated field count never exceeds configured count");
        check(result.fields.size() == count,
              "field-count boundary fixture reaches the requested count");
        if (count == 15)
            check(result.fields.size() == 15, "15-field upper boundary is reachable");
        std::set<std::string> definition_keys;
        for (const auto& field : result.fields) {
            check(definition_keys.insert(field.stable_key).second,
                  "field stable keys are unique within the system");
            check(field.orbit.semi_major_axis_m > 0.0 &&
                      field.orbit.eccentricity > 0.0 &&
                      field.orbit.eccentricity < config.maximum_eccentricity &&
                      field.orbit.inclination_deg > 0.0 &&
                      field.width_fraction > 0.0 &&
                      field.angular_extent_deg > 0.0,
                  "field has non-circular orbit and finite zone geometry");
            const double zone_inner =
                field.orbit.semi_major_axis_m *
                (1.0 - field.width_fraction * 0.5) *
                (1.0 - field.orbit.eccentricity);
            const double zone_outer =
                field.orbit.semi_major_axis_m *
                (1.0 + field.width_fraction * 0.5) *
                (1.0 + field.orbit.eccentricity);
            check(zone_inner >= single_system().hosts[0].radius_m * 5.0 &&
                      zone_outer <= 1000.0 * constants().astronomical_unit_m,
                  "field envelope avoids star and remains within host limit");
            check(!field.pockets.empty() && field.pockets.size() <= 8,
                  "field has a bounded positive pocket count");
            std::size_t total_nodes = 0;
            for (const auto& pocket : field.pockets) {
                check(pocket.inner_axis_m < pocket.outer_axis_m,
                      "pocket radial interval is positive");
                check(pocket.angular_extent_deg > 0.0 &&
                          pocket.angular_extent_deg <= field.angular_extent_deg,
                      "pocket angular arc is contained by field arc");
                total_nodes += pocket.nodes.size();
                for (const auto& node : pocket.nodes) {
                    check(definition_keys.insert(node.stable_key).second,
                          "node stable keys are unique in their system");
                    check(node.pocket_key == pocket.stable_key &&
                              node.resource == pocket.resource,
                          "node belongs to exactly one resource pocket");
                    check(node.orbit.semi_major_axis_m >= pocket.inner_axis_m &&
                              node.orbit.semi_major_axis_m <= pocket.outer_axis_m,
                          "node semimajor axis is pocket-contained");
                    check(node.orbit.semi_major_axis_m *
                                  (1.0 - node.orbit.eccentricity) >=
                              pocket.inner_axis_m &&
                              node.orbit.semi_major_axis_m *
                                      (1.0 + node.orbit.eccentricity) <=
                                  pocket.outer_axis_m,
                          "node's complete radial orbit remains pocket-contained");
                    check(std::abs(node.angular_offset_deg) <=
                              pocket.angular_extent_deg * 0.5,
                          "node phase is pocket-contained");
                    check(node.initial_quantity_kg > 0.0 &&
                              node.initial_quantity_kg <=
                                  config.maximum_node_quantity_kg,
                          "node quantity is positive and bounded");
                    check(valid_hash(node.canonical_hash),
                          "node has a canonical hash");
                }
            }
            check(total_nodes >= config.minimum_nodes &&
                      total_nodes <= config.maximum_nodes,
                  "each field has 10-50 total mineable nodes");
            check(valid_hash(field.canonical_hash),
                  "field has a canonical hash");
        }
        if (count == 15 && !result.fields.empty()) {
            check(result.outcome_code == "fields_generated",
                  "populated system has generated outcome");
        }
    }

    Config fifty = fixed_field_count(1);
    fifty.minimum_nodes = 50;
    fifty.maximum_nodes = 50;
    SystemResult result;
    std::string error;
    check(generate_system(single_system(), fifty, constants(), result, error),
          "50-node boundary fixture generates");
    if (!result.fields.empty()) {
        std::size_t total = 0;
        for (const auto& field : result.fields)
            for (const auto& pocket : field.pockets)
                total += pocket.nodes.size();
        check(total == 50, "50-node upper boundary is reached exactly");
    }
}

void test_host_frames_and_rejections() {
    using namespace kepler::asteroids;
    std::string error;
    SystemResult result;

    SystemInput s_type;
    s_type.stable_key = "SYS-BINARY-S";
    s_type.host_mode = HostMode::BinarySType;
    s_type.binary_separation_m = 2.0 * 1.495978707e11;
    s_type.binary_eccentricity = 0.1;
    s_type.binary_mass_fraction = 0.25;
    s_type.binary_primary_mass_kg = 1.5e30;
    s_type.binary_secondary_mass_kg = 0.5e30;
    s_type.hosts = {
        {"SYS-BINARY-S/STAR-A", 1.5e30, 6e8, 0.0, 1.0e12},
        {"SYS-BINARY-S/STAR-B", 0.5e30, 4e8, 0.0, 1.0e12}};
    Config config = fixed_field_count(1);
    check(generate_system(s_type, config, constants(), result, error),
          "S-type binary fixture is evaluated");
    check(result.outcome_code == "fields_generated" ||
              result.outcome_code == "fields_deferred" ||
              result.outcome_code == "zero_fields",
          "S-type binary has explicit stage outcome");
    for (const auto& field : result.fields)
        check(field.host_key == s_type.hosts[0].stable_key ||
                  field.host_key == s_type.hosts[1].stable_key,
              "S-type field uses a component-star host");

    SystemInput p_type;
    p_type.stable_key = "SYS-BINARY-P";
    p_type.host_mode = HostMode::BinaryPType;
    p_type.binary_separation_m = 1.0 * 1.495978707e11;
    p_type.binary_eccentricity = 0.05;
    p_type.binary_mass_fraction = 0.30;
    p_type.binary_primary_mass_kg = 1.4e30;
    p_type.binary_secondary_mass_kg = 0.6e30;
    p_type.hosts = {{"SYS-BINARY-P/BARYCENTER", 2.0e30, 1.0e9,
                     5.0 * 1.495978707e11, 100.0 * 1.495978707e11}};
    check(generate_system(p_type, config, constants(), result, error),
          "P-type binary fixture is evaluated");
    for (const auto& field : result.fields)
        check(field.host_key == p_type.hosts[0].stable_key &&
                  field.host_mode == HostMode::BinaryPType,
              "P-type field uses barycenter frame");

    SystemInput no_zone = single_system();
    no_zone.stable_key = "SYS-NARROW";
    no_zone.hosts[0].outer_zone_m = 0.01 * constants().astronomical_unit_m;
    check(generate_system(no_zone, config, constants(), result, error),
          "narrow-zone input is recorded");
    check(result.outcome_code == "deferred" &&
              result.reason_code == "unstable_zone_empty",
          "narrow/unstable zone is explicitly deferred");

    SystemInput missing_binary = s_type;
    missing_binary.stable_key = "SYS-BINARY-MISSING";
    missing_binary.binary_separation_m = 0.0;
    check(generate_system(missing_binary, config, constants(), result, error),
          "invalid binary data is recorded");
    check(result.reason_code == "binary_orbit_inconsistent",
          "invalid binary is never treated as single star");

    SystemInput close_binary = s_type;
    close_binary.stable_key = "SYS-CLOSE-BINARY";
    close_binary.binary_separation_m =
        0.01 * constants().astronomical_unit_m;
    check(generate_system(close_binary, config, constants(), result, error),
          "close-binary input is explicitly evaluated");
    check(result.outcome_code == "deferred" &&
              result.reason_code == "unstable_zone_empty",
          "close binary with no stable circumstellar zone is deferred");

    SystemInput planet_blocked = single_system();
    planet_blocked.stable_key = "SYS-PLANET-BLOCKED";
    planet_blocked.hosts[0].inner_zone_m =
        1.7 * constants().astronomical_unit_m;
    planet_blocked.hosts[0].outer_zone_m =
        2.4 * constants().astronomical_unit_m;
    planet_blocked.planet_orbits.push_back(
        {"PLANET-BLOCK", planet_blocked.hosts[0].stable_key,
         2.05 * constants().astronomical_unit_m, 0.2});
    Config blocked_config = fixed_field_count(1);
    blocked_config.candidate_attempts = 8;
    blocked_config.maximum_eccentricity = 0.001;
    check(generate_system(planet_blocked, blocked_config, constants(), result,
                          error),
          "planet-clearance rejection is a terminal result");
    check(result.outcome_code == "fields_deferred" &&
              result.reason_code == "candidate_budget_exhausted",
          "all candidates in a planet-blocked zone are deferred");
    check(std::any_of(result.decision_records.begin(),
                      result.decision_records.end(),
                      [](const std::string& decision) {
                          return decision.find("planet_or_stellar_clearance") !=
                                 std::string::npos;
                      }),
          "canonical decision identifies planet-envelope rejection");
}

void test_invalid_values_and_determinism() {
    using namespace kepler::asteroids;
    std::string error;
    SystemResult result;
    Config bad_config;
    bad_config.field_count_probabilities[0] =
        std::numeric_limits<double>::quiet_NaN();
    check(!generate_system(single_system(), bad_config, constants(), result,
                           error),
          "NaN policy input fails closed");
    Constants bad_constants{std::numeric_limits<double>::infinity(),
                            constants().astronomical_unit_m};
    check(!generate_system(single_system(), Config{}, bad_constants, result,
                           error),
          "infinite physical constant fails closed");

    SystemInput duplicate = single_system();
    duplicate.host_mode = HostMode::BinarySType;
    duplicate.binary_separation_m = constants().astronomical_unit_m;
    duplicate.binary_eccentricity = 0.1;
    duplicate.binary_mass_fraction = 0.25;
    duplicate.binary_primary_mass_kg = 1.5e30;
    duplicate.binary_secondary_mass_kg = 0.5e30;
    duplicate.hosts.push_back(duplicate.hosts.front());
    check(!generate_system(duplicate, Config{}, constants(), result, error),
          "duplicate stable host keys fail closed");

    Config config = fixed_field_count(2);
    SystemInput input = single_system();
    SystemResult first;
    SystemResult second;
    check(generate_system(input, config, constants(), first, error),
          "canonical fixture first run succeeds");
    check(generate_system(input, config, constants(), second, error),
          "canonical fixture second run succeeds");
    check(first.canonical_text == second.canonical_text &&
              first.canonical_hash == second.canonical_hash,
          "full field/pocket/node definitions are byte deterministic");
    if (first.fields.size() == second.fields.size()) {
        for (std::size_t i = 0; i < first.fields.size(); ++i) {
            check(first.fields[i].canonical_hash ==
                      second.fields[i].canonical_hash,
                  "field definitions are deterministic");
        }
    }

    SystemInput shuffled;
    shuffled.stable_key = "SYS-BINARY-ORDER";
    shuffled.host_mode = HostMode::BinarySType;
    shuffled.binary_separation_m = 2.0 * constants().astronomical_unit_m;
    shuffled.binary_eccentricity = 0.1;
    shuffled.binary_mass_fraction = 0.25;
    shuffled.binary_primary_mass_kg = 1.5e30;
    shuffled.binary_secondary_mass_kg = 0.5e30;
    shuffled.hosts = {
        {"SYS-BINARY-ORDER/STAR-B", 0.5e30, 4e8, 0.0, 1.0e12},
        {"SYS-BINARY-ORDER/STAR-A", 1.5e30, 6e8, 0.0, 1.0e12}};
    shuffled.planet_orbits = {
        {"PLANET-B", shuffled.hosts[0].stable_key, 0.1e11, 0.01},
        {"PLANET-A", shuffled.hosts[1].stable_key, 0.2e11, 0.02}};
    SystemInput ordered = shuffled;
    std::reverse(ordered.hosts.begin(), ordered.hosts.end());
    std::reverse(ordered.planet_orbits.begin(), ordered.planet_orbits.end());
    SystemResult shuffled_result;
    SystemResult ordered_result;
    check(generate_system(shuffled, config, constants(), shuffled_result, error) &&
              generate_system(ordered, config, constants(), ordered_result,
                              error),
          "shuffled binary input fixtures evaluate");
    check(shuffled_result.canonical_hash == ordered_result.canonical_hash,
          "input order does not change canonical outputs");
    check(shuffled_result.decision_records == ordered_result.decision_records,
          "candidate acceptance/rejection decisions are input-order invariant");

    SystemInput duplicate_planet = single_system();
    duplicate_planet.planet_orbits = {
        {"PLANET-X", duplicate_planet.hosts[0].stable_key, 1.0e11, 0.0},
        {"PLANET-X", duplicate_planet.hosts[0].stable_key, 2.0e11, 0.0}};
    check(generate_system(duplicate_planet, config, constants(), result, error),
          "duplicate planet inputs receive explicit evaluation");
    check(result.reason_code == "invalid_orbit_input",
          "duplicate stable planet key fails closed as reason-coded input error");
}

void test_position_projection() {
    using namespace kepler::asteroids;
    Orbit node;
    node.semi_major_axis_m = 1.0 * 1.495978707e11;
    node.eccentricity = 0.1;
    node.inclination_deg = 2.0;
    node.longitude_ascending_node_deg = 31.0;
    node.argument_periapsis_deg = 17.0;
    node.mean_anomaly_at_epoch_deg = 45.0;
    node.epoch_game_us = 0;
    node.mu_m3_s2 = 1.32712440018e20;

    kepler::sim::KeplerElements binary_star{
        0.1 * 1.495978707e11, 0.05, 0.0, 0.0, 0.0, 180.0, 0,
        1.32712440018e20};
    const std::array<kepler::sim::KeplerElements, 1> host_chain{binary_star};
    for (const std::int64_t time_us :
         {std::int64_t{0},
          static_cast<std::int64_t>((2.0 * 365.25 * 86400.0 + 14.0 * 86400.0 +
                                     23.0 * 60.0) *
                                    1.0e6),
          std::numeric_limits<std::int64_t>::max()}) {
        kepler::sim::Vec3d projected;
        std::string error;
        check(evaluate_node_position(node, host_chain, time_us, projected,
                                     error),
              "binary-host node position evaluates at representative game time");
        check(std::isfinite(projected.x) && std::isfinite(projected.y) &&
                  std::isfinite(projected.z),
              "projected asteroid node position remains finite");
    }

    Orbit invalid = node;
    invalid.mu_m3_s2 = 0.0;
    kepler::sim::Vec3d untouched{1.0, 2.0, 3.0};
    std::string error;
    check(!evaluate_node_position(invalid, host_chain, 0, untouched, error),
          "invalid node orbit fails closed");
    check(untouched.x == 1.0 && untouched.y == 2.0 && untouched.z == 3.0,
          "failed position projection leaves output untouched");
}

} // namespace

int main() {
    test_config_and_zero_outcome();
    test_field_and_node_boundaries();
    test_host_frames_and_rejections();
    test_position_projection();
    test_invalid_values_and_determinism();
    std::cout << "checks=" << checks << " failures=" << failures << '\n';
    return failures == 0 ? 0 : 1;
}
