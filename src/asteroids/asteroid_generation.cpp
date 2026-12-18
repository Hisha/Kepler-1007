#include "asteroids/asteroid_generation.hpp"

#include "catalog/sha256.hpp"
#include "generation/canonical.hpp"
#include "generation/rng.hpp"
#include "universe_generation/population.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <set>
#include <string_view>
#include <tuple>

namespace kepler::asteroids {
namespace {

constexpr double kPi = 3.141592653589793238462643383279502884;

bool finite_positive(double value) {
    return std::isfinite(value) && value > 0.0;
}

bool finite_nonnegative(double value) {
    return std::isfinite(value) && value >= 0.0;
}

std::uint64_t stream_seed(std::uint64_t seed, std::string_view system,
                          std::string_view domain, std::string_view identity,
                          std::string_view config_identity,
                          std::string_view policy_version) {
    std::string stream_id;
    stream_id.reserve(system.size() + identity.size() +
                      config_identity.size() + domain.size() + 3);
    stream_id.append(system);
    stream_id.push_back('|');
    stream_id.append(config_identity);
    stream_id.push_back('|');
    stream_id.append(domain);
    stream_id.push_back('|');
    stream_id.append(identity);
    return generation::derive_system_subseed(
        seed, "k1007-asteroid-v1", kGeneratorKey,
        std::string(policy_version) + "/" + kAlgorithmVersion,
        stream_id);
}

double clamp_angle(double angle) {
    angle = std::fmod(angle, 360.0);
    if (angle < 0.0) angle += 360.0;
    if (angle >= 360.0) angle = 0.0;
    return angle;
}

double period_seconds(double a, double mu) {
    const double exponent = 1.5 * std::log(a) - 0.5 * std::log(mu);
    return 2.0 * kPi * std::exp(exponent);
}

bool validate_orbit(const Orbit& orbit) {
    return finite_positive(orbit.semi_major_axis_m) &&
           std::isfinite(orbit.eccentricity) && orbit.eccentricity >= 0.0 &&
           orbit.eccentricity < 1.0 &&
           std::isfinite(orbit.inclination_deg) &&
           orbit.inclination_deg >= 0.0 && orbit.inclination_deg <= 180.0 &&
           std::isfinite(orbit.longitude_ascending_node_deg) &&
           orbit.longitude_ascending_node_deg >= 0.0 &&
           orbit.longitude_ascending_node_deg < 360.0 &&
           std::isfinite(orbit.argument_periapsis_deg) &&
           orbit.argument_periapsis_deg >= 0.0 &&
           orbit.argument_periapsis_deg < 360.0 &&
           std::isfinite(orbit.mean_anomaly_at_epoch_deg) &&
           orbit.mean_anomaly_at_epoch_deg >= 0.0 &&
           orbit.mean_anomaly_at_epoch_deg < 360.0 &&
           orbit.epoch_game_us >= 0 && finite_positive(orbit.mu_m3_s2) &&
           finite_positive(orbit.period_seconds);
}

std::string hash_text(std::string_view text) {
    return catalog::Sha256::hex_of(std::string(text));
}

std::string canonical_orbit(const Orbit& orbit) {
    return std::format(
        "a_m={}\ne={}\ni_deg={}\nnode_deg={}\nperiapsis_deg={}\n"
        "mean_anomaly_deg={}\nepoch_game_us={}\nmu_m3_s2={}\nperiod_s={}\n",
        orbit.semi_major_axis_m, orbit.eccentricity, orbit.inclination_deg,
        orbit.longitude_ascending_node_deg, orbit.argument_periapsis_deg,
        orbit.mean_anomaly_at_epoch_deg, orbit.epoch_game_us,
        orbit.mu_m3_s2, orbit.period_seconds);
}

bool field_clear_of_planets(const HostInput& host, const Orbit& candidate,
                            double width_fraction,
                            const std::vector<PlanetOrbitInput>& planets,
                            double clearance_fraction) {
    const double field_inner =
        candidate.semi_major_axis_m * (1.0 - width_fraction * 0.5) *
        (1.0 - candidate.eccentricity);
    const double field_outer =
        candidate.semi_major_axis_m * (1.0 + width_fraction * 0.5) *
        (1.0 + candidate.eccentricity);
    for (const auto& planet : planets) {
        if (planet.host_key != host.stable_key) continue;
        if (!finite_positive(planet.semi_major_axis_m) ||
            !std::isfinite(planet.eccentricity) ||
            planet.eccentricity < 0.0 || planet.eccentricity >= 1.0) {
            return false;
        }
        const double planet_inner =
            planet.semi_major_axis_m * (1.0 - planet.eccentricity) *
            (1.0 - clearance_fraction);
        const double planet_outer =
            planet.semi_major_axis_m * (1.0 + planet.eccentricity) *
            (1.0 + clearance_fraction);
        if (!(field_outer < planet_inner || field_inner > planet_outer))
            return false;
    }
    return true;
}

bool field_clear_of_fields(const Orbit& candidate, double candidate_width,
                           const std::vector<Field>& fields,
                           double clearance_fraction) {
    const double inner = candidate.semi_major_axis_m *
                        (1.0 - candidate_width * 0.5) *
                        (1.0 - candidate.eccentricity);
    const double outer = candidate.semi_major_axis_m *
                         (1.0 + candidate_width * 0.5) *
                         (1.0 + candidate.eccentricity);
    for (const auto& field : fields) {
        const double other_inner =
            field.orbit.semi_major_axis_m *
            (1.0 - field.width_fraction * 0.5) *
            (1.0 - field.orbit.eccentricity);
        const double other_outer =
            field.orbit.semi_major_axis_m *
            (1.0 + field.width_fraction * 0.5) *
            (1.0 + field.orbit.eccentricity);
        const double clearance = clearance_fraction *
                                 std::max(outer - inner,
                                          other_outer - other_inner);
        if (!(outer + clearance < other_inner ||
              inner > other_outer + clearance)) {
            return false;
        }
    }
    return true;
}

ResourceKind select_resource(generation::SeededStream& stream,
                             double host_mass_kg,
                             double astronomical_unit_m,
                             double solar_mass_kg,
                             double axis_m) {
    // Host mass and radial class bias game-design weights only; they are not
    // interpreted as measured mineral composition.
    const double radius_au = axis_m / astronomical_unit_m;
    std::array<double, 5> weights{0.36, 0.30, 0.18, 0.10, 0.06};
    if (radius_au > 5.0) {
        weights = {0.24, 0.22, 0.16, 0.30, 0.08};
    } else if (host_mass_kg > 1.5 * solar_mass_kg) {
        weights = {0.28, 0.34, 0.18, 0.10, 0.10};
    }
    const double draw = stream.uniform_unit();
    double cumulative = 0.0;
    for (std::size_t i = 0; i < weights.size(); ++i) {
        cumulative += weights[i];
        if (draw < cumulative) return static_cast<ResourceKind>(i);
    }
    return ResourceKind::RareMetalTrace;
}

std::string canonical_node(const Node& node) {
    return std::format(
        "asteroid-node-v1\nstable_key={}\npocket_key={}\nresource={}\n"
        "seed={}\nquantity_kg={}\nradial_fraction={}\nangular_offset_deg={}\n"
        "{}",
        generation::escape_identity(node.stable_key),
        generation::escape_identity(node.pocket_key), to_string(node.resource),
        node.seed,
        node.initial_quantity_kg, node.radial_fraction,
        node.angular_offset_deg, canonical_orbit(node.orbit));
}

std::string canonical_pocket(const Pocket& pocket) {
    std::string text = std::format(
        "asteroid-pocket-v1\nstable_key={}\nseed={}\nresource={}\ninner_axis_m={}\n"
        "outer_axis_m={}\ncenter_mean_anomaly_deg={}\nangular_extent_deg={}\n"
        "abundance_factor={}\n",
        generation::escape_identity(pocket.stable_key),
        pocket.seed, to_string(pocket.resource), pocket.inner_axis_m, pocket.outer_axis_m,
        pocket.center_mean_anomaly_deg, pocket.angular_extent_deg,
        pocket.abundance_factor);
    for (const auto& node : pocket.nodes) {
        text += std::format("node={}\n", node.canonical_hash);
    }
    return text;
}

std::string canonical_field(const Field& field) {
    std::string text = std::format(
        "asteroid-field-v1\nstable_key={}\nhost_key={}\nseed={}\nhost_mode={}\n"
        "width_fraction={}\nangular_extent_deg={}\n{}",
        generation::escape_identity(field.stable_key),
        generation::escape_identity(field.host_key),
        field.seed, to_string(field.host_mode), field.width_fraction,
        field.angular_extent_deg, canonical_orbit(field.orbit));
    for (const auto& pocket : field.pockets) {
        text += std::format("pocket={}\n", pocket.canonical_hash);
    }
    return text;
}

bool supported_mode(const SystemInput& input) {
    if (input.host_mode == HostMode::SingleStar) return input.hosts.size() == 1;
    if (input.host_mode == HostMode::BinarySType) return input.hosts.size() == 2;
    return input.host_mode == HostMode::BinaryPType && input.hosts.size() == 1;
}

std::string canonical_source_input(const SystemInput& input) {
    std::string text = std::format(
        "asteroid-source-input-v1\nsystem={}\nsource_identity={}\n"
        "forced_reason={}\nhost_mode={}\nbinary_separation_m={}\n"
        "binary_eccentricity={}\n"
        "binary_mass_fraction={}\nbinary_primary_mass_kg={}\n"
        "binary_secondary_mass_kg={}\n",
        generation::escape_identity(input.stable_key),
        generation::escape_identity(input.source_identity),
        generation::escape_identity(input.forced_reason_code),
        to_string(input.host_mode), input.binary_separation_m,
        input.binary_eccentricity, input.binary_mass_fraction,
        input.binary_primary_mass_kg, input.binary_secondary_mass_kg);
    for (const auto& host : input.hosts) {
        text += std::format("host={}|{}|{}|{}|{}\n",
                            generation::escape_identity(host.stable_key),
                            host.mass_kg, host.radius_m, host.inner_zone_m,
                            host.outer_zone_m);
    }
    for (const auto& planet : input.planet_orbits) {
        text += std::format("planet={}|{}|{}|{}\n",
                            generation::escape_identity(planet.stable_key),
                            generation::escape_identity(planet.host_key),
                            planet.semi_major_axis_m, planet.eccentricity);
    }
    return text;
}

void make_terminal(SystemResult& result, std::string outcome,
                   std::string reason) {
    result.outcome_code = std::move(outcome);
    result.reason_code = std::move(reason);
}

bool generate_pocket(Field& field, const HostInput& host,
                     std::size_t pocket_index, std::size_t pocket_count,
                     std::size_t node_count, const Config& config,
                     const Constants& constants, std::uint64_t seed,
                     std::string_view system_key,
                     std::string_view config_identity,
                     std::string_view policy_version,
                     std::string& error_out) {
    Pocket pocket;
    pocket.stable_key =
        field.stable_key + "|POCKET|" + std::format("{:02}", pocket_index + 1);
    const double field_inner =
        field.orbit.semi_major_axis_m * (1.0 - field.width_fraction * 0.5);
    const double field_outer =
        field.orbit.semi_major_axis_m * (1.0 + field.width_fraction * 0.5);
    const double span = (field_outer - field_inner) /
                        static_cast<double>(pocket_count);
    pocket.inner_axis_m =
        field_inner + span * static_cast<double>(pocket_index);
    pocket.outer_axis_m = field_inner + span *
                          static_cast<double>(pocket_index + 1);

    pocket.seed = stream_seed(seed, system_key, "resource-pocket",
                              pocket.stable_key, config_identity,
                              policy_version);
    generation::SeededStream stream(pocket.seed);
    pocket.resource = select_resource(stream, host.mass_kg,
                                      constants.astronomical_unit_m,
                                      constants.solar_mass_kg,
                                      (pocket.inner_axis_m + pocket.outer_axis_m) *
                                          0.5);
    pocket.angular_extent_deg =
        std::max(10.0, field.angular_extent_deg /
                           static_cast<double>(pocket_count));
    const double center_offset_limit =
        std::max(0.0, (field.angular_extent_deg -
                       pocket.angular_extent_deg) *
                          0.5);
    pocket.center_mean_anomaly_deg =
        clamp_angle(field.orbit.mean_anomaly_at_epoch_deg +
                    stream.uniform_range(-center_offset_limit,
                                         center_offset_limit));
    pocket.abundance_factor = stream.uniform_range(0.25, 1.0);
    pocket.nodes.reserve(node_count);

    for (std::size_t node_index = 0; node_index < node_count; ++node_index) {
        Node node;
        node.stable_key =
            field.stable_key + "|NODE|" +
            std::format("{:02}|{:02}", pocket_index + 1, node_index + 1);
        node.pocket_key = pocket.stable_key;
        node.resource = pocket.resource;
        node.seed = stream_seed(seed, system_key, "mineable-node",
                                node.stable_key, config_identity,
                                policy_version);
        generation::SeededStream node_stream(node.seed);
        node.radial_fraction = node_stream.uniform_range(0.0, 1.0);
        node.angular_offset_deg = node_stream.uniform_range(
            -pocket.angular_extent_deg * 0.5,
            pocket.angular_extent_deg * 0.5);
        const double raw_axis =
            pocket.inner_axis_m +
            (pocket.outer_axis_m - pocket.inner_axis_m) *
                node.radial_fraction;
        const double node_eccentricity =
            std::min(field.orbit.eccentricity * 0.01, 0.0005);
        const double safe_inner =
            pocket.inner_axis_m / (1.0 - node_eccentricity);
        const double safe_outer =
            pocket.outer_axis_m / (1.0 + node_eccentricity);
        if (safe_inner > safe_outer) {
            error_out = "resource pocket is too narrow for a stable node orbit";
            return false;
        }
        const double axis = std::clamp(raw_axis, safe_inner, safe_outer);
        node.radial_fraction =
            (axis - pocket.inner_axis_m) /
            (pocket.outer_axis_m - pocket.inner_axis_m);
        node.orbit.semi_major_axis_m = axis;
        node.orbit.eccentricity = node_eccentricity;
        node.orbit.inclination_deg = field.orbit.inclination_deg;
        node.orbit.longitude_ascending_node_deg =
            field.orbit.longitude_ascending_node_deg;
        node.orbit.argument_periapsis_deg =
            field.orbit.argument_periapsis_deg;
        node.orbit.mean_anomaly_at_epoch_deg = clamp_angle(
            pocket.center_mean_anomaly_deg + node.angular_offset_deg);
        node.orbit.epoch_game_us = field.orbit.epoch_game_us;
        node.orbit.mu_m3_s2 = field.orbit.mu_m3_s2;
        node.orbit.period_seconds =
            period_seconds(axis, node.orbit.mu_m3_s2);
        if (!validate_orbit(node.orbit) ||
            axis < pocket.inner_axis_m || axis > pocket.outer_axis_m ||
            std::abs(node.angular_offset_deg) >
                pocket.angular_extent_deg * 0.5) {
            error_out = "generated mineable node failed pocket containment";
            return false;
        }
        // The inverse-CDF-like deterministic range is finite and bounded.
        node.initial_quantity_kg =
            config.maximum_node_quantity_kg *
            (0.001 + 0.099 * node_stream.uniform_unit()) *
            pocket.abundance_factor;
        if (!finite_positive(node.initial_quantity_kg) ||
            node.initial_quantity_kg > config.maximum_node_quantity_kg) {
            error_out = "generated node quantity is outside policy bounds";
            return false;
        }
        node.canonical_text = canonical_node(node);
        node.canonical_hash = hash_text(node.canonical_text);
        pocket.nodes.push_back(std::move(node));
    }
    pocket.canonical_text = canonical_pocket(pocket);
    pocket.canonical_hash = hash_text(pocket.canonical_text);
    field.pockets.push_back(std::move(pocket));
    return true;
}

} // namespace

bool Config::validate(std::string& error_out) const {
    const bool valid_policy = !policy_version.empty() &&
        policy_version.size() <= 64 &&
        std::all_of(policy_version.begin(), policy_version.end(),
                    [](unsigned char ch) {
                        return (ch >= 'A' && ch <= 'Z') ||
                               (ch >= 'a' && ch <= 'z') ||
                               (ch >= '0' && ch <= '9') || ch == '.' ||
                               ch == '_' || ch == '-';
                    });
    if (!valid_policy ||
        maximum_fields > kMaximumFieldsPerSystem ||
        candidate_attempts == 0 || candidate_attempts > 256 ||
        minimum_nodes < kMinimumNodesPerField ||
        maximum_nodes > kMaximumNodesPerField ||
        minimum_nodes > maximum_nodes || maximum_pockets == 0 ||
        maximum_pockets > 8 || !finite_positive(single_inner_floor_au) ||
        !finite_positive(single_outer_limit_au) ||
        single_outer_limit_au <= single_inner_floor_au ||
        !finite_positive(circumbinary_outer_limit_au) ||
        !finite_positive(s_type_stability_margin) ||
        s_type_stability_margin > 1.0 ||
        p_type_stability_margin < 1.0 ||
        !std::isfinite(p_type_stability_margin) ||
        !finite_positive(planet_clearance_fraction) ||
        planet_clearance_fraction >= 1.0 ||
        !finite_nonnegative(field_clearance_fraction) ||
        field_clearance_fraction > 2.0 ||
        !finite_positive(minimum_width_fraction) ||
        maximum_width_fraction < minimum_width_fraction ||
        maximum_width_fraction > 0.5 ||
        !std::isfinite(maximum_eccentricity) ||
        maximum_eccentricity < 0.001 ||
        maximum_eccentricity > 0.20 ||
        !finite_nonnegative(maximum_inclination_deg) ||
        maximum_inclination_deg > 180.0 ||
        !finite_positive(maximum_node_quantity_kg) ||
        !finite_positive(binary_mass_tolerance) ||
        binary_mass_tolerance > 0.01) {
        error_out = "invalid asteroid-generation policy bounds";
        return false;
    }
    double probability_sum = 0.0;
    for (const double probability : field_count_probabilities) {
        if (!finite_nonnegative(probability)) {
            error_out = "field-count probabilities must be finite and nonnegative";
            return false;
        }
        probability_sum += probability;
    }
    if (std::abs(probability_sum - 1.0) > 1.0e-12) {
        error_out = "field-count probabilities must sum to one";
        return false;
    }
    error_out.clear();
    return true;
}

std::string Config::canonical_text() const {
    std::string text = std::format(
        "asteroid-config-v1\nseed={}\npolicy={}\nmaximum_fields={}\n"
        "candidate_attempts={}\nminimum_nodes={}\nmaximum_nodes={}\n"
        "maximum_pockets={}\nsingle_inner_floor_au={}\n"
        "single_outer_limit_au={}\ncircumbinary_outer_limit_au={}\n"
        "s_type_stability_margin={}\np_type_stability_margin={}\n"
        "planet_clearance_fraction={}\nfield_clearance_fraction={}\n"
        "minimum_width_fraction={}\nmaximum_width_fraction={}\n"
        "maximum_eccentricity={}\nmaximum_inclination_deg={}\n"
        "maximum_node_quantity_kg={}\nbinary_mass_tolerance={}\n",
        seed, generation::escape_identity(policy_version), maximum_fields,
        candidate_attempts, minimum_nodes, maximum_nodes, maximum_pockets,
        single_inner_floor_au, single_outer_limit_au,
        circumbinary_outer_limit_au, s_type_stability_margin,
        p_type_stability_margin, planet_clearance_fraction,
        field_clearance_fraction, minimum_width_fraction,
        maximum_width_fraction, maximum_eccentricity,
        maximum_inclination_deg, maximum_node_quantity_kg,
        binary_mass_tolerance);
    for (std::size_t i = 0; i < field_count_probabilities.size(); ++i) {
        text += std::format("field_count_probability_{}={}\n", i,
                            field_count_probabilities[i]);
    }
    return text;
}

bool Constants::validate(std::string& error_out) const {
    if (!finite_positive(gravitational_constant_m3_kg_s2) ||
        !finite_positive(astronomical_unit_m) ||
        !finite_positive(solar_mass_kg)) {
        error_out = "asteroid-generation constants must be finite and positive";
        return false;
    }
    error_out.clear();
    return true;
}

std::string Constants::canonical_text() const {
    return std::format("G={}\nAU_m={}\nsolar_mass_kg={}\n",
                       gravitational_constant_m3_kg_s2,
                       astronomical_unit_m, solar_mass_kg);
}

std::string_view to_string(HostMode mode) {
    switch (mode) {
    case HostMode::SingleStar: return "single_star";
    case HostMode::BinarySType: return "binary_s_type";
    case HostMode::BinaryPType: return "binary_p_type";
    }
    return "invalid";
}

std::string_view to_string(ResourceKind resource) {
    switch (resource) {
    case ResourceKind::Silicate: return "silicate";
    case ResourceKind::MetallicIronNickel: return "metallic_iron_nickel";
    case ResourceKind::Carbonaceous: return "carbonaceous";
    case ResourceKind::WaterIce: return "water_ice";
    case ResourceKind::RareMetalTrace: return "rare_metal_trace";
    }
    return "invalid";
}

bool generate_system(const SystemInput& raw_input, const Config& config,
                     const Constants& constants, SystemResult& result_out,
                     std::string& error_out) {
    if (!config.validate(error_out) || !constants.validate(error_out))
        return false;
    SystemInput input = raw_input;
    std::sort(input.hosts.begin(), input.hosts.end(),
              [](const HostInput& lhs, const HostInput& rhs) {
                  return lhs.stable_key < rhs.stable_key;
              });
    std::sort(input.planet_orbits.begin(), input.planet_orbits.end(),
              [](const PlanetOrbitInput& lhs, const PlanetOrbitInput& rhs) {
                  return std::tie(lhs.stable_key, lhs.host_key) <
                         std::tie(rhs.stable_key, rhs.host_key);
              });
    if (input.stable_key.empty() || input.stable_key.size() > 128 ||
        !std::all_of(input.stable_key.begin(), input.stable_key.end(),
                     [](unsigned char ch) {
                         return ch >= 0x21 && ch <= 0x7e;
                     })) {
        error_out = "system stable key must be printable ASCII";
        return false;
    }
    SystemResult result;
    result.stable_key = input.stable_key;
    result.source_input_hash = hash_text(canonical_source_input(input));
    const std::string config_identity = hash_text(
        config.canonical_text() + constants.canonical_text());
    if (!input.forced_reason_code.empty()) {
        static const std::set<std::string> kAllowedReasons{
            "host_missing", "host_mass_unavailable", "binary_orbit_missing",
            "binary_orbit_inconsistent", "unstable_zone_empty",
            "invalid_orbit_input"};
        if (!kAllowedReasons.contains(input.forced_reason_code)) {
            error_out = "unsupported forced asteroid deferral reason";
            return false;
        }
        make_terminal(result, "deferred", input.forced_reason_code);
    } else if (input.hosts.empty()) {
        make_terminal(result, "deferred",
                      input.host_mode == HostMode::SingleStar
                          ? "host_missing"
                          : "binary_orbit_missing");
    } else if (!supported_mode(input)) {
        make_terminal(result, "deferred", "binary_orbit_missing");
    } else {
        std::set<std::string> host_keys;
        for (const auto& host : input.hosts) {
            if (host.stable_key.empty() || !host_keys.insert(host.stable_key).second) {
                error_out = "host stable keys must be nonempty and unique";
                return false;
            }
            if (!finite_positive(host.mass_kg) || !finite_positive(host.radius_m) ||
                !finite_nonnegative(host.inner_zone_m) ||
                !finite_positive(host.outer_zone_m)) {
                make_terminal(result, "deferred", "host_mass_unavailable");
                break;
            }
        }
        if (result.outcome_code.empty() &&
            input.host_mode != HostMode::SingleStar &&
            (!finite_positive(input.binary_separation_m) ||
             !std::isfinite(input.binary_eccentricity) ||
             input.binary_eccentricity < 0.0 ||
             input.binary_eccentricity >= 1.0 ||
             !std::isfinite(input.binary_mass_fraction) ||
             input.binary_mass_fraction <= 0.0 ||
             input.binary_mass_fraction > 0.5 ||
             !finite_positive(input.binary_primary_mass_kg) ||
             !finite_positive(input.binary_secondary_mass_kg))) {
            make_terminal(result, "deferred", "binary_orbit_inconsistent");
        }
        if (result.outcome_code.empty() &&
            input.host_mode != HostMode::SingleStar) {
            const double binary_total =
                input.binary_primary_mass_kg + input.binary_secondary_mass_kg;
            const double derived_fraction =
                std::min(input.binary_primary_mass_kg,
                         input.binary_secondary_mass_kg) /
                binary_total;
            const double relative_tolerance =
                config.binary_mass_tolerance *
                std::max(1.0, std::abs(derived_fraction));
            const bool component_mass_match =
                input.host_mode != HostMode::BinarySType ||
                ((std::abs(input.hosts[0].mass_kg -
                           input.binary_primary_mass_kg) <=
                      config.binary_mass_tolerance *
                          input.binary_primary_mass_kg &&
                  std::abs(input.hosts[1].mass_kg -
                           input.binary_secondary_mass_kg) <=
                      config.binary_mass_tolerance *
                          input.binary_secondary_mass_kg) ||
                 (std::abs(input.hosts[1].mass_kg -
                           input.binary_primary_mass_kg) <=
                      config.binary_mass_tolerance *
                          input.binary_primary_mass_kg &&
                  std::abs(input.hosts[0].mass_kg -
                           input.binary_secondary_mass_kg) <=
                      config.binary_mass_tolerance *
                          input.binary_secondary_mass_kg));
            const bool barycenter_mass_match =
                input.host_mode != HostMode::BinaryPType ||
                std::abs(input.hosts.front().mass_kg - binary_total) <=
                    config.binary_mass_tolerance * binary_total;
            if (!std::isfinite(binary_total) ||
                std::abs(input.binary_mass_fraction - derived_fraction) >
                    relative_tolerance ||
                !component_mass_match || !barycenter_mass_match) {
                make_terminal(result, "deferred",
                              "binary_orbit_inconsistent");
            }
        }
        if (result.outcome_code.empty()) {
            std::set<std::string> planet_keys;
            for (const auto& planet : input.planet_orbits) {
                if (planet.stable_key.empty() ||
                    !planet_keys.insert(planet.stable_key).second ||
                    !host_keys.contains(planet.host_key) ||
                    !finite_positive(planet.semi_major_axis_m) ||
                    !std::isfinite(planet.eccentricity) ||
                    planet.eccentricity < 0.0 ||
                    planet.eccentricity >= 1.0) {
                    make_terminal(result, "deferred", "invalid_orbit_input");
                    break;
                }
            }
        }
        if (result.outcome_code.empty()) {
            for (const auto& host : input.hosts) {
                double lower = host.inner_zone_m;
                double upper = host.outer_zone_m;
                if (input.host_mode == HostMode::SingleStar) {
                    lower = std::max(
                        lower, std::max(config.single_inner_floor_au *
                                            constants.astronomical_unit_m,
                                        5.0 * host.radius_m));
                    upper = std::min(
                        upper, config.single_outer_limit_au *
                                   constants.astronomical_unit_m);
                } else if (input.host_mode == HostMode::BinarySType) {
                    const double ratio =
                        universe_generation::population::
                            s_type_critical_radius_ratio(
                                0.5,
                                input.binary_eccentricity);
                    upper = std::min(
                        upper, config.s_type_stability_margin * ratio *
                                   input.binary_separation_m);
                    lower = std::max(lower, 5.0 * host.radius_m);
                } else {
                    const double ratio =
                        universe_generation::population::
                            p_type_critical_radius_ratio(
                                input.binary_mass_fraction,
                                input.binary_eccentricity);
                    lower = std::max(
                        lower, config.p_type_stability_margin * ratio *
                                   input.binary_separation_m);
                    upper = std::min(
                        upper, config.circumbinary_outer_limit_au *
                                   constants.astronomical_unit_m);
                }
                if (!finite_positive(lower) || !finite_positive(upper) ||
                    lower >= upper) {
                    make_terminal(result, "deferred", "unstable_zone_empty");
                    break;
                }
            }
        }
        if (result.outcome_code.empty()) {
            generation::SeededStream count_stream(stream_seed(
                config.seed, input.stable_key, "field-count", "system",
                config_identity, config.policy_version));
            const double draw = count_stream.uniform_unit();
            double cumulative = 0.0;
            std::size_t requested = config.maximum_fields;
            for (std::size_t count = 0; count <= config.maximum_fields; ++count) {
                cumulative += config.field_count_probabilities[count];
                if (draw < cumulative) {
                    requested = count;
                    break;
                }
            }
            result.requested_field_count = requested;
            result.decision_records.push_back(
                std::format("field_count|requested={}", requested));
            for (std::size_t field_index = 0; field_index < requested;
                 ++field_index) {
                const HostInput& host =
                    input.hosts[field_index % input.hosts.size()];
                double lower = host.inner_zone_m;
                double upper = host.outer_zone_m;
                if (input.host_mode == HostMode::SingleStar) {
                    lower = std::max(lower, std::max(
                        config.single_inner_floor_au *
                            constants.astronomical_unit_m,
                        5.0 * host.radius_m));
                    upper = std::min(upper, config.single_outer_limit_au *
                                                constants.astronomical_unit_m);
                } else if (input.host_mode == HostMode::BinarySType) {
                    lower = std::max(lower, 5.0 * host.radius_m);
                    upper = std::min(
                        upper, config.s_type_stability_margin *
                                   universe_generation::population::
                                        s_type_critical_radius_ratio(
                                            0.5,
                                           input.binary_eccentricity) *
                                   input.binary_separation_m);
                } else {
                    lower = std::max(
                        lower, config.p_type_stability_margin *
                                   universe_generation::population::
                                       p_type_critical_radius_ratio(
                                           input.binary_mass_fraction,
                                           input.binary_eccentricity) *
                                   input.binary_separation_m);
                    upper = std::min(
                        upper, config.circumbinary_outer_limit_au *
                                   constants.astronomical_unit_m);
                }
                bool accepted = false;
                std::string last_rejection = "candidate_budget_exhausted";
                Field selected;
                for (std::size_t attempt = 0;
                     attempt < config.candidate_attempts && !accepted;
                     ++attempt) {
                    const std::string candidate_id =
                        std::format("field-{}-attempt-{}", field_index + 1,
                                    attempt);
                    generation::SeededStream stream(stream_seed(
                        config.seed, input.stable_key, "field-candidate",
                        candidate_id, config_identity, config.policy_version));
                    const double axis =
                        std::exp(std::log(lower) +
                                 (std::log(upper) - std::log(lower)) *
                                     stream.uniform_unit());
                    const double width = stream.uniform_range(
                        config.minimum_width_fraction,
                        config.maximum_width_fraction);
                    Orbit orbit;
                    orbit.semi_major_axis_m = axis;
                    orbit.eccentricity = stream.uniform_range(
                        0.001, config.maximum_eccentricity);
                    orbit.inclination_deg = stream.uniform_range(
                        0.001, config.maximum_inclination_deg);
                    orbit.longitude_ascending_node_deg =
                        stream.uniform_range(0.0, 360.0);
                    orbit.argument_periapsis_deg =
                        stream.uniform_range(0.0, 360.0);
                    orbit.mean_anomaly_at_epoch_deg =
                        stream.uniform_range(0.0, 360.0);
                    orbit.epoch_game_us = 0;
                    orbit.mu_m3_s2 = constants.gravitational_constant_m3_kg_s2 *
                                     host.mass_kg;
                    orbit.period_seconds =
                        period_seconds(axis, orbit.mu_m3_s2);
                    std::string rejection;
                    if (!validate_orbit(orbit)) {
                        rejection = "invalid_generated_orbit";
                    } else if (
                        axis * (1.0 - width * 0.5) *
                                (1.0 - orbit.eccentricity) <
                            lower ||
                        axis * (1.0 + width * 0.5) *
                                (1.0 + orbit.eccentricity) >
                            upper ||
                        axis * (1.0 - width * 0.5) *
                                (1.0 - orbit.eccentricity) <
                            5.0 * host.radius_m) {
                        rejection = "unstable_zone_clearance";
                    } else if (!field_clear_of_planets(
                                   host, orbit, width, input.planet_orbits,
                                   config.planet_clearance_fraction)) {
                        rejection = "planet_or_stellar_clearance";
                    }
                    if (!rejection.empty()) {
                        last_rejection = rejection;
                        result.decision_records.push_back(std::format(
                            "{}|rejected={}", candidate_id, rejection));
                        continue;
                    }
                    std::vector<Field> same_host_fields;
                    for (const auto& previous : result.fields) {
                        if (previous.host_key == host.stable_key)
                            same_host_fields.push_back(previous);
                    }
                    if (!same_host_fields.empty() &&
                        !field_clear_of_fields(orbit, width, same_host_fields,
                                               config.field_clearance_fraction))
                    {
                        last_rejection = "field_envelope_overlap";
                        result.decision_records.push_back(std::format(
                            "{}|rejected={}", candidate_id, last_rejection));
                        continue;
                    }

                    selected.stable_key = input.stable_key + "|FIELD|" +
                                          std::format("{:02}", field_index + 1);
                    selected.host_key = host.stable_key;
                    selected.seed = stream_seed(
                        config.seed, input.stable_key, "field-definition",
                        selected.stable_key, config_identity,
                        config.policy_version);
                    selected.host_mode = input.host_mode;
                    selected.orbit = orbit;
                    selected.width_fraction = width;
                    selected.angular_extent_deg =
                        stream.uniform_range(90.0, 330.0);
                    result.decision_records.push_back(std::format(
                        "{}|accepted={}", candidate_id,
                        generation::escape_identity(selected.stable_key)));
                    accepted = true;
                }
                if (!accepted) {
                    ++result.rejected_field_count;
                    if (result.reason_code.empty())
                        result.reason_code = last_rejection;
                    result.decision_records.push_back(std::format(
                        "field-{}|candidate_budget_exhausted|last_reason={}",
                        field_index + 1, last_rejection));
                    continue;
                }

                generation::SeededStream pocket_stream(stream_seed(
                    config.seed, input.stable_key, "pocket-count",
                    selected.stable_key, config_identity,
                    config.policy_version));
                const std::size_t pocket_count =
                    1 + static_cast<std::size_t>(
                            pocket_stream.uniform_unit() *
                            static_cast<double>(config.maximum_pockets));
                const std::size_t total_node_count = config.minimum_nodes +
                    static_cast<std::size_t>(
                        pocket_stream.uniform_unit() *
                        static_cast<double>(config.maximum_nodes -
                                            config.minimum_nodes + 1));
                for (std::size_t pocket_index = 0;
                     pocket_index < pocket_count; ++pocket_index) {
                    const std::size_t node_count =
                        total_node_count / pocket_count +
                        (pocket_index < total_node_count % pocket_count ? 1 : 0);
                    if (!generate_pocket(selected, host, pocket_index,
                                         pocket_count, node_count, config,
                                         constants, config.seed,
                                         input.stable_key, config_identity,
                                         config.policy_version,
                                         error_out)) {
                        return false;
                    }
                }
                selected.canonical_text = canonical_field(selected);
                selected.canonical_hash = hash_text(selected.canonical_text);
                result.fields.push_back(std::move(selected));
            }
            if (requested == 0) {
                make_terminal(result, "zero_fields", "zero_fields");
            } else if (result.fields.empty()) {
                make_terminal(result, "fields_deferred",
                              "candidate_budget_exhausted");
            } else {
                result.outcome_code = "fields_generated";
                if (result.rejected_field_count == 0)
                    result.reason_code.clear();
            }
        }
    }

    result.canonical_text = std::format(
        "asteroid-system-v1\ngenerator={}\nalgorithm={}\npolicy={}\n"
        "seed={}\nsystem={}\noutcome={}\nreason={}\n"
        "host_mode={}\nbinary_separation_m={}\nbinary_eccentricity={}\n"
        "binary_mass_fraction={}\nbinary_primary_mass_kg={}\n"
        "binary_secondary_mass_kg={}\nrequested_fields={}\nrejected_fields={}\n"
        "source_input_hash={}\nconfig={}\nconstants={}\n",
        generation::escape_identity(kGeneratorKey), kAlgorithmVersion,
        generation::escape_identity(config.policy_version), config.seed,
        generation::escape_identity(result.stable_key), result.outcome_code,
        result.reason_code, to_string(input.host_mode),
        input.binary_separation_m, input.binary_eccentricity,
        input.binary_mass_fraction, input.binary_primary_mass_kg,
        input.binary_secondary_mass_kg, result.requested_field_count,
        result.rejected_field_count, result.source_input_hash,
        hash_text(config.canonical_text()),
        hash_text(constants.canonical_text()));
    for (const auto& host : input.hosts) {
        result.canonical_text += std::format(
            "host={}|{}|{}|{}|{}\n",
            generation::escape_identity(host.stable_key), host.mass_kg,
            host.radius_m, host.inner_zone_m, host.outer_zone_m);
    }
    for (const auto& planet : input.planet_orbits) {
        result.canonical_text += std::format(
            "planet={}|{}|{}|{}\n",
            generation::escape_identity(planet.stable_key),
            generation::escape_identity(planet.host_key),
            planet.semi_major_axis_m, planet.eccentricity);
    }
    for (const auto& decision : result.decision_records) {
        result.canonical_text +=
            std::format("decision={}\n", decision);
    }
    for (const auto& field : result.fields) {
        result.canonical_text +=
            std::format("field={}\n", field.canonical_hash);
    }
    result.canonical_hash = hash_text(result.canonical_text);
    result_out = std::move(result);
    error_out.clear();
    return true;
}

} // namespace kepler::asteroids
