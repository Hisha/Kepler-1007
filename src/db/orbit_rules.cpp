// K1007-003 Phase B: orbital hierarchy rules implementation (plan §6.1).
// Pure and deterministic; no database access.

#include "db/orbit_rules.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace kepler::db::orbit_rules {
namespace {

bool allowed_parent_type(std::string_view body_type,
                         std::string_view parent_type) {
    if (body_type == "star") {
        return parent_type == "barycenter";
    }
    if (body_type == "planet") {
        return parent_type == "star" || parent_type == "barycenter";
    }
    if (body_type == "moon") {
        return parent_type == "planet" || parent_type == "barycenter";
    }
    if (body_type == "asteroid_field") {
        return parent_type == "star" || parent_type == "barycenter";
    }
    if (body_type == "barycenter") {
        return false; // R1: barycenters never have an orbit.
    }
    return false;
}

bool is_root_type(std::string_view body_type) {
    return body_type == "star" || body_type == "barycenter";
}

void add_violation(std::vector<Violation>& out, ViolationCode code,
                   std::string detail) {
    out.push_back(Violation{code, std::move(detail)});
}

} // namespace

bool is_known_body_type(std::string_view type_key) {
    return type_key == "star" || type_key == "planet" ||
           type_key == "moon" || type_key == "barycenter" ||
           type_key == "asteroid_field";
}

bool parent_type_allowed(std::string_view body_type,
                         std::string_view parent_type) {
    return allowed_parent_type(body_type, parent_type);
}

bool is_root_body_type(std::string_view body_type) {
    return is_root_type(body_type);
}

double canonicalize_angle_deg(double degrees) {
    if (!std::isfinite(degrees)) {
        return degrees;
    }
    double result = std::fmod(degrees, 360.0);
    if (result < 0.0) {
        result += 360.0;
    }
    return result;
}

bool validate_orbit_elements(const OrbitView& orbit,
                             std::vector<Violation>& out_violations) {
    const auto reject = [&](ViolationCode code, std::string detail) {
        add_violation(out_violations, code, std::move(detail));
    };
    const std::string tag = "body " + std::to_string(orbit.body_id) + ": ";

    if (!(orbit.semi_major_axis_m > 0.0) ||
        !std::isfinite(orbit.semi_major_axis_m)) {
        reject(ViolationCode::InvalidElementRange,
               tag + "semi-major axis must be finite and > 0");
    }
    if (!(orbit.eccentricity >= 0.0) || !(orbit.eccentricity < 1.0) ||
        !std::isfinite(orbit.eccentricity)) {
        reject(ViolationCode::InvalidElementRange,
               tag + "eccentricity must be finite and in [0, 1)");
    }
    if (!(orbit.inclination_deg >= 0.0) || !(orbit.inclination_deg <= 180.0) ||
        !std::isfinite(orbit.inclination_deg)) {
        reject(ViolationCode::InvalidElementRange,
               tag + "inclination must be finite and in [0, 180]");
    }
    const auto check_angle = [&](double value, const char* label) {
        if (!(value >= 0.0) || !(value < 360.0) || !std::isfinite(value)) {
            reject(ViolationCode::InvalidElementRange,
                   std::string(tag) + label +
                       " must be finite and in [0, 360)");
        }
    };
    check_angle(orbit.lon_asc_node_deg, "longitude of ascending node");
    check_angle(orbit.arg_periapsis_deg, "argument of periapsis");
    check_angle(orbit.mean_anomaly_at_epoch_deg, "mean anomaly at epoch");
    if (orbit.epoch_game_us < 0) {
        reject(ViolationCode::InvalidElementRange,
               tag + "epoch_game_us must be >= 0");
    }
    if (!(orbit.mu_m3_s2 > 0.0) || !std::isfinite(orbit.mu_m3_s2)) {
        reject(ViolationCode::InvalidElementRange,
               tag + "mu must be finite and > 0");
    }
    return out_violations.empty();
}

