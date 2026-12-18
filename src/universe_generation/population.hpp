#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kepler::universe_generation::population {

struct GenerationConstants;

inline constexpr const char* kGeneratorKey = "synthetic-populate";
inline constexpr const char* kAlgorithmVersion = "1.0.0";
inline constexpr const char* kPolicyVersion = "k1007-stellar-planets-v1";
inline constexpr std::size_t kMaximumPlanetsPerSystem = 15;

struct Config final {
    std::uint64_t seed{0x4b313030372d3032ULL};
    std::string policy_version{kPolicyVersion};
    double binary_fraction{0.15};
    double minimum_stellar_mass_solar{0.08};
    double minimum_mass_ratio{0.20};
    double maximum_mass_ratio{0.80};
    double minimum_binary_separation_au{0.05};
    double maximum_binary_separation_au{20.0};
    double maximum_binary_eccentricity{0.35};
    double single_inner_floor_au{0.03};
    double single_outer_limit_au{10.0};
    double binary_outer_limit_au{20.0};
    double s_type_stability_margin{0.70};
    double p_type_stability_margin{1.50};
    double minimum_mutual_hill_clearance{10.0};
    std::size_t maximum_planets{kMaximumPlanetsPerSystem};
    std::size_t candidate_attempts{16};
    std::int64_t epoch_game_us{0};
    double stefan_boltzmann_w_m2_k4{5.670374419e-8};
    double solar_effective_temperature_k{5772.0};
    double bond_albedo{0.30};
    double single_count_intercept{0.6};
    double count_real_estate_coefficient{1.25};
    double count_host_mass_coefficient{0.4};
    double poisson_mean_min{0.25};
    double poisson_mean_max{10.0};

    bool validate(std::string& error_out) const;
    std::string canonical_text() const;
    std::string identity(const GenerationConstants& constants) const;
};

struct GenerationConstants final {
    double gravitational_constant_m3_kg1_s2{0};
    double solar_mass_kg{0};
    double solar_radius_m{0};
    double earth_mass_kg{0};
    double astronomical_unit_m{0};
    double solar_luminosity_w{0};

    bool validate(std::string& error_out) const;
    std::string canonical_text() const;
};

enum class Architecture {
    SingleStar,
    BinarySType,
    BinaryPType,
    BinaryNoStableZone,
};

enum class BodyRole {
    PrimaryStar,
    SecondaryStar,
    Barycenter,
    Planet,
};

enum class PlanetClass {
    Rocky,
    SuperEarth,
    Neptunian,
    Giant,
};

struct Orbit final {
    std::string parent_key;
    double semi_major_axis_m{0};
    double eccentricity{0};
    double inclination_deg{0};
    double longitude_ascending_node_deg{0};
    double argument_periapsis_deg{0};
    double mean_anomaly_at_epoch_deg{0};
    std::int64_t epoch_game_us{0};
    double mu_m3_s2{0};
    double period_seconds{0};
};

struct Body final {
    BodyRole role{BodyRole::Planet};
    std::string confidence_tier{"P2"};
    std::string stable_key;
    std::string display_name;
    std::uint64_t body_seed{0};
    double mass_kg{0};
    double radius_m{0};
    double temperature_k{0};
    double luminosity_w{0};
    std::string spectral_class;
    PlanetClass planet_class{PlanetClass::Rocky};
    double assumed_density_kg_m3{0};
    std::optional<double> equilibrium_temperature_k;
    std::optional<Orbit> orbit;
    std::vector<std::string> warnings;
};

struct SystemInput final {
    std::uint64_t ordinal{0};
    std::string stable_key;
    std::string v1_canonical_hash;
    double primary_mass_kg{0};
    double primary_radius_m{0};
    double primary_temperature_k{0};
};

struct SystemPopulation final {
    std::uint64_t ordinal{0};
    std::string stable_key;
    std::uint64_t system_seed{0};
    std::string config_identity;
    Architecture architecture{Architecture::SingleStar};
    std::size_t requested_planet_count{0};
    std::string outcome_code;
    std::vector<Body> bodies;
    std::vector<std::string> reason_codes;
    std::vector<std::string> warnings;
    std::string canonical_text;
    std::string canonical_hash;
};

bool generate_system_population(const SystemInput& input, const Config& config,
                                const GenerationConstants& constants,
                                SystemPopulation& result_out,
                                std::string& error_out);

double s_type_critical_radius_ratio(double mass_fraction,
                                    double binary_eccentricity);
double p_type_critical_radius_ratio(double mass_fraction,
                                    double binary_eccentricity);

std::string_view to_string(Architecture architecture);
std::string_view to_string(BodyRole role);
std::string_view to_string(PlanetClass planet_class);

} // namespace kepler::universe_generation::population
