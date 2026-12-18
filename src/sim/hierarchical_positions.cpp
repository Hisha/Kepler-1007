// K1007-013 Phase 3: hierarchical position composition implementation.
// See hierarchical_positions.hpp for the contract.

#include "sim/hierarchical_positions.hpp"

#include <unordered_set>

namespace kepler::sim {
namespace {

// OrbitInfo (attached by the loader) carries exactly the KeplerElements
// fields plus parent_body_id; the mapping is field-identical.
KeplerElements elements_of(const OrbitInfo& orbit) noexcept {
    KeplerElements elements;
    elements.semi_major_axis_m = orbit.semi_major_axis_m;
    elements.eccentricity = orbit.eccentricity;
    elements.inclination_deg = orbit.inclination_deg;
    elements.lon_asc_node_deg = orbit.lon_asc_node_deg;
    elements.arg_periapsis_deg = orbit.arg_periapsis_deg;
    elements.mean_anomaly_at_epoch_deg = orbit.mean_anomaly_at_epoch_deg;
    elements.epoch_game_us = orbit.epoch_game_us;
    elements.mu_m3_s2 = orbit.mu_m3_s2;
    return elements;
}

} // namespace

bool build_orbit_chain(const Universe& universe, std::uint64_t body_id,
                       std::vector<KeplerElements>& chain_out,
                       std::uint64_t& anchor_body_id_out,
                       std::string& error_out) noexcept {
    const BodyInfo* body = universe.find_body(body_id);
    if (body == nullptr) {
        error_out = "body " + std::to_string(body_id) +
                    " is not loaded in the universe";
        return false;
    }
    if (!body->orbit.has_value()) {
        error_out = "body " + std::to_string(body_id) +
                    " has no active orbit; the system frame position of an "
                    "unorbiting body is its own (absent) position";
        return false;
    }

    std::vector<KeplerElements> chain;
    std::unordered_set<std::uint64_t> visited;
    const std::uint64_t origin_system = body->system_id;

    // Walk upward: the body itself first, then each orbital focus that has
    // its own orbit row. The walk stops at the first focus WITHOUT an orbit
    // row — that body is the anchor (normally the system's star; for a
    // deferred parent, the deferred planet). The loader rejects cycles and
    // cross-system parents before attaching orbits, so this walk cannot loop
    // on a loaded universe; the guards below are defensive fail-closed
    // contracts for hand-constructed universes.
    const BodyInfo* cursor = body;
    while (true) {
        if (!cursor->orbit.has_value()) {
            // Only reachable for the starting body (guarded above); kept for
            // structural clarity.
            error_out = "body " + std::to_string(cursor->body_id) +
                        " has no active orbit";
            return false;
        }
        if (visited.contains(cursor->body_id)) {
            error_out = "orbit parent chain cycle at body " +
                        std::to_string(cursor->body_id);
            return false;
        }
        visited.insert(cursor->body_id);
        chain.push_back(elements_of(*cursor->orbit));
        if (chain.size() > kMaxOrbitChainDepth) {
            error_out = "orbit parent chain exceeds depth cap " +
                        std::to_string(kMaxOrbitChainDepth) + " at body " +
                        std::to_string(cursor->body_id);
            return false;
        }
        const std::uint64_t parent_id = cursor->orbit->parent_body_id;
        const BodyInfo* parent = universe.find_body(parent_id);
        if (parent == nullptr) {
            error_out = "orbit of body " + std::to_string(cursor->body_id) +
                        " references parent body " + std::to_string(parent_id) +
                        " which is not loaded";
            return false;
        }
        if (parent->system_id != origin_system) {
            error_out = "orbit chain of body " + std::to_string(body_id) +
                        " crosses systems at body " +
                        std::to_string(cursor->body_id) + " (parent " +
                        std::to_string(parent_id) + " is in system " +
                        std::to_string(parent->system_id) + ", expected " +
                        std::to_string(origin_system) + ")";
            return false;
        }
        if (!parent->orbit.has_value()) {
            // The parent is the chain's anchor: it IS the topmost link's
            // orbital focus and has no orbit row of its own.
            anchor_body_id_out = parent->body_id;
            chain_out = std::move(chain);
            return true;
        }
        cursor = parent;
    }
}

bool absolute_body_position(const Universe& universe, std::uint64_t body_id,
                            std::int64_t game_time_us, Vec3d& position_out,
                            std::string& error_out) noexcept {
    std::vector<KeplerElements> chain;
    std::uint64_t anchor_body_id = 0;
    if (!build_orbit_chain(universe, body_id, chain, anchor_body_id,
                           error_out)) {
        return false;
    }

    // System-frame positions require a physical star or the system
    // barycenter as the chain anchor. Both are valid roots at the system
    // origin: a binary's components orbit the barycenter, while S-type
    // planets may chain through one component. Any other anchor (for example
    // a deferred planet) has no defined system-frame meaning.
    const BodyInfo* anchor = universe.find_body(anchor_body_id);
    if (anchor == nullptr ||
        (anchor->type_key != "star" && anchor->type_key != "barycenter")) {
        error_out = "orbit chain of body " + std::to_string(body_id) +
                    " is anchored at body " + std::to_string(anchor_body_id) +
                    " (type '" + (anchor != nullptr ? anchor->type_key
                                                    : std::string("<not loaded>")) +
                    "'); only a star or barycenter root defines the system "
                    "frame (a deferred parent has no absolute position)";
        return false;
    }

    return hierarchical_position(chain, game_time_us, position_out,
                                 error_out);
}

} // namespace kepler::sim
