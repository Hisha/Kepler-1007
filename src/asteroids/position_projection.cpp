#include "asteroids/position_projection.hpp"

#include <cmath>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace kepler::asteroids {
namespace {

using catalog::DbParam;
using catalog::DbValue;

std::optional<std::int64_t> integer(const DbValue& value) {
    if (value.kind == DbValue::Kind::Integer) return value.integer;
    return std::nullopt;
}

std::optional<double> number(const DbValue& value) {
    if (value.kind == DbValue::Kind::Double) return value.number;
    if (value.kind == DbValue::Kind::Integer)
        return static_cast<double>(value.integer);
    return std::nullopt;
}

std::optional<std::string> text(const DbValue& value) {
    if (value.kind == DbValue::Kind::Text) return value.text;
    return std::nullopt;
}

bool query_one(catalog::ICatalogConnection& connection, std::string_view sql,
               const std::vector<DbParam>& params, std::vector<DbValue>& row,
               std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!connection.query(sql, params, rows, error_out)) return false;
    if (rows.size() != 1) {
        error_out = "asteroid position query expected exactly one row";
        return false;
    }
    row = std::move(rows.front());
    return true;
}

sim::KeplerElements kepler_elements(const Orbit& orbit) {
    return {orbit.semi_major_axis_m,
            orbit.eccentricity,
            orbit.inclination_deg,
            orbit.longitude_ascending_node_deg,
            orbit.argument_periapsis_deg,
            orbit.mean_anomaly_at_epoch_deg,
            orbit.epoch_game_us,
            orbit.mu_m3_s2};
}

} // namespace

bool evaluate_node_position(
    const Orbit& node_orbit,
    std::span<const sim::KeplerElements> host_chain_bottom_up,
    std::int64_t game_time_us, sim::Vec3d& position_out,
    std::string& error_out) noexcept {
    try {
        std::vector<sim::KeplerElements> chain;
        chain.reserve(host_chain_bottom_up.size() + 1);
        chain.push_back(kepler_elements(node_orbit));
        chain.insert(chain.end(), host_chain_bottom_up.begin(),
                     host_chain_bottom_up.end());
        return sim::hierarchical_position(chain, game_time_us, position_out,
                                          error_out);
    } catch (...) {
        error_out = "asteroid position projection failed safely";
        return false;
    }
}

bool load_node_position(catalog::ICatalogConnection& connection,
                        std::int64_t asteroid_run_id,
                        std::string_view node_key,
                        std::int64_t game_time_us,
                        sim::Vec3d& position_out,
                        std::string& error_out,
                        std::size_t max_hierarchy_depth) {
    if (asteroid_run_id <= 0 || node_key.empty() || game_time_us < 0 ||
        max_hierarchy_depth == 0 || max_hierarchy_depth > 1024) {
        error_out = "invalid asteroid position request";
        return false;
    }
    std::vector<DbValue> node;
    if (!query_one(
            connection,
            "SELECT system_id, host_body_id, semi_major_axis_m, eccentricity, "
            "inclination_deg, lon_asc_node_deg, arg_periapsis_deg, "
            "mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2 "
            "FROM asteroid_mineable_nodes WHERE asteroid_run_id = ? "
            "AND stable_key = ?",
            {DbParam::make_integer(asteroid_run_id),
             DbParam::make_text(std::string(node_key))},
            node, error_out)) {
        return false;
    }
    if (node.size() != 10 || !integer(node[0]) || !integer(node[1]) ||
        !number(node[2]) || !number(node[3]) || !number(node[4]) ||
        !number(node[5]) || !number(node[6]) || !number(node[7]) ||
        !integer(node[8]) || !number(node[9])) {
        error_out = "mineable node orbital definition is malformed";
        return false;
    }
    const std::int64_t system_id = *integer(node[0]);
    std::int64_t body_id = *integer(node[1]);
    Orbit node_orbit;
    node_orbit.semi_major_axis_m = *number(node[2]);
    node_orbit.eccentricity = *number(node[3]);
    node_orbit.inclination_deg = *number(node[4]);
    node_orbit.longitude_ascending_node_deg = *number(node[5]);
    node_orbit.argument_periapsis_deg = *number(node[6]);
    node_orbit.mean_anomaly_at_epoch_deg = *number(node[7]);
    node_orbit.epoch_game_us = *integer(node[8]);
    node_orbit.mu_m3_s2 = *number(node[9]);

    std::vector<sim::KeplerElements> host_chain;
    host_chain.reserve(max_hierarchy_depth);
    std::set<std::int64_t> visited;
    std::string anchor_type;
    bool terminated = false;
    for (std::size_t depth = 0; depth < max_hierarchy_depth; ++depth) {
        if (body_id <= 0 || !visited.insert(body_id).second) {
            error_out = "asteroid host hierarchy contains an invalid id or cycle";
            return false;
        }
        std::vector<DbValue> host;
        if (!query_one(
                connection,
                "SELECT b.system_id, b.type_key, o.parent_body_id, "
                "o.semi_major_axis_m, o.eccentricity, o.inclination_deg, "
                "o.lon_asc_node_deg, o.arg_periapsis_deg, "
                "o.mean_anomaly_at_epoch_deg, o.epoch_game_us, o.mu_m3_s2, "
                "parent.system_id, parent.type_key "
                "FROM celestial_bodies b LEFT JOIN orbits o "
                "ON o.body_id = b.body_id LEFT JOIN celestial_bodies parent "
                "ON parent.body_id = o.parent_body_id WHERE b.body_id = ?",
                {DbParam::make_integer(body_id)}, host, error_out)) {
            return false;
        }
        if (host.size() != 13 || !integer(host[0]) || !text(host[1]) ||
            *integer(host[0]) != system_id) {
            error_out = "asteroid host is missing or belongs to another system";
            return false;
        }
        if (host[2].kind == DbValue::Kind::Null) {
            anchor_type = *text(host[1]);
            terminated = true;
            break;
        }
        if (!integer(host[2]) || !number(host[3]) || !number(host[4]) ||
            !number(host[5]) || !number(host[6]) || !number(host[7]) ||
            !number(host[8]) || !integer(host[9]) || !number(host[10]) ||
            !integer(host[11]) || !text(host[12]) ||
            *integer(host[11]) != system_id) {
            error_out = "asteroid host orbit has incomplete or cross-system parent data";
            return false;
        }
        host_chain.push_back(
            {*number(host[3]), *number(host[4]), *number(host[5]),
             *number(host[6]), *number(host[7]), *number(host[8]),
             *integer(host[9]), *number(host[10])});
        body_id = *integer(host[2]);
    }
    if (!terminated) {
        error_out = "asteroid host hierarchy exceeds the configured depth";
        return false;
    }
    if (anchor_type != "star" && anchor_type != "barycenter") {
        error_out = "asteroid host hierarchy does not terminate at a star or "
                    "system barycenter";
        return false;
    }
    return evaluate_node_position(node_orbit, host_chain, game_time_us,
                                  position_out, error_out);
}

} // namespace kepler::asteroids
