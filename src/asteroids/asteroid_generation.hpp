#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace kepler::asteroids {

inline constexpr const char* kGeneratorKey = "asteroid-field-populate";
inline constexpr const char* kAlgorithmVersion = "1.0.0";
inline constexpr const char* kPolicyVersion = "k1007-asteroid-fields-v1";
inline constexpr std::size_t kMaximumFieldsPerSystem = 15;
inline constexpr std::size_t kMinimumNodesPerField = 10;
inline constexpr std::size_t kMaximumNodesPerField = 50;

enum class HostMode { SingleStar, BinarySType, BinaryPType };

struct Config final {
    std::uint64_t seed{0x4b313030372d4153ULL};
    std::string policy_version{kPolicyVersion};
    std::size_t maximum_fields{kMaximumFieldsPerSystem};
    std::size_t candidate_attempts{32};
    std::size_t minimum_nodes{kMinimumNodesPerField};
    std::size_t maximum_nodes{kMaximumNodesPerField};
    std::size_t maximum_pockets{8};
    double single_inner_floor_au{0.10};
    double single_outer_limit_au{50.0};
    double circumbinary_outer_limit_au{100.0};
    double s_type_stability_margin{0.70};
    double p_type_stability_margin{1.50};
    double planet_clearance_fraction{0.20};
    double field_clearance_fraction{0.10};
    double minimum_width_fraction{0.02};
    double maximum_width_fraction{0.10};
    double maximum_eccentricity{0.20};
    double maximum_inclination_deg{15.0};
    double maximum_node_quantity_kg{1.0e9};
    double binary_mass_tolerance{1.0e-6};
    std::array<double, 16> field_count_probabilities{
        0.30, 0.28, 0.18, 0.10, 0.06, 0.035, 0.02, 0.01,
        0.005, 0.003, 0.002, 0.001, 0.001, 0.001, 0.001, 0.001};

    bool validate(std::string& error_out) const;
    std::string canonical_text() const;
};

struct Constants final {
    double gravitational_constant_m3_kg_s2{0};
    double astronomical_unit_m{0};
    double solar_mass_kg{0};
    bool validate(std::string& error_out) const;
    std::string canonical_text() const;
};

struct Orbit final {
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

struct HostInput final {
    std::string stable_key;
    double mass_kg{0};
    double radius_m{0};
    // Bounds are conservative stable-zone limits for this specific host.
    // For single/S-type hosts, outer_zone_m is the stable outer edge; for
    // P-type hosts, inner_zone_m is the stable inner edge.
    double inner_zone_m{0};
    double outer_zone_m{0};
};

struct PlanetOrbitInput final {
    std::string stable_key;
    std::string host_key;
    double semi_major_axis_m{0};
    double eccentricity{0};
};

struct SystemInput final {
    std::string stable_key;
    std::string source_identity;
    std::string forced_reason_code;
    HostMode host_mode{HostMode::SingleStar};
    std::vector<HostInput> hosts;
    std::vector<PlanetOrbitInput> planet_orbits;
    double binary_separation_m{0};
    double binary_eccentricity{0};
    double binary_mass_fraction{0};
    double binary_primary_mass_kg{0};
    double binary_secondary_mass_kg{0};
};

enum class ResourceKind {
    Silicate,
    MetallicIronNickel,
    Carbonaceous,
    WaterIce,
    RareMetalTrace,
};

struct Node final {
    std::string stable_key;
    std::string pocket_key;
    std::uint64_t seed{0};
    ResourceKind resource{ResourceKind::Silicate};
    double initial_quantity_kg{0};
    double radial_fraction{0};
    double angular_offset_deg{0};
    Orbit orbit;
    std::string canonical_text;
    std::string canonical_hash;
};

struct Pocket final {
    std::string stable_key;
    std::uint64_t seed{0};
    ResourceKind resource{ResourceKind::Silicate};
    double inner_axis_m{0};
    double outer_axis_m{0};
    double center_mean_anomaly_deg{0};
    double angular_extent_deg{0};
    double abundance_factor{0};
    std::vector<Node> nodes;
    std::string canonical_text;
    std::string canonical_hash;
};

struct Field final {
    std::string stable_key;
    std::string host_key;
    std::uint64_t seed{0};
    HostMode host_mode{HostMode::SingleStar};
    Orbit orbit;
    double width_fraction{0};
    double angular_extent_deg{0};
    std::vector<Pocket> pockets;
    std::string canonical_text;
    std::string canonical_hash;
};

struct SystemResult final {
    std::string stable_key;
    std::string source_input_hash;
    std::string outcome_code;
    std::string reason_code;
    std::size_t requested_field_count{0};
    std::size_t rejected_field_count{0};
    std::vector<std::string> decision_records;
    std::vector<Field> fields;
    std::string canonical_text;
    std::string canonical_hash;
};

// Pure deterministic P2 generator. A valid but unsupported system returns a
// successful, reason-coded terminal outcome; false indicates malformed
// configuration/constants or duplicate/invalid stable identities.
bool generate_system(const SystemInput& input, const Config& config,
                     const Constants& constants, SystemResult& result_out,
                     std::string& error_out);

std::string_view to_string(HostMode mode);
std::string_view to_string(ResourceKind resource);

} // namespace kepler::asteroids
