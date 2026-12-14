// K1007-003 Phase B: transactional orbital hierarchy store (plan §6.1).
// See header for the locking protocol and retry policy.

#include "db/db_cell.hpp"
#include "db/universe_store.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>
#include <unordered_set>

namespace kepler::db {
namespace {

using hisha::database::Error;
using hisha::database::Parameter;

std::string sqlstate_of(const Error& error) {
    return std::string(error.sqlstate.data(),
                       strnlen(error.sqlstate.data(), error.sqlstate.size()));
}

std::string error_text(const Error& error) {
    std::string text;
    text += "code=";
    text += std::to_string(static_cast<int>(error.code));
    text += " sqlstate=";
    text += sqlstate_of(error);
    text += " native=";
    text += std::to_string(error.native_code);
    text += " operation=";
    text += error.operation;
    if (!error.safe_message.empty()) {
        text += " message=";
        text += error.safe_message;
    }
    return text;
}

// Builds an "IN (...)" placeholder list of `count` question marks.
std::string placeholders(std::size_t count) {
    std::string text(count > 0 ? 1 : 0, '?');
    for (std::size_t i = 1; i < count; ++i) {
        text += ",?";
    }
    return text;
}

// Cell extractors over the SDK's Result<Cell> contract: a failed cell read
// and an incompatible cell type both report false; call sites fold this into
// their existing error paths.

// Extracts an unsigned 64-bit value from a result cell.
bool cell_u64(const hisha::database::Result<hisha::database::Cell>& cell_result,
              std::uint64_t& out) {
    if (!cell_result) {
        return false;
    }
    const auto& cell = cell_result.value();
    if (const auto* value = std::get_if<std::uint64_t>(&cell)) {
        out = *value;
        return true;
    }
    if (const auto* value = std::get_if<std::int64_t>(&cell)) {
        if (*value >= 0) {
            out = static_cast<std::uint64_t>(*value);
            return true;
        }
    }
    return false;
}

bool cell_i64(const hisha::database::Result<hisha::database::Cell>& cell_result,
              std::int64_t& out) {
    if (!cell_result) {
        return false;
    }
    const auto& cell = cell_result.value();
    if (const auto* value = std::get_if<std::int64_t>(&cell)) {
        out = *value;
        return true;
    }
    if (const auto* value = std::get_if<std::uint64_t>(&cell)) {
        out = static_cast<std::int64_t>(*value);
        return true;
    }
    return false;
}

bool cell_f64(const hisha::database::Result<hisha::database::Cell>& cell_result,
              double& out) {
    if (!cell_result) {
        return false;
    }
    const auto& cell = cell_result.value();
    if (const auto* value = std::get_if<double>(&cell)) {
        out = *value;
        return true;
    }
    if (const auto* value = std::get_if<std::int64_t>(&cell)) {
        out = static_cast<double>(*value);
        return true;
    }
    if (const auto* value = std::get_if<std::uint64_t>(&cell)) {
        out = static_cast<double>(*value);
        return true;
    }
    return false;
}

std::string cell_string(
    const hisha::database::Result<hisha::database::Cell>& cell_result) {
    // Text columns may arrive as std::string or, for binary-collated (e.g.
    // ascii_bin) columns, as Bytes; cell_to_text handles both.
    std::string text;
    if (cell_result && cell_to_text(cell_result.value(), text)) {
        return text;
    }
    return {};
}

} // namespace

bool is_deadlock_error(const Error& error) noexcept {
    if (error.native_code == 1213U) {
        return true;
    }
    return sqlstate_of(error) == "40001";
}

namespace {

// Validates pending changes against the locked current view.
bool validate_pending(const std::vector<BodyChange>& bodies,
                      const std::vector<OrbitChange>& orbits,
                      const std::unordered_map<std::uint64_t,
                                               orbit_rules::BodyView>& view,
                      const orbit_rules::Limits& limits,
                      std::vector<orbit_rules::Violation>& violations) {
    using orbit_rules::Violation;
    using orbit_rules::ViolationCode;
    auto add = [&](ViolationCode code, std::string detail) {
        violations.push_back(Violation{code, std::move(detail)});
    };

    // Per-system counts: current + pending.
    std::unordered_map<std::uint64_t, std::size_t> planets;
    std::unordered_map<std::uint64_t, std::size_t> moons;
    std::unordered_map<std::uint64_t, std::size_t> fields;
    for (const auto& [id, body] : view) {
        (void)id;
        if (body.type_key == "planet") {
            planets[body.system_id]++;
        } else if (body.type_key == "moon") {
            moons[body.system_id]++;
        } else if (body.type_key == "asteroid_field") {
            fields[body.system_id]++;
        }
    }
    for (const BodyChange& body : bodies) {
        if (body.type_key == "planet") {
            planets[body.system_id]++;
        } else if (body.type_key == "moon") {
            moons[body.system_id]++;
        } else if (body.type_key == "asteroid_field") {
            fields[body.system_id]++;
        }
    }
    const auto check = [&](const std::unordered_map<std::uint64_t, std::size_t>&
                               counts,
                           std::size_t max_count, const char* label,
                           ViolationCode code) {
        for (const auto& [system_id, count] : counts) {
            if (count > max_count) {
                add(code, "system " + std::to_string(system_id) +
                              " would have " + std::to_string(count) + " " +
                              label + " (limit " + std::to_string(max_count) +
                              ")");
            }
        }
    };
    check(planets, limits.max_planets, "planets",
          ViolationCode::PlanetCountExceeded);
    check(moons, limits.max_moons, "moons", ViolationCode::MoonCountExceeded);
    check(fields, limits.max_asteroid_fields, "asteroid fields",
          ViolationCode::AsteroidFieldCountExceeded);

    for (std::size_t i = 0; i < bodies.size(); ++i) {
        const BodyChange& body = bodies[i];
        if (!orbit_rules::is_known_body_type(body.type_key)) {
            add(ViolationCode::UnknownBodyType,
                "pending body " + std::to_string(i) + " has unknown type '" +
                    body.type_key + "'");
        }
    }

    for (std::size_t i = 0; i < orbits.size(); ++i) {
        const OrbitChange& orbit = orbits[i];
        const std::string tag = "pending orbit " + std::to_string(i) + ": ";
        if (orbit.body_index >= bodies.size()) {
            add(ViolationCode::InvalidElementRange,
                tag + "body index out of range");
            continue;
        }
        const BodyChange& body = bodies[orbit.body_index];
        if (body.type_key == "barycenter") {
            add(ViolationCode::OrbitOnBarycenter,
                tag + "pending barycenter must not have an orbit");
            continue;
        }
        if (!orbit.parent_is_existing && orbit.parent_index >= bodies.size()) {
            add(ViolationCode::InvalidElementRange,
                tag + "parent index out of range");
            continue;
        }
        if (!orbit.parent_is_existing &&
            orbit.parent_index == orbit.body_index) {
            add(ViolationCode::DisallowedParentType,
                tag + "body cannot orbit itself");
            continue;
        }

        orbit_rules::OrbitView element_view;
        element_view.body_id = orbit.body_index;
        element_view.semi_major_axis_m = orbit.semi_major_axis_m;
        element_view.eccentricity = orbit.eccentricity;
        element_view.inclination_deg = orbit.inclination_deg;
        element_view.lon_asc_node_deg = orbit.lon_asc_node_deg;
        element_view.arg_periapsis_deg = orbit.arg_periapsis_deg;
        element_view.mean_anomaly_at_epoch_deg =
            orbit.mean_anomaly_at_epoch_deg;
        element_view.epoch_game_us = orbit.epoch_game_us;
        element_view.mu_m3_s2 = orbit.mu_m3_s2;
        std::vector<Violation> element_violations;
        orbit_rules::validate_orbit_elements(element_view, element_violations);
        for (Violation& v : element_violations) {
            add(ViolationCode::InvalidElementRange, tag + v.detail);
        }

        std::string parent_type;
        std::uint64_t parent_system = 0;
        bool parent_found = false;
        if (orbit.parent_is_existing) {
            const auto it = view.find(orbit.existing_parent_body_id);
            if (it == view.end()) {
                add(ViolationCode::UnknownBodyType,
                    tag + "existing parent " +
                        std::to_string(orbit.existing_parent_body_id) +
                        " is not in the affected view");
                continue;
            }
            parent_type = it->second.type_key;
            parent_system = it->second.system_id;
            parent_found = true;
        } else {
            parent_type = bodies[orbit.parent_index].type_key;
            parent_system = bodies[orbit.parent_index].system_id;
            parent_found = true;
        }
        if (parent_found) {
            if (parent_system != body.system_id) {
                add(ViolationCode::CrossSystemParent,
                    tag + "parent system " + std::to_string(parent_system) +
                        " differs from body system " +
                        std::to_string(body.system_id));
            }
            if (!orbit_rules::parent_type_allowed(body.type_key, parent_type)) {
                add(ViolationCode::DisallowedParentType,
                    tag + body.type_key + " may not orbit " + parent_type);
            }
        }
    }
    return violations.empty();
}

} // namespace

bool UniverseStore::load_hierarchy_view(
    const std::vector<std::uint64_t>& system_ids,
    std::unordered_map<std::uint64_t, orbit_rules::BodyView>& bodies_out,
    std::vector<orbit_rules::OrbitView>& orbits_out,
    std::string& error_out) noexcept {
    bodies_out.clear();
    orbits_out.clear();
    if (system_ids.empty()) {
        return true;
    }
    const std::string in_list = placeholders(system_ids.size());
    std::vector<Parameter> params;
    params.reserve(system_ids.size());
    for (const std::uint64_t id : system_ids) {
        params.push_back(id);
    }

    {
        auto statement = connection_->prepare(
            "SELECT body_id, system_id, type_key FROM celestial_bodies "
            "WHERE system_id IN (" +
            in_list + ")");
        if (!statement) {
            error_out = "prepare bodies query failed: " +
                        error_text(statement.error());
            return false;
        }
        auto result = statement.value()->query(params);
        if (!result) {
            error_out = "bodies query failed: " + error_text(result.error());
            return false;
        }
        auto& rows = result.value();
        for (;;) {
            auto next = rows->next();
            if (!next) {
                error_out = "bodies iteration failed: " +
                            error_text(next.error());
                return false;
            }
            if (!next.value()) {
                break;
            }
            std::uint64_t body_id = 0;
            std::uint64_t system_id = 0;
            if (!cell_u64(rows->cell(0), body_id) ||
                !cell_u64(rows->cell(1), system_id)) {
                error_out =
                    "bodies query returned a non-integer body/system id";
                return false;
            }
            orbit_rules::BodyView body;
            body.body_id = body_id;
            body.system_id = system_id;
            body.type_key = cell_string(rows->cell(2));
            bodies_out.emplace(body_id, std::move(body));
        }
    }

    {
        auto statement = connection_->prepare(
            "SELECT o.body_id, o.parent_body_id, o.semi_major_axis_m, "
            "o.eccentricity, o.inclination_deg, o.lon_asc_node_deg, "
            "o.arg_periapsis_deg, o.mean_anomaly_at_epoch_deg, "
            "o.epoch_game_us, o.mu_m3_s2 FROM orbits o "
            "JOIN celestial_bodies b ON o.body_id = b.body_id "
            "WHERE b.system_id IN (" +
            in_list + ")");
        if (!statement) {
            error_out = "prepare orbits query failed: " +
                        error_text(statement.error());
            return false;
        }
        auto result = statement.value()->query(params);
        if (!result) {
            error_out = "orbits query failed: " + error_text(result.error());
            return false;
        }
        auto& rows = result.value();
        for (;;) {
            auto next = rows->next();
            if (!next) {
                error_out = "orbits iteration failed: " +
                            error_text(next.error());
                return false;
            }
            if (!next.value()) {
                break;
            }
            orbit_rules::OrbitView orbit;
            std::uint64_t body_id = 0;
            if (!cell_u64(rows->cell(0), body_id) ||
                !cell_u64(rows->cell(1), orbit.parent_body_id) ||
                !cell_f64(rows->cell(2), orbit.semi_major_axis_m) ||
                !cell_f64(rows->cell(3), orbit.eccentricity) ||
                !cell_f64(rows->cell(4), orbit.inclination_deg) ||
                !cell_f64(rows->cell(5), orbit.lon_asc_node_deg) ||
                !cell_f64(rows->cell(6), orbit.arg_periapsis_deg) ||
                !cell_f64(rows->cell(7), orbit.mean_anomaly_at_epoch_deg) ||
                !cell_i64(rows->cell(8), orbit.epoch_game_us) ||
                !cell_f64(rows->cell(9), orbit.mu_m3_s2)) {
                error_out = "orbits query returned an incompatible cell type";
                return false;
            }
            orbit.body_id = body_id;
            orbits_out.push_back(std::move(orbit));
        }
    }
    return true;
}

HierarchyApplyReport UniverseStore::attempt_once(
    const std::vector<BodyChange>& bodies,
    const std::vector<OrbitChange>& orbits,
    const orbit_rules::Limits& limits) noexcept {
    HierarchyApplyReport report;

    auto tx_result = connection_->begin(hisha::database::TransactionOptions{});
    if (!tx_result) {
        report.error = "transaction begin failed: " + error_text(tx_result.error());
        return report;
    }
    auto tx = std::move(tx_result).value();

    std::vector<std::uint64_t> system_ids;
    for (const BodyChange& body : bodies) {
        if (std::find(system_ids.begin(), system_ids.end(), body.system_id) ==
            system_ids.end()) {
            system_ids.push_back(body.system_id);
        }
    }
    std::sort(system_ids.begin(), system_ids.end());

    // All statements/results created inside the transaction are owned by
    // the vectors below and cleared before commit/rollback (SDK recipe
    // requirement); finish_failure clears them before rolling back.
    std::vector<std::unique_ptr<hisha::database::IStatement>> statements;
    std::vector<std::unique_ptr<hisha::database::IResult>> results;

    const auto finish_failure = [&](const std::string& message,
                                    bool deadlock = false) {
        statements.clear();
        results.clear();
        report.error = message;
        report.success = false;
        report.deadlock = deadlock;
        auto rollback = tx.rollback();
        if (rollback) {
            report.rolled_back = true;
        } else {
            report.error += "; rollback failed: " + error_text(rollback.error());
        }
        return report;
    };

    // 1. Lock affected system rows in ascending system_id order.
    if (!system_ids.empty()) {
        std::vector<Parameter> params;
        params.reserve(system_ids.size());
        for (const std::uint64_t id : system_ids) {
            params.push_back(id);
        }
        auto prepared = tx.prepare(
            "SELECT system_id FROM systems WHERE system_id IN (" +
            placeholders(system_ids.size()) +
            ") ORDER BY system_id FOR UPDATE");
        if (!prepared) {
            return finish_failure(
                "prepare system lock failed: " + error_text(prepared.error()));
        }
        statements.push_back(std::move(prepared.value()));
        auto result = statements.back()->query(params);
        if (!result) {
            const bool deadlock = is_deadlock_error(result.error());
            return finish_failure("system lock failed: " +
                                      error_text(result.error()),
                                  deadlock);
        }
        results.push_back(std::move(result.value()));
        auto& rows = results.back();
        for (;;) {
            auto next = rows->next();
            if (!next) {
                return finish_failure("system lock iteration failed: " +
                                      error_text(next.error()));
            }
            if (!next.value()) {
                break;
            }
        }
    }

    // 2. Lock all body rows of the affected systems in ascending body_id
    //    order (FOR UPDATE), populating the view from the locked rows.
    std::unordered_map<std::uint64_t, orbit_rules::BodyView> view;
    std::vector<orbit_rules::OrbitView> view_orbits;
    if (!system_ids.empty()) {
        std::vector<Parameter> params;
        params.reserve(system_ids.size());
        for (const std::uint64_t id : system_ids) {
            params.push_back(id);
        }
        auto prepared = tx.prepare(
            "SELECT body_id, system_id, type_key FROM celestial_bodies "
            "WHERE system_id IN (" +
            placeholders(system_ids.size()) +
            ") ORDER BY body_id FOR UPDATE");
        if (!prepared) {
            return finish_failure(
                "prepare body lock failed: " + error_text(prepared.error()));
        }
        statements.push_back(std::move(prepared.value()));
        auto result = statements.back()->query(params);
        if (!result) {
            const bool deadlock = is_deadlock_error(result.error());
            return finish_failure("body lock failed: " +
                                      error_text(result.error()),
                                  deadlock);
        }
        results.push_back(std::move(result.value()));
        auto& rows = results.back();
        for (;;) {
            auto next = rows->next();
            if (!next) {
                return finish_failure("body lock iteration failed: " +
                                      error_text(next.error()));
            }
            if (!next.value()) {
                break;
            }
            std::uint64_t body_id = 0;
            std::uint64_t system_id = 0;
            if (!cell_u64(rows->cell(0), body_id) ||
                !cell_u64(rows->cell(1), system_id)) {
                return finish_failure(
                    "body lock query returned a non-integer id");
            }
            orbit_rules::BodyView body;
            body.body_id = body_id;
            body.system_id = system_id;
            body.type_key = cell_string(rows->cell(2));
            view.emplace(body_id, std::move(body));
        }

        // 3. Load orbits of the affected systems under the body locks.
        auto orbits_prepared = tx.prepare(
            "SELECT o.body_id, o.parent_body_id, o.semi_major_axis_m, "
            "o.eccentricity, o.inclination_deg, o.lon_asc_node_deg, "
            "o.arg_periapsis_deg, o.mean_anomaly_at_epoch_deg, "
            "o.epoch_game_us, o.mu_m3_s2 FROM orbits o "
            "JOIN celestial_bodies b ON o.body_id = b.body_id "
            "WHERE b.system_id IN (" +
            placeholders(system_ids.size()) + ")");
        if (!orbits_prepared) {
            return finish_failure("prepare orbits lock query failed: " +
                                  error_text(orbits_prepared.error()));
        }
        statements.push_back(std::move(orbits_prepared.value()));
        auto orbits_result = statements.back()->query(params);
        if (!orbits_result) {
            return finish_failure("orbits lock query failed: " +
                                  error_text(orbits_result.error()));
        }
        results.push_back(std::move(orbits_result.value()));
        auto& orbit_rows = results.back();
        for (;;) {
            auto next = orbit_rows->next();
            if (!next) {
                return finish_failure("orbits lock iteration failed: " +
                                      error_text(next.error()));
            }
            if (!next.value()) {
                break;
            }
            orbit_rules::OrbitView orbit;
            std::uint64_t body_id = 0;
            if (!cell_u64(orbit_rows->cell(0), body_id) ||
                !cell_u64(orbit_rows->cell(1), orbit.parent_body_id) ||
                !cell_f64(orbit_rows->cell(2), orbit.semi_major_axis_m) ||
                !cell_f64(orbit_rows->cell(3), orbit.eccentricity) ||
                !cell_f64(orbit_rows->cell(4), orbit.inclination_deg) ||
                !cell_f64(orbit_rows->cell(5), orbit.lon_asc_node_deg) ||
                !cell_f64(orbit_rows->cell(6), orbit.arg_periapsis_deg) ||
                !cell_f64(orbit_rows->cell(7), orbit.mean_anomaly_at_epoch_deg) ||
                !cell_i64(orbit_rows->cell(8), orbit.epoch_game_us) ||
                !cell_f64(orbit_rows->cell(9), orbit.mu_m3_s2)) {
                return finish_failure(
                    "orbits lock query returned an incompatible cell type");
            }
            orbit.body_id = body_id;
            view_orbits.push_back(std::move(orbit));
        }
    }

    // Validate the current locked view (already stored data must satisfy
    // the orbital rules).
    {
        auto violations =
            orbit_rules::validate_hierarchy(view, view_orbits, limits);
        if (!violations.empty()) {
            report.violations = std::move(violations);
            report.success = false;
            report.error = "locked hierarchy view is invalid";
            statements.clear();
            results.clear();
            auto rollback = tx.rollback();
            report.rolled_back = rollback.has_value();
            if (!rollback) {
                report.error +=
                    "; rollback failed: " + error_text(rollback.error());
            }
            return report;
        }
    }

    // 4. Validate pending changes against the locked view.
    {
        std::vector<orbit_rules::Violation> violations;
        if (!validate_pending(bodies, orbits, view, limits, violations)) {
            report.violations = std::move(violations);
            report.success = false;
            report.error = "pending hierarchy change violates orbital rules";
            statements.clear();
            results.clear();
            auto rollback = tx.rollback();
            report.rolled_back = rollback.has_value();
            if (!rollback) {
                report.error +=
                    "; rollback failed: " + error_text(rollback.error());
            }
            return report;
        }
    }

    // 5. Insert bodies (recording assigned ids by change index).
    std::vector<std::uint64_t> assigned_ids(bodies.size(), 0);
    {
        auto prepared = tx.prepare(
            "INSERT INTO celestial_bodies (system_id, type_key, "
            "local_designation, display_name, mass_kg, mass_quality, "
            "radius_m, radius_quality) VALUES (?,?,?,?,?,?,?,?)");
        if (!prepared) {
            return finish_failure(
                "prepare body insert failed: " + error_text(prepared.error()));
        }
        statements.push_back(std::move(prepared.value()));
        for (std::size_t i = 0; i < bodies.size(); ++i) {
            const BodyChange& body = bodies[i];
            std::vector<Parameter> params;
            params.push_back(body.system_id);
            params.push_back(body.type_key);
            if (body.local_designation.empty()) {
                params.push_back(hisha::database::Null{});
            } else {
                params.push_back(body.local_designation);
            }
            if (body.display_name.empty()) {
                params.push_back(hisha::database::Null{});
            } else {
                params.push_back(body.display_name);
            }
            if (body.mass_kg) {
                params.push_back(*body.mass_kg);
                params.push_back(std::string("generated"));
            } else {
                params.push_back(hisha::database::Null{});
                params.push_back(std::string("unknown"));
            }
            if (body.radius_m) {
                params.push_back(*body.radius_m);
                params.push_back(std::string("generated"));
            } else {
                params.push_back(hisha::database::Null{});
                params.push_back(std::string("unknown"));
            }
            auto executed = statements.back()->execute(params);
            if (!executed) {
                const bool deadlock = is_deadlock_error(executed.error());
                return finish_failure("body insert failed: " +
                                          error_text(executed.error()),
                                      deadlock);
            }
            assigned_ids[i] = executed.value().last_insert_id;
            report.inserted_body_ids.push_back(assigned_ids[i]);
        }
    }

    // 6. Insert orbits referencing resolved body ids.
    if (!orbits.empty()) {
        auto prepared = tx.prepare(
            "INSERT INTO orbits (body_id, parent_body_id, "
            "semi_major_axis_m, eccentricity, inclination_deg, "
            "lon_asc_node_deg, arg_periapsis_deg, "
            "mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2, "
            "mu_source, orbit_provenance) VALUES (?,?,?,?,?,?,?,?,?,?,?,?)");
        if (!prepared) {
            return finish_failure(
                "prepare orbit insert failed: " + error_text(prepared.error()));
        }
        statements.push_back(std::move(prepared.value()));
        for (const OrbitChange& orbit : orbits) {
            std::uint64_t body_id = assigned_ids[orbit.body_index];
            std::uint64_t parent_id = 0;
            if (orbit.parent_is_existing) {
                parent_id = orbit.existing_parent_body_id;
            } else {
                parent_id = assigned_ids[orbit.parent_index];
            }
            std::vector<Parameter> params;
            params.push_back(body_id);
            params.push_back(parent_id);
            params.push_back(orbit.semi_major_axis_m);
            params.push_back(orbit.eccentricity);
            params.push_back(orbit.inclination_deg);
            params.push_back(orbit.lon_asc_node_deg);
            params.push_back(orbit.arg_periapsis_deg);
            params.push_back(orbit.mean_anomaly_at_epoch_deg);
            params.push_back(orbit.epoch_game_us);
            params.push_back(orbit.mu_m3_s2);
            params.push_back(orbit.mu_source);
            params.push_back(orbit.orbit_provenance);
            auto executed = statements.back()->execute(params);
            if (!executed) {
                const bool deadlock = is_deadlock_error(executed.error());
                return finish_failure("orbit insert failed: " +
                                          error_text(executed.error()),
                                      deadlock);
            }
        }
    }

    // 7. Release all statements/results, then COMMIT.
    statements.clear();
    results.clear();
    auto committed = tx.commit();
    if (!committed) {
        report.error = "commit failed: " + error_text(committed.error());
        report.success = false;
        report.deadlock = is_deadlock_error(committed.error());
        return report;
    }
    report.success = true;
    return report;
}

HierarchyApplyReport UniverseStore::apply(
    const std::vector<BodyChange>& bodies,
    const std::vector<OrbitChange>& orbits,
    const orbit_rules::Limits& limits) noexcept {
    HierarchyApplyReport report;
    for (int attempt = 1; attempt <= kMaxAttempts; ++attempt) {
        report.attempts = attempt;
        HierarchyApplyReport outcome = attempt_once(bodies, orbits, limits);
        if (outcome.success) {
            return outcome;
        }
        if (!outcome.deadlock || attempt == kMaxAttempts) {
            return outcome;
        }
        // Bounded fixed backoff before the next attempt (deterministic).
        std::this_thread::sleep_for(std::chrono::milliseconds(10 * attempt));
    }
    return report;
}

} // namespace kepler::db
