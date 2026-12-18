// K1007-005 Phase 3: universe loader implementation.
// See universe_loader.hpp for the contract.

#include "server/universe_loader.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace kepler::server {
namespace {

// The five seeded body types (V002). A body whose type_key is not among
// them fails closed (the schema FK makes this impossible in a valid
// database; the check protects against loader/schema drift).
bool known_type_key(const std::string& type_key) {
    static const std::unordered_set<std::string> kKnown = {
        "star", "planet", "moon", "barycenter", "asteroid_field"};
    return kKnown.contains(type_key);
}

bool known_position_quality(const std::string& quality) {
    static const std::unordered_set<std::string> kKnown = {
        "exact", "measured", "estimated", "generated", "unknown"};
    return kKnown.contains(quality);
}

bool known_body_quality(const std::string& quality) {
    static const std::unordered_set<std::string> kKnown = {
        "measured", "estimated", "generated", "unknown"};
    return kKnown.contains(quality);
}

// Reads an optional DOUBLE column: SQL NULL stays absent; any non-NULL value
// must be a readable finite number (fail closed otherwise).
bool optional_double(const QueryValue& value, double& out, std::string& error) {
    if (value.is_null()) {
        return true; // out remains unset: caller keeps std::nullopt
    }
    if (!query_value_as_double(value, out)) {
        error = "value is not a readable number";
        return false;
    }
    return true;
}

bool optional_text(const QueryValue& value, std::string& out, std::string& error) {
    if (value.is_null()) {
        return true;
    }
    if (!query_value_as_text(value, out)) {
        error = "value is not readable text";
        return false;
    }
    return true;
}

} // namespace

