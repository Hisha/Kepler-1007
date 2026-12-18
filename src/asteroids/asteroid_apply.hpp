#pragma once

#include "asteroids/asteroid_generation.hpp"
#include "catalog/importer.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace kepler::asteroids {

struct ApplyRequest final {
    Config policy;
    std::uint64_t target_system_count{0};
    std::size_t batch_size{64};
    bool apply_authorized{false};
    std::string approved_batch_hash;
    std::size_t fault_after_writes{0};
};

struct ApplyReport final {
    bool committed{false};
    bool idempotent{false};
    bool commit_outcome_unknown{false};
    std::uint64_t requested_target{0};
    std::uint64_t completed_through{0};
    std::uint64_t first_ordinal{0};
    std::uint64_t last_ordinal{0};
    std::size_t systems_evaluated{0};
    std::size_t fields_created{0};
    std::size_t pockets_created{0};
    std::size_t nodes_created{0};
    std::size_t zero_or_deferred{0};
    std::string config_identity;
    std::string source_identity;
    std::string batch_hash;
    std::string error;
};

ApplyReport apply_asteroid_batch(catalog::ICatalogConnection& connection,
                                 const ApplyRequest& request);

} // namespace kepler::asteroids