std::vector<Violation> validate_hierarchy(
    const std::unordered_map<std::uint64_t, BodyView>& bodies,
    const std::vector<OrbitView>& orbits,
    const Limits& limits) {
    std::vector<Violation> violations;

    // Build parent map and detect duplicate orbits.
    std::unordered_map<std::uint64_t, const OrbitView*> orbit_by_body;
    for (const OrbitView& orbit : orbits) {
        const auto [it, inserted] =
            orbit_by_body.emplace(orbit.body_id, &orbit);
        if (!inserted) {
            add_violation(violations, ViolationCode::DuplicateOrbit,
                          "body " + std::to_string(orbit.body_id) +
                              " has more than one orbit");
        }
    }

    // Per-body structural checks.
    for (const auto& [body_id, body] : bodies) {
        if (!is_known_body_type(body.type_key)) {
            add_violation(violations, ViolationCode::UnknownBodyType,
                          "body " + std::to_string(body.body_id) +
                              " has unknown type '" + body.type_key + "'");
            continue;
        }
        const auto orbit_it = orbit_by_body.find(body.body_id);
        if (orbit_it == orbit_by_body.end()) {
            if (!is_root_type(body.type_key)) {
                add_violation(violations, ViolationCode::NonRootWithoutOrbit,
                              "body " + std::to_string(body.body_id) + " (" +
                                  body.type_key +
                                  ") has no orbit but is not a root type");
            }
            continue;
        }
        const OrbitView& orbit = *orbit_it->second;

        // Element ranges apply to every stored orbit.
        std::vector<Violation> element_violations;
        if (!validate_orbit_elements(orbit, element_violations)) {
            for (Violation& v : element_violations) {
                add_violation(violations, v.code, std::move(v.detail));
            }
        }

        if (body.type_key == "barycenter") {
            add_violation(violations, ViolationCode::OrbitOnBarycenter,
                          "body " + std::to_string(body.body_id) +
                              " (barycenter) must not have an orbit");
            continue;
        }
        const auto parent_it = bodies.find(orbit.parent_body_id);
        if (parent_it == bodies.end()) {
            add_violation(violations, ViolationCode::UnknownBodyType,
                          "body " + std::to_string(body.body_id) +
                              " parent " +
                              std::to_string(orbit.parent_body_id) +
                              " does not exist in the system view");
            continue;
        }
        if (parent_it->second.system_id != body.system_id) {
            add_violation(violations, ViolationCode::CrossSystemParent,
                          "body " + std::to_string(body.body_id) + " (system " +
                              std::to_string(body.system_id) + ") has parent " +
                              std::to_string(orbit.parent_body_id) +
                              " in system " +
                              std::to_string(parent_it->second.system_id));
            continue;
        }
        if (!allowed_parent_type(body.type_key, parent_it->second.type_key)) {
            add_violation(violations, ViolationCode::DisallowedParentType,
                          "body " + std::to_string(body.body_id) + " (" +
                              body.type_key + ") may not orbit " +
                              parent_it->second.type_key);
        }
    }

    // Cycle detection (R4): walk parent chains with a step cap.
    for (const auto& [body_id, body] : bodies) {
        std::unordered_set<std::uint64_t> visited;
        std::uint64_t cursor = body_id;
        while (true) {
            if (!visited.insert(cursor).second) {
                add_violation(violations, ViolationCode::CycleDetected,
                              "parent chain from body " +
                                  std::to_string(body_id) + " forms a cycle");
                break;
            }
            const auto orbit_it = orbit_by_body.find(cursor);
            if (orbit_it == orbit_by_body.end()) {
                break; // Reached a root (or orbitless body): chain terminates.
            }
            cursor = orbit_it->second->parent_body_id;
            if (visited.size() > bodies.size() + 1) {
                add_violation(violations, ViolationCode::CycleDetected,
                              "parent chain from body " +
                                  std::to_string(body_id) + " exceeded bound");
                break;
            }
        }
    }

    // Count limits per system (R5).
    std::unordered_map<std::uint64_t, std::size_t> planet_counts;
    std::unordered_map<std::uint64_t, std::size_t> moon_counts;
    std::unordered_map<std::uint64_t, std::size_t> field_counts;
    for (const auto& [body_id, body] : bodies) {
        if (body.type_key == "planet") {
            planet_counts[body.system_id]++;
        } else if (body.type_key == "moon") {
            moon_counts[body.system_id]++;
        } else if (body.type_key == "asteroid_field") {
            field_counts[body.system_id]++;
        }
    }
    const auto check_counts =
        [&](const std::unordered_map<std::uint64_t, std::size_t>& counts,
            std::size_t max_count, const char* label,
            ViolationCode code) {
            for (const auto& [system_id, count] : counts) {
                if (count > max_count) {
                    add_violation(violations, code,
                                  "system " + std::to_string(system_id) +
                                      " has " + std::to_string(count) + " " +
                                      label + " (limit " +
                                      std::to_string(max_count) + ")");
                }
            }
        };
    check_counts(planet_counts, limits.max_planets, "planets",
                 ViolationCode::PlanetCountExceeded);
    check_counts(moon_counts, limits.max_moons, "moons",
                 ViolationCode::MoonCountExceeded);
    check_counts(field_counts, limits.max_asteroid_fields, "asteroid fields",
                 ViolationCode::AsteroidFieldCountExceeded);

    return violations;
}

} // namespace kepler::db::orbit_rules
