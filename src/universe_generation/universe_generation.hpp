#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace kepler::universe_generation {

inline constexpr std::uint64_t kDefaultTargetSystemCount = 101;
inline constexpr std::uint64_t kMaximumTargetSystemCount = 1'000'000;
inline constexpr std::size_t kDefaultBatchSize = 64;
inline constexpr std::uint64_t kDefaultSeed = 0x4b313030372d3031ULL;
inline constexpr const char* kGeneratorKey = "universe-expand";
inline constexpr const char* kGeneratorVersion = "1.0.0";
inline constexpr const char* kPolicyVersion = "k1007-universe-v1";

struct Config final {
    std::uint64_t target_system_count{kDefaultTargetSystemCount};
    std::size_t batch_size{kDefaultBatchSize};
    std::uint64_t seed{kDefaultSeed};
    std::string policy_version{kPolicyVersion};
    std::size_t fault_after_batches{0}; // deterministic integration-test hook

    bool validate(std::string& error_out) const;
    std::string identity() const;
};

struct SystemDefinition final {
    std::uint64_t ordinal{0};
    std::string stable_key;
    std::string star_designation;
    std::uint64_t system_seed{0};
    double star_mass_kg{0.0};
    double star_radius_m{0.0};
    double star_temperature_k{0.0};
    std::string canonical_text;
    std::string canonical_hash;
};

SystemDefinition generate_system(std::uint64_t ordinal, const Config& config);
std::vector<SystemDefinition> generate_batch(std::uint64_t first_ordinal,
                                             std::uint64_t last_ordinal,
                                             const Config& config);
std::string batch_hash(const std::vector<SystemDefinition>& systems);

} // namespace kepler::universe_generation
