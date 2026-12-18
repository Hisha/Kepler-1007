#include "universe_generation/population.hpp"

#include "catalog/sha256.hpp"
#include "generation/canonical.hpp"
#include "generation/orbital_math.hpp"
#include "generation/rng.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <numbers>
#include <string_view>
#include <utility>

namespace kepler::universe_generation::population {
namespace {

constexpr double kPi = std::numbers::pi_v<double>;
constexpr double kMinimumPrimaryMassSolar = 0.55;
constexpr double kMaximumPrimaryMassSolar = 1.35;

struct Zone final {
    double inner_m{0};
    double outer_m{0};
    double host_mass_kg{0};
    double host_luminosity_w{0};
    bool valid{false};
};

struct PlanetDraft final {
    Body body;
    double semimajor_axis_m{0};
    double eccentricity{0};
    double inclination_deg{0};
    double node_deg{0};
    double periapsis_deg{0};
    double anomaly_deg{0};
};

bool finite_positive(double value) {
    return std::isfinite(value) && value > 0.0;
}

bool is_sha256(std::string_view value) {
    if (value.size() != 64) return false;
    return std::all_of(value.begin(), value.end(), [](unsigned char ch) {
        return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
    });
}

bool valid_stable_key(std::uint64_t ordinal, std::string_view stable_key) {
    if (ordinal < 102 || ordinal > 1'000'000 ||
        stable_key != std::format("SYN-{:07}", ordinal)) {
        return false;
    }
    return true;
}

std::uint64_t derive_seed(std::uint64_t seed, std::string_view stable_key,
                          std::string_view stream_key,
                          std::string_view policy_version) {
    std::string identity(stable_key);
    identity.push_back('|');
    identity.append(stream_key);
    identity.push_back('|');
    identity.append(policy_version);
    return generation::derive_system_subseed(
        seed, "k1007-gen-v1", kGeneratorKey, kAlgorithmVersion, identity);
}

double normalize_angle(double value) {
    double result = std::fmod(value, 360.0);
    if (result < 0.0) result += 360.0;
    if (result >= 360.0) result = 0.0;
    return result;
}

double stellar_luminosity(double radius_m, double temperature_k,
                          const Config& config) {
    const double ratio = radius_m * radius_m * temperature_k * temperature_k *
                         temperature_k * temperature_k;
    return 4.0 * kPi * config.stefan_boltzmann_w_m2_k4 * ratio;
}

std::string spectral_class(double temperature_k) {
    if (temperature_k >= 30'000.0) return "O";
    if (temperature_k >= 10'000.0) return "B";
    if (temperature_k >= 7'500.0) return "A";
    if (temperature_k >= 6'000.0) return "F";
    if (temperature_k >= 5'200.0) return "G";
    if (temperature_k >= 3'700.0) return "K";
    if (temperature_k >= 2'400.0) return "M";
    return "L";
}

double log_uniform(generation::SeededStream& rng, double low, double high) {
    return std::exp(std::log(low) + rng.uniform_unit() *
                                         (std::log(high) - std::log(low)));
}

std::size_t draw_poisson_count(generation::SeededStream& rng, double mean,
                               std::size_t cap) {
    const double draw = rng.uniform_unit();
    double probability = std::exp(-mean);
    double cumulative = probability;
    std::size_t count = 0;
    while (draw > cumulative && count < cap) {
        ++count;
        probability *= mean / static_cast<double>(count);
        cumulative += probability;
    }
    return count;
}

PlanetClass draw_planet_class(generation::SeededStream& rng, double host_mass,
                              const GenerationConstants& constants) {
    const double solar_mass = host_mass / constants.solar_mass_kg;
    const double h = std::clamp(solar_mass, 0.25, 2.0);
    const double rocky = std::max(0.0, 0.48 - 0.08 * std::log2(h));
    const double super_earth = 0.27;
    const double neptunian = 0.18;
    const double giant = std::max(0.0, 0.07 + 0.08 * std::log2(h));
    const double total = rocky + super_earth + neptunian + giant;
    const double draw = rng.uniform_unit() * total;
    if (draw < rocky) return PlanetClass::Rocky;
    if (draw < rocky + super_earth) return PlanetClass::SuperEarth;
    if (draw < rocky + super_earth + neptunian) return PlanetClass::Neptunian;
    return PlanetClass::Giant;
}

void class_parameters(PlanetClass planet_class, double& low_mass_earth,
                      double& high_mass_earth, double& density_kg_m3) {
    switch (planet_class) {
    case PlanetClass::Rocky:
        low_mass_earth = 0.1;
        high_mass_earth = 2.0;
        density_kg_m3 = 5500.0;
        break;
    case PlanetClass::SuperEarth:
        low_mass_earth = 2.0;
        high_mass_earth = 10.0;
        density_kg_m3 = 4500.0;
        break;
    case PlanetClass::Neptunian:
        low_mass_earth = 10.0;
        high_mass_earth = 100.0;
        density_kg_m3 = 1600.0;
        break;
    case PlanetClass::Giant:
        low_mass_earth = 100.0;
        high_mass_earth = 1000.0;
        density_kg_m3 = 1300.0;
        break;
    }
}

std::vector<PlanetDraft> make_planet_drafts(
    const SystemInput& input, const Config& config,
    const GenerationConstants& constants, const Zone& zone,
    std::size_t requested_count) {
    std::vector<PlanetDraft> drafts;
    drafts.reserve(requested_count);
    for (std::size_t i = 0; i < requested_count; ++i) {
        const std::string key =
            std::format("{}-P{:02}", input.stable_key, i + 1);
        generation::SeededStream rng(
            derive_seed(config.seed, input.stable_key, key,
                        config.policy_version));
        PlanetDraft draft;
        draft.body.role = BodyRole::Planet;
        draft.body.stable_key = key;
        draft.body.display_name =
            std::format("{} planet {}", input.stable_key, i + 1);
        draft.body.body_seed = derive_seed(config.seed, input.stable_key,
                                            key + "|body",
                                            config.policy_version);
        draft.body.planet_class =
            draw_planet_class(rng, zone.host_mass_kg, constants);
        double low_mass_earth = 0.0;
        double high_mass_earth = 0.0;
        class_parameters(draft.body.planet_class, low_mass_earth,
                         high_mass_earth, draft.body.assumed_density_kg_m3);
        const double mass_earth =
            log_uniform(rng, low_mass_earth, high_mass_earth);
        draft.body.mass_kg = mass_earth * constants.earth_mass_kg;
        draft.body.radius_m = std::cbrt(
            3.0 * draft.body.mass_kg /
            (4.0 * kPi * draft.body.assumed_density_kg_m3));
        draft.eccentricity = rng.uniform_range(0.0, 0.08);
        draft.inclination_deg = rng.uniform_range(0.0, 5.0);
        draft.node_deg = rng.uniform_angle_deg();
        draft.periapsis_deg = rng.uniform_angle_deg();
        draft.anomaly_deg = rng.uniform_angle_deg();
        draft.body.warnings = {"planet_density_assumed",
                               "equilibrium_temperature_proxy"};
        drafts.push_back(std::move(draft));
    }
    return drafts;
}

bool placement_is_stable(const std::vector<PlanetDraft>& drafts,
                         const Zone& zone, const Config& config) {
    if (drafts.empty()) return true;
    for (const PlanetDraft& planet : drafts) {
        if (!finite_positive(planet.semimajor_axis_m) ||
            !(planet.eccentricity >= 0.0 && planet.eccentricity < 1.0) ||
            !std::isfinite(planet.eccentricity) ||
            planet.semimajor_axis_m * (1.0 - planet.eccentricity) <
                zone.inner_m ||
            planet.semimajor_axis_m * (1.0 + planet.eccentricity) >
                zone.outer_m) {
            return false;
        }
    }
    for (std::size_t i = 1; i < drafts.size(); ++i) {
        const PlanetDraft& inner = drafts[i - 1];
        const PlanetDraft& outer = drafts[i];
        const double mutual_hill =
            0.5 * (inner.semimajor_axis_m + outer.semimajor_axis_m) *
            std::cbrt((inner.body.mass_kg + outer.body.mass_kg) /
                      (3.0 * zone.host_mass_kg));
        const double delta = outer.semimajor_axis_m - inner.semimajor_axis_m;
        const double radial_clearance =
            outer.semimajor_axis_m * (1.0 - outer.eccentricity) -
            inner.semimajor_axis_m * (1.0 + inner.eccentricity);
        if (!finite_positive(mutual_hill) ||
            delta < config.minimum_mutual_hill_clearance * mutual_hill ||
            radial_clearance <
                config.minimum_mutual_hill_clearance * mutual_hill) {
            return false;
        }
    }
    return true;
}

bool place_planets(std::vector<PlanetDraft>& drafts, const SystemInput& input,
                   const Config& config, const Zone& zone) {
    if (drafts.empty()) return true;
    const double log_inner = std::log(zone.inner_m);
    const double log_width = std::log(zone.outer_m / zone.inner_m);
    for (std::size_t attempt = 0; attempt < config.candidate_attempts;
         ++attempt) {
        generation::SeededStream layout_rng(
            derive_seed(config.seed, input.stable_key,
                        std::format("planet-layout-{}", attempt),
                        config.policy_version));
        const double denominator = static_cast<double>(drafts.size() + 1);
        for (std::size_t i = 0; i < drafts.size(); ++i) {
            const double fraction = static_cast<double>(i + 1) / denominator;
            const double jitter =
                (layout_rng.uniform_unit() - 0.5) * 0.20 / denominator;
            const double adjusted = std::clamp(
                fraction + jitter, 1.0 / denominator,
                static_cast<double>(drafts.size()) / denominator);
            drafts[i].semimajor_axis_m =
                std::exp(log_inner + adjusted * log_width);
        }
        std::sort(drafts.begin(), drafts.end(),
                  [](const PlanetDraft& lhs, const PlanetDraft& rhs) {
                      return lhs.semimajor_axis_m < rhs.semimajor_axis_m;
                  });
        if (placement_is_stable(drafts, zone, config)) return true;
    }
    return false;
}

void add_planets(SystemPopulation& result, const SystemInput& input,
                 const Config& config, const GenerationConstants& constants,
                 const Zone& zone) {
    generation::SeededStream count_rng(
        derive_seed(config.seed, input.stable_key, "planet-count",
                    config.policy_version));
    const double width_au = (zone.outer_m - zone.inner_m) /
                            constants.astronomical_unit_m;
    const double host_solar = zone.host_mass_kg / constants.solar_mass_kg;
    const double mean = std::clamp(
        config.single_count_intercept +
            config.count_real_estate_coefficient *
                std::log1p(width_au / 0.1) +
            config.count_host_mass_coefficient * std::log2(1.0 + host_solar),
        config.poisson_mean_min, config.poisson_mean_max);
    result.requested_planet_count =
        draw_poisson_count(count_rng, mean, config.maximum_planets);

    if (result.requested_planet_count == 0) {
        result.outcome_code = "planet_population_zero";
        result.reason_codes.push_back("planet_population_zero");
        return;
    }

    auto drafts = make_planet_drafts(input, config, constants, zone,
                                     result.requested_planet_count);
    bool placed = place_planets(drafts, input, config, zone);
    while (!placed && !drafts.empty()) {
        drafts.pop_back();
        result.reason_codes.push_back("planet_population_trimmed");
        placed = place_planets(drafts, input, config, zone);
    }
    if (drafts.empty()) {
        result.outcome_code = "planet_candidate_budget_exhausted";
        result.reason_codes.push_back("planet_candidate_budget_exhausted");
        return;
    }

    std::size_t generated_count = 0;
    for (PlanetDraft& draft : drafts) {
        const double mu = constants.gravitational_constant_m3_kg1_s2 *
                          (zone.host_mass_kg + draft.body.mass_kg);
        const double period =
            2.0 * kPi *
            std::sqrt(draft.semimajor_axis_m * draft.semimajor_axis_m *
                      draft.semimajor_axis_m / mu);
        const double luminosity_fraction =
            zone.host_luminosity_w / constants.solar_luminosity_w;
        const double au_distance =
            draft.semimajor_axis_m / constants.astronomical_unit_m;
        const double temperature =
            std::pow((1.0 - config.bond_albedo) * luminosity_fraction /
                         (4.0 * au_distance * au_distance),
                     0.25) *
            config.solar_effective_temperature_k;
        if (!finite_positive(mu) || !finite_positive(period) ||
            !finite_positive(temperature)) {
            result.reason_codes.push_back("planet_candidate_nonfinite");
            continue;
        }
        draft.body.equilibrium_temperature_k = temperature;
        draft.body.orbit = Orbit{
            input.stable_key,
            draft.semimajor_axis_m,
            draft.eccentricity,
            draft.inclination_deg,
            draft.node_deg,
            draft.periapsis_deg,
            draft.anomaly_deg,
            config.epoch_game_us,
            mu,
            period};
        result.bodies.push_back(std::move(draft.body));
        ++generated_count;
    }
    if (generated_count == 0) {
        result.outcome_code = "planet_candidate_budget_exhausted";
        result.reason_codes.push_back("planet_candidate_budget_exhausted");
    } else {
        result.outcome_code = "planets_generated";
    }
}

std::string canonical_system(const SystemInput& input, const Config& config,
                             const SystemPopulation& result) {
    std::string text = "synthetic-system-population-v1\n";
    text += std::format("generator_key={}\n", kGeneratorKey);
    text += std::format("algorithm_version={}\n", kAlgorithmVersion);
    text += std::format("policy_version={}\n",
                        generation::escape_identity(config.policy_version));
    text += std::format("config_identity={}\n", result.config_identity);
    text += std::format("system_key={}\n",
                        generation::escape_identity(input.stable_key));
    text += std::format("system_ordinal={}\n", input.ordinal);
    text += std::format("v1_canonical_hash={}\n", input.v1_canonical_hash);
    text += std::format("system_seed={}\n", result.system_seed);
    text += std::format("architecture={}\n", to_string(result.architecture));
    text += std::format("requested_planet_count={}\n",
                        result.requested_planet_count);
    text += std::format("outcome_code={}\n", result.outcome_code);

    std::vector<const Body*> ordered;
    ordered.reserve(result.bodies.size());
    for (const Body& body : result.bodies) ordered.push_back(&body);
    std::sort(ordered.begin(), ordered.end(), [](const Body* lhs, const Body* rhs) {
        return lhs->stable_key < rhs->stable_key;
    });
    for (const Body* body : ordered) {
        text += std::format(
            "body={} role={} seed={} mass_kg={} radius_m={} temperature_k={} "
            "luminosity_w={} spectral={} planet_class={} density_kg_m3={} "
            "confidence_tier={} equilibrium_temperature_k={}\n",
            generation::escape_identity(body->stable_key), to_string(body->role),
            body->body_seed, body->mass_kg, body->radius_m, body->temperature_k,
            body->luminosity_w, body->spectral_class,
            to_string(body->planet_class), body->assumed_density_kg_m3,
            body->confidence_tier,
            body->equilibrium_temperature_k
                ? std::format("{}", *body->equilibrium_temperature_k)
                : std::string("<none>"));
        if (body->orbit) {
            const Orbit& orbit = *body->orbit;
            text += std::format(
                "orbit={} parent={} a_m={} e={} i_deg={} node_deg={} "
                "periapsis_deg={} anomaly_deg={} epoch_game_us={} mu_m3_s2={} "
                "period_s={}\n",
                generation::escape_identity(body->stable_key),
                generation::escape_identity(orbit.parent_key),
                orbit.semi_major_axis_m, orbit.eccentricity,
                orbit.inclination_deg, orbit.longitude_ascending_node_deg,
                orbit.argument_periapsis_deg,
                orbit.mean_anomaly_at_epoch_deg, orbit.epoch_game_us,
                orbit.mu_m3_s2, orbit.period_seconds);
        }
        for (const std::string& warning : body->warnings) {
            text += std::format("body_warning={} code={}\n",
                                generation::escape_identity(body->stable_key),
                                warning);
        }
    }
    for (const std::string& reason : result.reason_codes) {
        text += std::format("reason_code={}\n", reason);
    }
    for (const std::string& warning : result.warnings) {
        text += std::format("warning_code={}\n", warning);
    }
    return text;
}

Zone single_zone(const SystemInput& input, const Config& config,
                 const GenerationConstants& constants, double luminosity) {
    Zone zone;
    zone.inner_m = std::max(config.single_inner_floor_au *
                                constants.astronomical_unit_m,
                            5.0 * input.primary_radius_m);
    zone.outer_m = config.single_outer_limit_au *
                   constants.astronomical_unit_m;
    zone.host_mass_kg = input.primary_mass_kg;
    zone.host_luminosity_w = luminosity;
    zone.valid = finite_positive(zone.inner_m) &&
                 finite_positive(zone.outer_m) &&
                 zone.outer_m > zone.inner_m;
    return zone;
}

} // namespace

bool Config::validate(std::string& error_out) const {
    const auto in_range = [](double value, double low, double high) {
        return std::isfinite(value) && value >= low && value <= high;
    };
    if (seed > static_cast<std::uint64_t>(
                   std::numeric_limits<std::int64_t>::max())) {
        error_out = "population seed must be in [0, INT64_MAX]";
        return false;
    }
    if (policy_version.empty() || policy_version.size() > 64 ||
        !std::all_of(policy_version.begin(), policy_version.end(),
                     [](unsigned char ch) {
                         return (ch >= 'a' && ch <= 'z') ||
                                (ch >= 'A' && ch <= 'Z') ||
                                (ch >= '0' && ch <= '9') || ch == '.' ||
                                ch == '_' || ch == '-';
                     })) {
        error_out =
            "population policy version must be 1-64 ASCII letters, digits, '.', '_' or '-'";
        return false;
    }
    if (!in_range(binary_fraction, 0.0, 1.0) ||
        !in_range(minimum_stellar_mass_solar, 0.01, 1.0) ||
        !in_range(minimum_mass_ratio, 0.01, 1.0) ||
        !in_range(maximum_mass_ratio, minimum_mass_ratio, 1.0) ||
        !in_range(minimum_binary_separation_au, 0.001, 1000.0) ||
        !in_range(maximum_binary_separation_au,
                  minimum_binary_separation_au, 1000.0) ||
        !in_range(maximum_binary_eccentricity, 0.0, 0.8) ||
        !in_range(single_inner_floor_au, 1e-5, 10.0) ||
        !in_range(single_outer_limit_au, single_inner_floor_au, 1000.0) ||
        !in_range(binary_outer_limit_au, 0.001, 1000.0) ||
        !in_range(s_type_stability_margin, 0.1, 1.0) ||
        !in_range(p_type_stability_margin, 1.0, 10.0) ||
        !in_range(minimum_mutual_hill_clearance, 1.0, 100.0) ||
        !in_range(stefan_boltzmann_w_m2_k4, 1e-12, 1e-4) ||
        !in_range(solar_effective_temperature_k, 1000.0, 10000.0) ||
        !in_range(bond_albedo, 0.0, 0.99) ||
        !in_range(single_count_intercept, 0.0, 20.0) ||
        !in_range(count_real_estate_coefficient, 0.0, 20.0) ||
        !in_range(count_host_mass_coefficient, 0.0, 20.0) ||
        !in_range(poisson_mean_min, 0.01, 15.0) ||
        !in_range(poisson_mean_max, poisson_mean_min, 15.0)) {
        error_out = "population configuration contains an invalid finite range";
        return false;
    }
    if (maximum_planets < 1 ||
        maximum_planets > kMaximumPlanetsPerSystem) {
        error_out = "maximum_planets must be in [1, 15]";
        return false;
    }
    if (candidate_attempts < 1 || candidate_attempts > 128) {
        error_out = "candidate_attempts must be in [1, 128]";
        return false;
    }
    if (epoch_game_us < 0) {
        error_out = "generated epoch_game_us must be nonnegative";
        return false;
    }
    error_out.clear();
    return true;
}

std::string Config::canonical_text() const {
    std::string text = std::format(
        "generator_key={}\nalgorithm_version={}\npolicy_version={}\nseed={}\n"
        "binary_fraction={}\nminimum_stellar_mass_solar={}\n"
        "minimum_mass_ratio={}\nmaximum_mass_ratio={}\n"
        "minimum_binary_separation_au={}\nmaximum_binary_separation_au={}\n"
        "maximum_binary_eccentricity={}\nsingle_inner_floor_au={}\n"
        "single_outer_limit_au={}\nbinary_outer_limit_au={}\n"
        "s_type_stability_margin={}\np_type_stability_margin={}\n"
        "minimum_mutual_hill_clearance={}\nmaximum_planets={}\n"
        "candidate_attempts={}\nepoch_game_us={}\n"
        "stefan_boltzmann_w_m2_k4={}\nsolar_effective_temperature_k={}\n"
        "bond_albedo={}\nsingle_count_intercept={}\n"
        "count_real_estate_coefficient={}\ncount_host_mass_coefficient={}\n"
        "poisson_mean_min={}\npoisson_mean_max={}\n",
        kGeneratorKey, kAlgorithmVersion,
        generation::escape_identity(policy_version), seed, binary_fraction,
        minimum_stellar_mass_solar, minimum_mass_ratio, maximum_mass_ratio,
        minimum_binary_separation_au, maximum_binary_separation_au,
        maximum_binary_eccentricity, single_inner_floor_au,
        single_outer_limit_au, binary_outer_limit_au, s_type_stability_margin,
        p_type_stability_margin, minimum_mutual_hill_clearance, maximum_planets,
        candidate_attempts, epoch_game_us, stefan_boltzmann_w_m2_k4,
        solar_effective_temperature_k, bond_albedo, single_count_intercept,
        count_real_estate_coefficient, count_host_mass_coefficient,
        poisson_mean_min, poisson_mean_max);
    text +=
        "fixed_policy_constants_begin\n"
        "primary_mass_solar_min=0.55\n"
        "primary_mass_solar_max=1.35\n"
        "primary_radius_mass_exponent=0.8\n"
        "minimum_companion_mass_solar=0.08\n"
        "binary_inclination_deg_max=10\n"
        "secondary_temperature_mass_exponent=0.45\n"
        "p_type_outer_limit_au=20\n"
        "star_inner_clearance_radii=5\n"
        "planet_eccentricity_max=0.08\n"
        "planet_inclination_deg_max=5\n"
        "planet_layout_jitter_fraction=0.20\n"
        "rocky_mass_earth=0.1,2.0\n"
        "super_earth_mass_earth=2.0,10.0\n"
        "neptunian_mass_earth=10.0,100.0\n"
        "giant_mass_earth=100.0,1000.0\n"
        "rocky_density_kg_m3=5500\n"
        "super_earth_density_kg_m3=4500\n"
        "neptunian_density_kg_m3=1600\n"
        "giant_density_kg_m3=1300\n"
        "class_weight_formula=rocky:0.48-0.08*log2(h);super:0.27;"
        "neptunian:0.18;giant:0.07+0.08*log2(h)\n"
        "fixed_policy_constants_end\n";
    return text;
}

bool GenerationConstants::validate(std::string& error_out) const {
    if (!finite_positive(gravitational_constant_m3_kg1_s2) ||
        !finite_positive(solar_mass_kg) || !finite_positive(solar_radius_m) ||
        !finite_positive(earth_mass_kg) ||
        !finite_positive(astronomical_unit_m) ||
        !finite_positive(solar_luminosity_w)) {
        error_out = "generation constants must all be finite and positive";
        return false;
    }
    error_out.clear();
    return true;
}

std::string GenerationConstants::canonical_text() const {
    return std::format(
        "gravitational_constant_m3_kg1_s2={}\nsolar_mass_kg={}\n"
        "solar_radius_m={}\nearth_mass_kg={}\n"
        "astronomical_unit_m={}\nsolar_luminosity_w={}\n",
        gravitational_constant_m3_kg1_s2, solar_mass_kg, solar_radius_m,
        earth_mass_kg, astronomical_unit_m, solar_luminosity_w);
}

std::string Config::identity(const GenerationConstants& constants) const {
    return catalog::Sha256::hex_of(canonical_text() +
                                   "constants_begin\n" +
                                   constants.canonical_text() +
                                   "constants_end\n");
}

bool generate_system_population(const SystemInput& input, const Config& config,
                                const GenerationConstants& constants,
                                SystemPopulation& result_out,
                                std::string& error_out) {
    if (!config.validate(error_out)) return false;
    if (!constants.validate(error_out)) return false;
    if (!valid_stable_key(input.ordinal, input.stable_key) ||
        !is_sha256(input.v1_canonical_hash)) {
        error_out = "system input requires a valid V010 stable key and v1 hash";
        return false;
    }
    if (!finite_positive(input.primary_mass_kg) ||
        !finite_positive(input.primary_radius_m) ||
        !finite_positive(input.primary_temperature_k)) {
        error_out = "primary star mass, radius and temperature must be finite and positive";
        return false;
    }
    const double primary_solar =
        input.primary_mass_kg / constants.solar_mass_kg;
    if (primary_solar < kMinimumPrimaryMassSolar ||
        primary_solar > kMaximumPrimaryMassSolar) {
        error_out = "v1 primary star mass is outside the pinned synthetic range";
        return false;
    }
    if (input.primary_temperature_k < 3800.0 ||
        input.primary_temperature_k >= 7200.0) {
        error_out = "v1 primary temperature is outside the pinned synthetic range";
        return false;
    }
    const double expected_primary_radius =
        std::pow(primary_solar, 0.8) * constants.solar_radius_m;
    if (!finite_positive(expected_primary_radius) ||
        std::abs(input.primary_radius_m - expected_primary_radius) >
            expected_primary_radius * 1.0e-12) {
        error_out = "v1 primary radius disagrees with the pinned mass-radius policy";
        return false;
    }

    SystemPopulation result;
    result.ordinal = input.ordinal;
    result.stable_key = input.stable_key;
    result.config_identity = config.identity(constants);
    result.system_seed = derive_seed(config.seed, input.stable_key,
                                     "system-root", config.policy_version);

    Body primary;
    primary.role = BodyRole::PrimaryStar;
    primary.stable_key = input.stable_key + "-A";
    primary.display_name = primary.stable_key;
    primary.body_seed = derive_seed(config.seed, input.stable_key, "primary",
                                    config.policy_version);
    primary.mass_kg = input.primary_mass_kg;
    primary.radius_m = input.primary_radius_m;
    primary.temperature_k = input.primary_temperature_k;
    primary.luminosity_w = stellar_luminosity(
        input.primary_radius_m, input.primary_temperature_k, config);
    primary.spectral_class = spectral_class(input.primary_temperature_k);
    primary.warnings = {"stellar_luminosity_derived",
                        "spectral_class_approximate"};

    generation::SeededStream binary_rng(
        derive_seed(config.seed, input.stable_key, "binary-candidate",
                    config.policy_version));
    bool binary_selected = binary_rng.uniform_unit() < config.binary_fraction;
    Zone selected_zone;
    std::string selected_parent_key = primary.stable_key;
    double companion_mass_kg = 0.0;
    double binary_separation_m = 0.0;
    double binary_eccentricity = 0.0;
    double binary_inclination_deg = 0.0;
    double binary_node_deg = 0.0;
    double binary_periapsis_deg = 0.0;
    double binary_anomaly_deg = 0.0;
    Body barycenter;
    Body secondary;

    if (binary_selected) {
        const double q_min = std::max(
            config.minimum_mass_ratio,
            config.minimum_stellar_mass_solar / primary_solar);
        if (q_min > config.maximum_mass_ratio) {
            result.reason_codes.push_back("companion_mass_range_empty");
            result.warnings.push_back("binary_candidate_rejected");
            binary_selected = false;
        } else {
            const double ratio =
                binary_rng.uniform_range(q_min, config.maximum_mass_ratio);
            companion_mass_kg = ratio * input.primary_mass_kg;
            binary_separation_m =
                log_uniform(binary_rng, config.minimum_binary_separation_au,
                            config.maximum_binary_separation_au) *
                constants.astronomical_unit_m;
            binary_eccentricity =
                binary_rng.uniform_range(0.0, config.maximum_binary_eccentricity);
            binary_inclination_deg = binary_rng.uniform_range(0.0, 10.0);
            binary_node_deg = binary_rng.uniform_angle_deg();
            binary_periapsis_deg = binary_rng.uniform_angle_deg();
            binary_anomaly_deg = binary_rng.uniform_angle_deg();

            const double total_mass = input.primary_mass_kg + companion_mass_kg;
            const double mass_fraction = companion_mass_kg / total_mass;
            Zone s_zone{
                std::max(config.single_inner_floor_au *
                             constants.astronomical_unit_m,
                         5.0 * input.primary_radius_m),
                config.s_type_stability_margin *
                    s_type_critical_radius_ratio(mass_fraction,
                                                 binary_eccentricity) *
                    binary_separation_m,
                input.primary_mass_kg,
                primary.luminosity_w,
                false};
            s_zone.valid = finite_positive(s_zone.inner_m) &&
                           finite_positive(s_zone.outer_m) &&
                           s_zone.outer_m > s_zone.inner_m;
            Zone p_zone{
                config.p_type_stability_margin *
                    p_type_critical_radius_ratio(mass_fraction,
                                                 binary_eccentricity) *
                    binary_separation_m,
                std::min(20.0, config.binary_outer_limit_au) *
                    constants.astronomical_unit_m,
                total_mass,
                0.0,
                false};
            p_zone.valid = finite_positive(p_zone.inner_m) &&
                           finite_positive(p_zone.outer_m) &&
                           p_zone.outer_m > p_zone.inner_m;

            bool choose_s = false;
            if (!s_zone.valid && !p_zone.valid) {
                result.architecture = Architecture::BinaryNoStableZone;
                result.reason_codes.push_back("binary_no_stable_zone");
                result.outcome_code = "binary_no_stable_zone";
            } else {
                generation::SeededStream mode_rng(
                    derive_seed(config.seed, input.stable_key,
                                "binary-orbit-mode", config.policy_version));
                choose_s = s_zone.valid &&
                           (!p_zone.valid || mode_rng.uniform_unit() < 0.5);
                selected_zone = choose_s ? s_zone : p_zone;
                result.architecture = choose_s ? Architecture::BinarySType
                                               : Architecture::BinaryPType;
                if (!choose_s) selected_parent_key = input.stable_key + "-AB";
            }

            const double secondary_solar =
                companion_mass_kg / constants.solar_mass_kg;
            const double secondary_radius =
                std::pow(secondary_solar, 0.8) * constants.solar_radius_m;
            const double secondary_temperature =
                config.solar_effective_temperature_k *
                std::pow(secondary_solar, 0.45);
            const double secondary_luminosity = stellar_luminosity(
                secondary_radius, secondary_temperature, config);
            const double mean_motion =
                std::sqrt(constants.gravitational_constant_m3_kg1_s2 *
                          total_mass /
                          (binary_separation_m * binary_separation_m *
                           binary_separation_m));
            const double primary_axis =
                binary_separation_m * companion_mass_kg / total_mass;
            const double secondary_axis =
                binary_separation_m * input.primary_mass_kg / total_mass;
            const double binary_period = 2.0 * kPi / mean_motion;
            const double primary_mu =
                mean_motion * mean_motion * primary_axis * primary_axis *
                primary_axis;
            const double secondary_mu =
                mean_motion * mean_motion * secondary_axis * secondary_axis *
                secondary_axis;

            if (!finite_positive(secondary_radius) ||
                !finite_positive(secondary_temperature) ||
                !finite_positive(secondary_luminosity) ||
                !finite_positive(mean_motion) ||
                !finite_positive(binary_period) ||
                !finite_positive(primary_mu) ||
                !finite_positive(secondary_mu) ||
                !finite_positive(primary_axis) ||
                !finite_positive(secondary_axis)) {
                result.reason_codes.push_back("binary_orbit_invalid");
                result.warnings.push_back("binary_candidate_rejected");
                result.architecture = Architecture::SingleStar;
                result.outcome_code = "binary_orbit_invalid";
                binary_selected = false;
                selected_zone = {};
                selected_parent_key = primary.stable_key;
            } else {
                const std::string barycenter_key = input.stable_key + "-AB";
                barycenter.role = BodyRole::Barycenter;
                barycenter.stable_key = barycenter_key;
                barycenter.display_name = barycenter_key + " barycenter";
                barycenter.body_seed =
                    derive_seed(config.seed, input.stable_key, "barycenter",
                                config.policy_version);
                barycenter.mass_kg = total_mass;
                barycenter.warnings = {"binary_barycentric_kepler_model"};

                primary.orbit = Orbit{
                    barycenter_key,
                    primary_axis,
                    binary_eccentricity,
                    binary_inclination_deg,
                    binary_node_deg,
                    binary_periapsis_deg,
                    binary_anomaly_deg,
                    config.epoch_game_us,
                    primary_mu,
                    binary_period};
                primary.warnings.push_back("binary_barycentric_kepler_model");

                secondary.role = BodyRole::SecondaryStar;
                secondary.stable_key = input.stable_key + "-B";
                secondary.display_name = secondary.stable_key;
                secondary.body_seed =
                    derive_seed(config.seed, input.stable_key, "secondary",
                                config.policy_version);
                secondary.mass_kg = companion_mass_kg;
                secondary.radius_m = secondary_radius;
                secondary.temperature_k = secondary_temperature;
                secondary.luminosity_w = secondary_luminosity;
                secondary.spectral_class = spectral_class(secondary_temperature);
                secondary.orbit = Orbit{
                    barycenter_key,
                    secondary_axis,
                    binary_eccentricity,
                    binary_inclination_deg,
                    binary_node_deg,
                    normalize_angle(binary_periapsis_deg + 180.0),
                    binary_anomaly_deg,
                    config.epoch_game_us,
                    secondary_mu,
                    binary_period};
                secondary.warnings = {
                    "stellar_mass_radius_temperature_proxy",
                    "stellar_luminosity_derived",
                    "spectral_class_approximate",
                    "binary_barycentric_kepler_model"};

                if (result.architecture == Architecture::BinaryPType) {
                    selected_zone.host_luminosity_w =
                        primary.luminosity_w + secondary_luminosity;
                }
            }
        }
    }

    if (!binary_selected) {
        result.architecture = Architecture::SingleStar;
        selected_zone =
            single_zone(input, config, constants, primary.luminosity_w);
        selected_parent_key = primary.stable_key;
    }

    if (binary_selected &&
        result.architecture == Architecture::BinaryNoStableZone) {
        result.requested_planet_count = 0;
        result.bodies = {primary, barycenter, secondary};
    } else {
        if (selected_zone.valid) {
            const std::size_t first_planet = result.bodies.size();
            add_planets(result, input, config, constants, selected_zone);
            for (std::size_t i = first_planet; i < result.bodies.size(); ++i) {
                result.bodies[i].orbit->parent_key = selected_parent_key;
            }
        } else if (result.outcome_code.empty()) {
            result.outcome_code = binary_selected
                                      ? "binary_no_stable_zone"
                                      : "single_star_no_stable_zone";
            result.reason_codes.push_back(
                binary_selected ? "binary_no_stable_zone"
                                : "single_star_no_stable_zone");
        }
        result.bodies.insert(result.bodies.begin(), primary);
        if (binary_selected) {
            result.bodies.push_back(barycenter);
            result.bodies.push_back(secondary);
        }
    }

    std::sort(result.bodies.begin(), result.bodies.end(),
              [](const Body& lhs, const Body& rhs) {
                  return lhs.stable_key < rhs.stable_key;
              });
    if (result.outcome_code.empty()) {
        result.outcome_code =
            result.requested_planet_count == 0 ? "planet_population_zero"
                                               : "planets_generated";
    }
    result.warnings.push_back("planet_count_is_heuristic");
    result.warnings.push_back("procedural_values_are_p2");
    result.canonical_text = canonical_system(input, config, result);
    result.canonical_hash = catalog::Sha256::hex_of(result.canonical_text);
    result_out = std::move(result);
    error_out.clear();
    return true;
}

double s_type_critical_radius_ratio(double mass_fraction,
                                    double binary_eccentricity) {
    if (!std::isfinite(mass_fraction) || !std::isfinite(binary_eccentricity) ||
        mass_fraction < 0.0 || mass_fraction > 0.5 ||
        binary_eccentricity < 0.0 || binary_eccentricity >= 1.0) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const double mu = mass_fraction;
    const double e = binary_eccentricity;
    return 0.464 - 0.380 * mu - 0.631 * e + 0.586 * mu * e +
           0.150 * e * e - 0.198 * mu * e * e;
}

double p_type_critical_radius_ratio(double mass_fraction,
                                    double binary_eccentricity) {
    if (!std::isfinite(mass_fraction) || !std::isfinite(binary_eccentricity) ||
        mass_fraction < 0.0 || mass_fraction > 0.5 ||
        binary_eccentricity < 0.0 || binary_eccentricity >= 1.0) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const double mu = mass_fraction;
    const double e = binary_eccentricity;
    const double mu2 = mu * mu;
    const double e2 = e * e;
    return 1.60 + 5.10 * e - 2.22 * e2 + 4.12 * mu - 4.27 * mu * e -
           5.09 * mu2 + 4.61 * mu2 * e2;
}

std::string_view to_string(Architecture architecture) {
    switch (architecture) {
    case Architecture::SingleStar: return "single";
    case Architecture::BinarySType: return "binary_s_type";
    case Architecture::BinaryPType: return "binary_p_type";
    case Architecture::BinaryNoStableZone: return "binary_no_stable_zone";
    }
    return "unknown";
}

std::string_view to_string(BodyRole role) {
    switch (role) {
    case BodyRole::PrimaryStar: return "primary_star";
    case BodyRole::SecondaryStar: return "secondary_star";
    case BodyRole::Barycenter: return "barycenter";
    case BodyRole::Planet: return "planet";
    }
    return "unknown";
}

std::string_view to_string(PlanetClass planet_class) {
    switch (planet_class) {
    case PlanetClass::Rocky: return "rocky";
    case PlanetClass::SuperEarth: return "super_earth";
    case PlanetClass::Neptunian: return "neptunian";
    case PlanetClass::Giant: return "giant";
    }
    return "unknown";
}

} // namespace kepler::universe_generation::population
