#pragma once

#include "catalog/importer.hpp"
#include "universe_generation/population.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace kepler::universe_generation::population {

struct ApplyRequest final {
    Config policy;
    std::uint64_t target_system_count{0}; // zero means V010 requested target
    std::size_t batch_size{64};
    bool apply_authorized{false};
    std::string approved_batch_hash;
    std::size_t fault_after_commits{0}; // deterministic acceptance hook
};

struct ApplyReport final {
    bool preview_only{true};
    bool committed{false};
    bool idempotent{false};
    std::uint64_t first_ordinal{0};
    std::uint64_t last_ordinal{0};
    std::uint64_t completed_through{101};
    std::uint64_t requested_target{101};
    std::size_t systems_evaluated{0};
    std::size_t bodies_created{0};
    std::size_t orbits_created{0};
    std::size_t batches_committed{0};
    std::size_t peak_batch_systems{0};
    std::string config_identity;
    std::string batch_hash;
    std::string error;
};

// Reads V010 mappings and injected physical constants, computes one bounded
// canonical batch, and either returns a read-only preview or applies it only
// when the explicit approval hash matches. The connection is caller-owned.
ApplyReport apply_population(catalog::ICatalogConnection& connection,
                             const ApplyRequest& request);

} // namespace kepler::universe_generation::population
