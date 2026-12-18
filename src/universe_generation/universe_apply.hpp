#pragma once

#include "catalog/importer.hpp"
#include "universe_generation/universe_generation.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace kepler::universe_generation {

struct ApplyReport final {
    std::uint64_t initial_count{0};
    std::uint64_t final_count{0};
    std::size_t batches_committed{0};
    std::size_t systems_written{0};
    std::size_t peak_batch_systems{0};
    bool idempotent{false};
};

// Expands an already reconstructed 101-system observed baseline. Each batch
// and its durable checkpoint commit in one transaction. Re-entry resumes at
// completed_through + 1. Existing rows are verified by the ledger and never
// regenerated or overwritten.
bool apply_expansion(catalog::ICatalogConnection& connection,
                     const Config& config, ApplyReport& report_out,
                     std::string& error_out);

} // namespace kepler::universe_generation