UniverseLoadReport load_universe(IQuerySource& source,
                                 sim::Universe& universe,
                                 UniverseLoadOptions options) noexcept {
    UniverseLoadReport report;
    if (options.max_systems.has_value() && *options.max_systems == 0) {
        report.error = "universe load: max_systems must be at least 1";
        return report;
    }
    std::uint64_t loaded_max_system_id = 0;

    // Body types first: validates type_keys of every body row below.
    std::vector<QueryRow> type_rows;
    if (!source.query("SELECT type_key FROM body_types ORDER BY type_key",
                      type_rows, report.error)) {
        report.error = "universe load: body_types query failed: " + report.error;
        return report;
    }
    if (type_rows.empty()) {
        report.error = "universe load: body_types is empty; seeds are missing";
        return report;
    }
    for (const QueryRow& row : type_rows) {
        if (row.size() != 1) {
            report.error = "universe load: body_types row has an unexpected shape";
            return report;
        }
        std::string type_key;
        if (!query_value_as_text(row[0], type_key) || type_key.empty()) {
            report.error = "universe load: body_types row is not readable";
            return report;
        }
    }

    // Systems (ordered by primary key: deterministic load order).
    {
        std::vector<QueryRow> rows;
        std::string sql = "SELECT system_id, internal_designation, display_name, "
                          "is_origin, position_quality, position_x_m, "
                          "position_y_m, position_z_m "
                          "FROM systems ORDER BY system_id";
        if (options.max_systems.has_value()) {
            sql += " LIMIT " + std::to_string(*options.max_systems);
        }
        if (!source.query(sql,
                          rows, report.error)) {
            report.error = "universe load: systems query failed: " + report.error;
            return report;
        }
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const QueryRow& row = rows[i];
            if (row.size() != 8) {
                report.error = "universe load: systems row " + std::to_string(i) +
                               " has an unexpected shape";
                return report;
            }
            sim::SystemInfo system;
            std::int64_t system_id = 0;
            if (!query_value_as_int64(row[0], system_id) || system_id <= 0) {
                report.error = "universe load: systems row " + std::to_string(i) +
                               " has an unreadable or non-positive system_id";
                return report;
            }
            system.system_id = static_cast<std::uint64_t>(system_id);
            loaded_max_system_id = std::max(loaded_max_system_id,
                                            system.system_id);
            if (!query_value_as_text(row[1], system.internal_designation) ||
                system.internal_designation.empty()) {
                report.error = "universe load: system " + std::to_string(system_id) +
                               " has an unreadable or empty internal_designation";
                return report;
            }
            std::string display_name;
            if (!optional_text(row[2], display_name, report.error)) {
                report.error = "universe load: system " +
                               std::to_string(system_id) + " display_name: " +
                               report.error;
                return report;
            }
            if (!display_name.empty()) {
                system.display_name = std::move(display_name);
            }
            std::int64_t is_origin = 0;
            if (!query_value_as_int64(row[3], is_origin) ||
                (is_origin != 0 && is_origin != 1)) {
                report.error = "universe load: system " + std::to_string(system_id) +
                               " has an unreadable is_origin";
                return report;
            }
            system.is_origin = is_origin == 1;
            if (!query_value_as_text(row[4], system.position_quality) ||
                !known_position_quality(system.position_quality)) {
                report.error = "universe load: system " + std::to_string(system_id) +
                               " has an unreadable or unknown position_quality";
                return report;
            }
            double coordinate = 0.0;
            const QueryValue* coordinates[3] = {&row[5], &row[6], &row[7]};
            std::optional<double>* slots[3] = {&system.position_x_m,
                                               &system.position_y_m,
                                               &system.position_z_m};
            for (std::size_t axis = 0; axis < 3; ++axis) {
                coordinate = 0.0;
                if (!optional_double(*coordinates[axis], coordinate, report.error)) {
                    report.error = "universe load: system " +
                                   std::to_string(system_id) + " position: " +
                                   report.error;
                    return report;
                }
                if (!coordinates[axis]->is_null()) {
                    *slots[axis] = coordinate;
                }
            }
            if (!universe.add_system(system)) {
                report.error = "universe load: duplicate system id or designation " +
                               system.internal_designation + " (system_id " +
                               std::to_string(system_id) + ")";
                return report;
            }
        }
        if (rows.empty()) {
            report.error = "universe load: systems table is empty; the catalog "
                           "is not initialized (run kepler1007-catalog import "
                           "under owner authorization)";
            return report;
        }
    }

    // Celestial bodies (ordered by primary key).
    {
        std::vector<QueryRow> rows;
        std::string sql = "SELECT body_id, system_id, type_key, "
                          "local_designation, display_name, mass_kg, "
                          "mass_quality, radius_m, radius_quality "
                          "FROM celestial_bodies";
        if (options.max_systems.has_value()) {
            sql += " WHERE system_id <= " +
                   std::to_string(loaded_max_system_id);
        }
        sql += " ORDER BY body_id";
        if (!source.query(sql,
                          rows, report.error)) {
            report.error =
                "universe load: celestial_bodies query failed: " + report.error;
            return report;
        }
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const QueryRow& row = rows[i];
            if (row.size() != 9) {
                report.error = "universe load: celestial_bodies row " +
                               std::to_string(i) + " has an unexpected shape";
                return report;
            }
            sim::BodyInfo body;
            std::int64_t body_id = 0;
            std::int64_t system_id = 0;
            if (!query_value_as_int64(row[0], body_id) || body_id <= 0) {
                report.error = "universe load: celestial_bodies row " +
                               std::to_string(i) +
                               " has an unreadable or non-positive body_id";
                return report;
            }
            body.body_id = static_cast<std::uint64_t>(body_id);
            if (!query_value_as_int64(row[1], system_id) || system_id <= 0) {
                report.error = "universe load: body " + std::to_string(body_id) +
                               " has an unreadable or non-positive system_id";
                return report;
            }
            body.system_id = static_cast<std::uint64_t>(system_id);
            if (!query_value_as_text(row[2], body.type_key) ||
                body.type_key.empty() || !known_type_key(body.type_key)) {
                report.error = "universe load: body " + std::to_string(body_id) +
                               " has an unreadable or unknown type_key";
                return report;
            }
            std::string local_designation;
            if (!optional_text(row[3], local_designation, report.error)) {
                report.error = "universe load: body " + std::to_string(body_id) +
                               " local_designation: " + report.error;
                return report;
            }
            if (!local_designation.empty()) {
                body.local_designation = std::move(local_designation);
            }
            std::string display_name;
            if (!optional_text(row[4], display_name, report.error)) {
                report.error = "universe load: body " + std::to_string(body_id) +
                               " display_name: " + report.error;
                return report;
            }
            if (!display_name.empty()) {
                body.display_name = std::move(display_name);
            }
            double number = 0.0;
            if (!optional_double(row[5], number, report.error)) {
                report.error = "universe load: body " + std::to_string(body_id) +
                               " mass_kg: " + report.error;
                return report;
            }
            if (!row[5].is_null()) {
                body.mass_kg = number;
            }
            if (!query_value_as_text(row[6], body.mass_quality) ||
                !known_body_quality(body.mass_quality)) {
                report.error = "universe load: body " + std::to_string(body_id) +
                               " has an unreadable or unknown mass_quality";
                return report;
            }
            number = 0.0;
            if (!optional_double(row[7], number, report.error)) {
                report.error = "universe load: body " + std::to_string(body_id) +
                               " radius_m: " + report.error;
                return report;
            }
            if (!row[7].is_null()) {
                body.radius_m = number;
            }
            if (!query_value_as_text(row[8], body.radius_quality) ||
                !known_body_quality(body.radius_quality)) {
                report.error = "universe load: body " + std::to_string(body_id) +
                               " has an unreadable or unknown radius_quality";
                return report;
            }
            // Required relationship (R-005-08): every body must belong to a
            // loaded system, named actionably.
            if (universe.find_system(body.system_id) == nullptr) {
                report.error = "universe load: body " + std::to_string(body_id) +
                               " references unknown system " +
                               std::to_string(body.system_id) +
                               "; required relationships must be valid";
                return report;
            }
            if (!universe.add_body(body)) {
                report.error =
                    "universe load: duplicate body_id " + std::to_string(body_id);
                return report;
            }
        }
    }

    // Active orbits (K1007-012 Phase 3, REQ-012-006): the read path for
    // orbits activated by the gated K1007-012 engine. The table is
    // legitimately EMPTY before activation (zero-orbit startup succeeds),
    // and partial activation (some bodies without an orbit row) is valid
    // too. Every row must reference loaded bodies and form a valid
    // hierarchy: no self-orbit, parent in the same system, parent chain
    // terminating (no cycles). Element values are validated against the
    // V003 CHECK-contract ranges; anything invalid fails closed with an
    // actionable diagnostic. This section is SELECT-only and never
    // activates, writes, or repairs anything.
    {
        std::vector<QueryRow> rows;
        std::string sql = "SELECT o.body_id, o.parent_body_id, "
                          "o.semi_major_axis_m, o.eccentricity, "
                          "o.inclination_deg, o.lon_asc_node_deg, "
                          "o.arg_periapsis_deg, "
                          "o.mean_anomaly_at_epoch_deg, o.epoch_game_us, "
                          "o.mu_m3_s2 FROM orbits o";
        if (options.max_systems.has_value()) {
            sql += " JOIN celestial_bodies ob ON ob.body_id = o.body_id "
                   "WHERE ob.system_id <= " +
                   std::to_string(loaded_max_system_id);
        }
        sql += " ORDER BY o.body_id";
        if (!source.query(sql,
                          rows, report.error)) {
            report.error = "universe load: orbits query failed: " + report.error;
            return report;
        }

        // Pass 1: parse and validate every row against the loaded bodies.
        std::vector<std::pair<std::uint64_t, sim::OrbitInfo>> parsed;
        std::unordered_map<std::uint64_t, std::uint64_t> parent_of;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const QueryRow& row = rows[i];
            if (row.size() != 10) {
                report.error = "universe load: orbits row " + std::to_string(i) +
                               " has an unexpected shape";
                return report;
            }
            std::int64_t body_id = 0;
            std::int64_t parent_id = 0;
            if (!query_value_as_int64(row[0], body_id) || body_id <= 0) {
                report.error = "universe load: orbits row " + std::to_string(i) +
                               " has an unreadable or non-positive body_id";
                return report;
            }
            if (!query_value_as_int64(row[1], parent_id) || parent_id <= 0) {
                report.error = "universe load: orbit for body " +
                               std::to_string(body_id) +
                               " has an unreadable or non-positive parent_body_id";
                return report;
            }
            const sim::BodyInfo* body = universe.find_body(
                static_cast<std::uint64_t>(body_id));
            if (body == nullptr) {
                report.error = "universe load: orbit references body " +
                               std::to_string(body_id) +
                               " which is not loaded; orbit rows must "
                               "reference loaded bodies";
                return report;
            }
            const sim::BodyInfo* parent = universe.find_body(
                static_cast<std::uint64_t>(parent_id));
            if (parent == nullptr) {
                report.error = "universe load: orbit for body " +
                               std::to_string(body_id) +
                               " references unknown parent body " +
                               std::to_string(parent_id) +
                               "; orbit parents must be loaded bodies";
                return report;
            }
            if (body_id == parent_id) {
                report.error = "universe load: body " + std::to_string(body_id) +
                               " cannot orbit itself";
                return report;
            }
            if (parent->system_id != body->system_id) {
                report.error = "universe load: orbit for body " +
                               std::to_string(body_id) + " (system " +
                               std::to_string(body->system_id) + ") has parent " +
                               std::to_string(parent_id) + " in system " +
                               std::to_string(parent->system_id) +
                               "; orbit parents must be in the same system";
                return report;
            }

            sim::OrbitInfo orbit;
            orbit.parent_body_id = static_cast<std::uint64_t>(parent_id);
            bool elements_ok = true;
            double* element_slots[6] = {&orbit.semi_major_axis_m,
                                        &orbit.eccentricity,
                                        &orbit.inclination_deg,
                                        &orbit.lon_asc_node_deg,
                                        &orbit.arg_periapsis_deg,
                                        &orbit.mean_anomaly_at_epoch_deg};
            const char* element_names[6] = {"semi_major_axis_m", "eccentricity",
                                            "inclination_deg", "lon_asc_node_deg",
                                            "arg_periapsis_deg",
                                            "mean_anomaly_at_epoch_deg"};
            for (std::size_t k = 0; k < 6; ++k) {
                if (!query_value_as_double(row[2 + k], *element_slots[k])) {
                    report.error = "universe load: orbit for body " +
                                   std::to_string(body_id) + " " +
                                   element_names[k] +
                                   " is unreadable (columns are NOT NULL)";
                    elements_ok = false;
                    break;
                }
                if (!std::isfinite(*element_slots[k])) {
                    report.error = "universe load: orbit for body " +
                                   std::to_string(body_id) + " " +
                                   element_names[k] + " is not finite";
                    elements_ok = false;
                    break;
                }
            }
            if (!elements_ok) {
                return report;
            }
            if (!query_value_as_int64(row[8], orbit.epoch_game_us) ||
                orbit.epoch_game_us < 0) {
                report.error = "universe load: orbit for body " +
                               std::to_string(body_id) +
                               " has an unreadable or negative epoch_game_us";
                return report;
            }
            if (!query_value_as_double(row[9], orbit.mu_m3_s2) ||
                !std::isfinite(orbit.mu_m3_s2) || !(orbit.mu_m3_s2 > 0.0)) {
                report.error = "universe load: orbit for body " +
                               std::to_string(body_id) +
                               " has an unreadable or non-positive mu_m3_s2";
                return report;
            }
            // V003 CHECK-contract ranges (fail closed against drift).
            if (!(orbit.semi_major_axis_m > 0.0)) {
                report.error = "universe load: orbit for body " +
                               std::to_string(body_id) +
                               " has a non-positive semi_major_axis_m";
                return report;
            }
            if (!(orbit.eccentricity >= 0.0 && orbit.eccentricity < 1.0)) {
                report.error = "universe load: orbit for body " +
                               std::to_string(body_id) +
                               " has eccentricity outside [0, 1)";
                return report;
            }
            if (!(orbit.inclination_deg >= 0.0 && orbit.inclination_deg <= 180.0)) {
                report.error = "universe load: orbit for body " +
                               std::to_string(body_id) +
                               " has inclination outside [0, 180]";
                return report;
            }
            if (!(orbit.lon_asc_node_deg >= 0.0 && orbit.lon_asc_node_deg < 360.0)) {
                report.error = "universe load: orbit for body " +
                               std::to_string(body_id) +
                               " has lon_asc_node_deg outside [0, 360)";
                return report;
            }
            if (!(orbit.arg_periapsis_deg >= 0.0 && orbit.arg_periapsis_deg < 360.0)) {
                report.error = "universe load: orbit for body " +
                               std::to_string(body_id) +
                               " has arg_periapsis_deg outside [0, 360)";
                return report;
            }
            if (!(orbit.mean_anomaly_at_epoch_deg >= 0.0 &&
                  orbit.mean_anomaly_at_epoch_deg < 360.0)) {
                report.error = "universe load: orbit for body " +
                               std::to_string(body_id) +
                               " has mean_anomaly_at_epoch_deg outside [0, 360)";
                return report;
            }
            parsed.emplace_back(body->body_id, orbit);
            parent_of[body->body_id] = orbit.parent_body_id;
        }

        // Pass 2: the parent chain of every orbit must terminate (no
        // cycles; orbit_rules R4 equivalent for the read path). Chains end
        // at a body without an orbit row (e.g. the system's star).
        for (const auto& [body_id, orbit] : parsed) {
            std::unordered_set<std::uint64_t> visited;
            std::uint64_t cursor = orbit.parent_body_id;
            while (true) {
                if (visited.contains(cursor)) {
                    report.error = "universe load: orbit hierarchy cycle at "
                                   "body " + std::to_string(cursor) +
                                   "; parent chains must terminate";
                    return report;
                }
                visited.insert(cursor);
                const auto next = parent_of.find(cursor);
                if (next == parent_of.end()) {
                    break;
                }
                cursor = next->second;
            }
        }

        // Pass 3: attach (duplicate rows for one body fail closed; the
        // schema UNIQUE(body_id) makes this a drift guard).
        for (const auto& [body_id, orbit] : parsed) {
            if (!universe.set_orbit(body_id, orbit)) {
                report.error = "universe load: duplicate orbit for body " +
                               std::to_string(body_id);
                return report;
            }
        }
    }

    universe.finalize();
    report.counts = universe.counts();
    report.success = true;
    return report;
}

} // namespace kepler::server
