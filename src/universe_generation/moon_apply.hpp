#pragma once

#include "moons/config.hpp"

#include "catalog/importer.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace kepler::universe_generation::population {

struct MoonApplyRequest final {
    moons::MoonConfig policy = [] {
        moons::MoonConfig config;
        config.generator_key = "synthetic-moon-populate";
        config.algorithm_version = "1.0.0";
        config.policy_version = "k1007-synthetic-moons-v1";
        config.seed = 0x4b313030372d4d31ULL;
        return config;
    }();
    std::uint64_t target_system_count{0}; // zero means V2 completion target
    std::size_t batch_size{64};
    bool apply_authorized{false};
    std::string approved_batch_hash;
};

struct MoonApplyReport final {
    bool preview_only{true};
    bool committed{false};
    bool idempotent{false};
    std::uint64_t first_ordinal{0};
    std::uint64_t last_ordinal{0};
    std::uint64_t completed_through{101};
    std::uint64_t requested_target{101};
    std::size_t systems_evaluated{0};
    std::size_t planets_evaluated{0};
    std::size_t outcomes_zero_or_skipped{0};
    std::size_t moons_created{0};
    std::size_t orbits_created{0};
    std::string config_identity;
    std::string batch_hash;
    std::string error;
};

// One bounded, resumable V2 generated-moon batch. Pure moon computation is
// delegated to the K1007-013 moon generator; this layer only maps/persists.
MoonApplyReport apply_generated_moons(catalog::ICatalogConnection& connection,
                                     const MoonApplyRequest& request);

} // namespace kepler::universe_generation::population
