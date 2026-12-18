#pragma once

#include "asteroids/asteroid_generation.hpp"
#include "catalog/importer.hpp"
#include "sim/kepler_propagation.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace kepler::asteroids {

// Host orbit chain is bottom-up: the host body first, then its parent, ending
// at the topmost orbiting host. The asteroid-node orbit is prepended here.
bool evaluate_node_position(const Orbit& node_orbit,
                            std::span<const sim::KeplerElements>
                                host_chain_bottom_up,
                            std::int64_t game_time_us,
                            sim::Vec3d& position_out,
                            std::string& error_out) noexcept;

// Bounded read: loads one node and at most max_hierarchy_depth host orbit
// records, never all fields/nodes in a system or universe.
bool load_node_position(catalog::ICatalogConnection& connection,
                        std::int64_t asteroid_run_id,
                        std::string_view node_key,
                        std::int64_t game_time_us,
                        sim::Vec3d& position_out,
                        std::string& error_out,
                        std::size_t max_hierarchy_depth = 1024);

} // namespace kepler::asteroids
