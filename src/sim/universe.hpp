#pragma once

// K1007-005 Phase 3: in-memory universe snapshot (approved plan §5).
//
// The universe is the server's read-only, fully loaded view of the
// astronomical catalog: systems and their celestial bodies with stable
// identifiers, relationships, physical properties, and faithful
// unknown/missing semantics. It is populated exactly once at startup by the
// universe loader and is never mutated afterwards in this assignment.
//
// Faithfulness rules (assignment R-005-08):
//   - optional values are std::optional; an absent value means SQL NULL and
//     is NEVER coerced to zero;
//   - quality columns are kept verbatim ('measured'/'estimated'/'generated'/
//     'unknown'); a value may be present with quality 'estimated' etc.;
//   - identities (internal_designation, local_designation, display_name)
//     are preserved exactly as stored.
//
// Pure header: no SDK, no database dependencies.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace kepler::sim {

struct SystemInfo final {
    std::uint64_t system_id{0};
    std::string internal_designation;
    std::optional<std::string> display_name;
    bool is_origin{false};
    std::string position_quality; // 'exact'|'measured'|'estimated'|'generated'|'unknown'
    std::optional<double> position_x_m;
    std::optional<double> position_y_m;
    std::optional<double> position_z_m;
};

// One ACTIVE orbit (`orbits`, V003), attached to the orbiting body by the
// loader (K1007-012 Phase 3). Units are the schema storage units: angles in
// degrees, distances in meters, mu in m^3/s^2, epoch in game-time
// microseconds. parent_body_id names the orbital focus; the loader validates
// the reference (loaded body), same-system membership, no self-orbit, and
// chain acyclicity before attaching. An absent orbit means the body has no
// active orbit row (zero/partial activation is a valid state — the loader
// never activates anything itself).
struct OrbitInfo final {
    std::uint64_t parent_body_id{0};
    double semi_major_axis_m{0.0};
    double eccentricity{0.0};
    double inclination_deg{0.0};
    double lon_asc_node_deg{0.0};
    double arg_periapsis_deg{0.0};
    double mean_anomaly_at_epoch_deg{0.0};
    std::int64_t epoch_game_us{0};
    double mu_m3_s2{0.0};
};

struct BodyInfo final {
    std::uint64_t body_id{0};
    std::uint64_t system_id{0};
    std::string type_key; // validated against body_types at load time
    std::optional<std::string> local_designation;
    std::optional<std::string> display_name;
    std::optional<double> mass_kg;
    std::string mass_quality;
    std::optional<double> radius_m;
    std::string radius_quality;
    std::optional<OrbitInfo> orbit; // active orbit, if one was loaded
};

struct UniverseCounts final {
    std::size_t systems{0};
    std::size_t bodies{0};
    std::size_t stars{0};
    std::size_t planets{0};
    std::size_t orbits{0}; // bodies with an active orbit attached
};

// Read-only in-memory universe with stable lookups. All indices are built by
// add_system/add_body during loading; lookups never mutate the universe.
class Universe final {
public:
    // Adds a system. Returns false when the system id or internal
    // designation is already present (the loader rejects duplicates before
    // building the universe, so this is a defensive contract).
    bool add_system(const SystemInfo& system) {
        if (system.system_id == 0 ||
            system_index_.contains(system.system_id) ||
            system_by_designation_.contains(system.internal_designation)) {
            return false;
        }
        system_index_.emplace(system.system_id, systems_.size());
        system_by_designation_.emplace(system.internal_designation,
                                       systems_.size());
        systems_.push_back(system);
        return true;
    }

    // Adds a body. Returns false when the body id is already present.
    bool add_body(const BodyInfo& body) {
        if (body.body_id == 0 || body_index_.contains(body.body_id)) {
            return false;
        }
        body_index_.emplace(body.body_id, bodies_.size());
        bodies_.push_back(body);
        return true;
    }

    // Attaches an active orbit to an already-loaded body (loader phase for
    // the `orbits` table). Returns false when the body is unknown or the
    // body already carries an orbit (defensive contract; the loader
    // rejects both before calling). Does not build indices.
    bool set_orbit(std::uint64_t body_id, const OrbitInfo& orbit) {
        const auto it = body_index_.find(body_id);
        if (it == body_index_.end() || bodies_[it->second].orbit.has_value()) {
            return false;
        }
        bodies_[it->second].orbit = orbit;
        return true;
    }

    // Builds the per-system body index after loading (pointers into the
    // stored vectors; must not be called while bodies are being added).
    void finalize() {
        bodies_by_system_.clear();
        for (const BodyInfo& body : bodies_) {
            bodies_by_system_[body.system_id].push_back(&body);
        }
    }

    [[nodiscard]] const std::vector<SystemInfo>& systems() const noexcept {
        return systems_;
    }
    [[nodiscard]] const std::vector<BodyInfo>& bodies() const noexcept {
        return bodies_;
    }

    [[nodiscard]] const SystemInfo* find_system(std::uint64_t system_id) const noexcept {
        if (const auto it = system_index_.find(system_id); it != system_index_.end()) {
            return &systems_[it->second];
        }
        return nullptr;
    }

    [[nodiscard]] const SystemInfo* find_system_by_designation(
        std::string_view designation) const noexcept {
        if (const auto it = system_by_designation_.find(std::string(designation));
            it != system_by_designation_.end()) {
            return &systems_[it->second];
        }
        return nullptr;
    }

    [[nodiscard]] const BodyInfo* find_body(std::uint64_t body_id) const noexcept {
        if (const auto it = body_index_.find(body_id); it != body_index_.end()) {
            return &bodies_[it->second];
        }
        return nullptr;
    }

    // All bodies of one system in ascending body_id order (the loader inserts
    // in that order, so stored order is already ascending). Valid after
    // finalize().
    [[nodiscard]] const std::vector<const BodyInfo*>& bodies_of_system(
        std::uint64_t system_id) const noexcept {
        static const std::vector<const BodyInfo*> kEmpty;
        if (const auto it = bodies_by_system_.find(system_id);
            it != bodies_by_system_.end()) {
            return it->second;
        }
        return kEmpty;
    }

    // Bodies whose display_name equals the given name (display names are not
    // unique in the schema; callers must handle multiple results).
    [[nodiscard]] std::vector<const BodyInfo*> find_bodies_by_display_name(
        std::string_view display_name) const {
        std::vector<const BodyInfo*> result;
        for (const BodyInfo& body : bodies_) {
            if (body.display_name.has_value() && *body.display_name == display_name) {
                result.push_back(&body);
            }
        }
        return result;
    }

    [[nodiscard]] UniverseCounts counts() const noexcept {
        UniverseCounts result;
        result.systems = systems_.size();
        result.bodies = bodies_.size();
        for (const BodyInfo& body : bodies_) {
            if (body.type_key == "star") {
                ++result.stars;
            } else if (body.type_key == "planet") {
                ++result.planets;
            }
            if (body.orbit.has_value()) {
                ++result.orbits;
            }
        }
        return result;
    }

    [[nodiscard]] bool empty() const noexcept {
        return systems_.empty() && bodies_.empty();
    }

private:
    std::vector<SystemInfo> systems_;
    std::vector<BodyInfo> bodies_;
    std::unordered_map<std::uint64_t, std::size_t> system_index_;
    std::unordered_map<std::string, std::size_t> system_by_designation_;
    std::unordered_map<std::uint64_t, std::size_t> body_index_;
    std::unordered_map<std::uint64_t, std::vector<const BodyInfo*>> bodies_by_system_;
};

} // namespace kepler::sim
