#pragma once

#include "catalog/importer.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace kepler::asteroids {

inline constexpr const char* kRuntimePolicyVersion = "fixed-cooldown-v1";

struct DepletionResult final {
    bool depleted{false};
    double available_quantity_kg{0.0};
    std::uint64_t version{0};
    std::int64_t next_respawn_game_us{0};
};

struct RespawnResult final {
    std::size_t nodes_respawned{0};
    std::vector<std::string> stable_keys;
};

class MiningStateService final {
public:
    explicit MiningStateService(catalog::ICatalogConnection& connection)
        : connection_(connection) {}

    // Amount must be finite and positive. The operation serializes on the
    // selected runtime row and never modifies immutable asteroid definitions.
    bool deplete(std::int64_t asteroid_run_id, std::string_view node_key,
                 double amount_kg, std::int64_t game_time_us,
                 DepletionResult& result_out, std::string& error_out);

    // Restores due depleted nodes to immutable initial capacity. A caller
    // supplies simulation game time; this method never uses wall clock.
    bool respawn_due(std::int64_t asteroid_run_id,
                     std::int64_t game_time_us, std::size_t limit,
                     RespawnResult& result_out, std::string& error_out);

private:
    catalog::ICatalogConnection& connection_;
};

} // namespace kepler::asteroids
