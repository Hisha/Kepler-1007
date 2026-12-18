#include "asteroids/mining_state.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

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
        error_out = "mining-state query expected exactly one row";
        return false;
    }
    row = std::move(rows.front());
    return true;
}

bool rollback(catalog::ICatalogConnection& connection, std::string reason,
              std::string& error_out) {
    std::string rollback_error;
    if (!connection.rollback(rollback_error)) {
        error_out = std::move(reason) + "; rollback failed: " + rollback_error;
    } else {
        error_out = std::move(reason);
    }
    return false;
}

} // namespace

bool MiningStateService::deplete(std::int64_t asteroid_run_id,
                                 std::string_view node_key, double amount_kg,
                                 std::int64_t game_time_us,
                                 DepletionResult& result_out,
                                 std::string& error_out) {
    if (asteroid_run_id <= 0 || node_key.empty() || !std::isfinite(amount_kg) ||
        amount_kg <= 0.0 || game_time_us < 0) {
        error_out = "depletion requires a run, node key, finite positive amount, "
                    "and nonnegative game time";
        return false;
    }
    if (!connection_.begin(error_out)) return false;

    std::vector<DbValue> row;
    if (!query_one(
            connection_,
            "SELECT n.asteroid_node_id, n.initial_quantity_kg, "
            "s.available_quantity_kg, s.state, s.next_respawn_game_us, "
            "s.runtime_policy_version, s.version "
            "FROM asteroid_mineable_nodes n "
            "JOIN asteroid_node_runtime_state s "
            "ON s.asteroid_node_id = n.asteroid_node_id "
            "WHERE n.asteroid_run_id = ? AND n.stable_key = ? FOR UPDATE",
            {DbParam::make_integer(asteroid_run_id),
             DbParam::make_text(std::string(node_key))},
            row, error_out)) {
        return rollback(connection_, "cannot lock mineable node state: " +
                                         error_out,
                        error_out);
    }
    if (row.size() != 7 || !integer(row[0]) || !number(row[1]) ||
        !number(row[2]) || !text(row[3]) || !text(row[5]) ||
        !integer(row[6])) {
        return rollback(connection_, "mineable node state is malformed",
                        error_out);
    }
    const std::int64_t node_id = *integer(row[0]);
    const double capacity = *number(row[1]);
    const double available = *number(row[2]);
    const std::string state = *text(row[3]);
    const std::string runtime_policy = *text(row[5]);
    const std::int64_t old_version = *integer(row[6]);
    if (node_id <= 0 || !std::isfinite(capacity) || capacity <= 0.0 ||
        !std::isfinite(available) || available < 0.0 || available > capacity ||
        old_version < 0 || runtime_policy != kRuntimePolicyVersion) {
        return rollback(connection_,
                        "mineable node state violates its runtime contract",
                        error_out);
    }
    if (state != "available" || row[4].kind != DbValue::Kind::Null) {
        return rollback(connection_, "mineable node is already depleted",
                        error_out);
    }
    if (amount_kg > available) {
        return rollback(connection_,
                        "depletion amount exceeds currently available quantity",
                        error_out);
    }
    if (old_version == std::numeric_limits<std::int64_t>::max()) {
        return rollback(connection_, "mineable node version is exhausted",
                        error_out);
    }

    double remaining = available - amount_kg;
    const bool exhausted = amount_kg == available || remaining <= 0.0;
    if (exhausted) remaining = 0.0;
    std::int64_t next_respawn = 0;
    std::vector<DbParam> update_params{
        DbParam::make_number(remaining),
        DbParam::make_text(exhausted ? "depleted" : "available")};
    if (exhausted) {
        std::vector<DbValue> cooldown_row;
        if (!query_one(
                connection_,
                "SELECT value FROM game_constants "
                "WHERE constant_key = 'asteroid_respawn_cooldown_us'",
                {}, cooldown_row, error_out) ||
            cooldown_row.size() != 1 || !number(cooldown_row[0]) ||
            !std::isfinite(*number(cooldown_row[0])) ||
            *number(cooldown_row[0]) <= 0.0 ||
            *number(cooldown_row[0]) >
                static_cast<double>(std::numeric_limits<std::int64_t>::max())) {
            return rollback(connection_,
                            "asteroid respawn cooldown is missing or invalid",
                            error_out);
        }
        const auto cooldown = static_cast<std::int64_t>(*number(cooldown_row[0]));
        if (game_time_us >
            std::numeric_limits<std::int64_t>::max() - cooldown) {
            return rollback(connection_,
                            "depletion respawn deadline would overflow game time",
                            error_out);
        }
        next_respawn = game_time_us + cooldown;
        update_params.push_back(DbParam::make_integer(next_respawn));
    } else {
        update_params.push_back(DbParam::null());
    }
    update_params.push_back(DbParam::make_integer(node_id));
    update_params.push_back(DbParam::make_integer(old_version));
    update_params.push_back(DbParam::make_number(available));
    std::int64_t ignored_id = 0;
    if (!connection_.execute(
            "UPDATE asteroid_node_runtime_state SET "
            "available_quantity_kg = ?, state = ?, next_respawn_game_us = ?, "
            "version = version + 1 WHERE asteroid_node_id = ? AND version = ? "
            "AND state = 'available' AND available_quantity_kg = ?",
            update_params, ignored_id, error_out)) {
        return rollback(connection_, "atomic depletion update failed: " +
                                         error_out,
                        error_out);
    }
    std::vector<DbValue> updated;
    if (!query_one(
            connection_,
            "SELECT available_quantity_kg, state, next_respawn_game_us, version "
            "FROM asteroid_node_runtime_state WHERE asteroid_node_id = ?",
            {DbParam::make_integer(node_id)}, updated, error_out) ||
        updated.size() != 4 || !number(updated[0]) || !text(updated[1]) ||
        !integer(updated[3]) || *number(updated[0]) != remaining ||
        *text(updated[1]) != (exhausted ? "depleted" : "available") ||
        *integer(updated[3]) != old_version + 1 ||
        (exhausted
             ? !integer(updated[2]) || *integer(updated[2]) != next_respawn
             : updated[2].kind != DbValue::Kind::Null)) {
        return rollback(connection_,
                        "depletion update did not persist the expected state",
                        error_out);
    }

    std::string commit_error;
    if (!connection_.commit(commit_error)) {
        error_out = "depletion commit outcome is unknown; inspect runtime state "
                    "before retrying: " +
                    commit_error;
        return false;
    }
    result_out.depleted = exhausted;
    result_out.available_quantity_kg = remaining;
    result_out.version = static_cast<std::uint64_t>(old_version) + 1;
    result_out.next_respawn_game_us = next_respawn;
    error_out.clear();
    return true;
}

bool MiningStateService::respawn_due(std::int64_t asteroid_run_id,
                                     std::int64_t game_time_us,
                                     std::size_t limit,
                                     RespawnResult& result_out,
                                     std::string& error_out) {
    if (asteroid_run_id <= 0 || game_time_us < 0 || limit == 0 ||
        limit > 4096) {
        error_out = "respawn requires a run, nonnegative game time, and limit "
                    "in [1, 4096]";
        return false;
    }
    if (!connection_.begin(error_out)) return false;
    std::vector<std::vector<DbValue>> rows;
    if (!connection_.query(
            "SELECT n.asteroid_node_id, n.stable_key, n.initial_quantity_kg, "
            "s.version FROM asteroid_mineable_nodes n "
            "JOIN asteroid_node_runtime_state s "
            "ON s.asteroid_node_id = n.asteroid_node_id "
            "WHERE n.asteroid_run_id = ? AND s.state = 'depleted' "
            "AND s.next_respawn_game_us <= ? "
            "AND s.runtime_policy_version = ? "
            "ORDER BY n.stable_key LIMIT ? FOR UPDATE",
            {DbParam::make_integer(asteroid_run_id),
             DbParam::make_integer(game_time_us),
             DbParam::make_text(kRuntimePolicyVersion),
             DbParam::make_uint64(limit)},
            rows, error_out)) {
        return rollback(connection_, "cannot select due asteroid nodes: " +
                                         error_out,
                        error_out);
    }

    RespawnResult result;
    for (const auto& row : rows) {
        if (row.size() != 4 || !integer(row[0]) || !text(row[1]) ||
            !number(row[2]) || !integer(row[3]) ||
            *integer(row[0]) <= 0 || !std::isfinite(*number(row[2])) ||
            *number(row[2]) <= 0.0 || *integer(row[3]) < 0 ||
            *integer(row[3]) == std::numeric_limits<std::int64_t>::max()) {
            return rollback(connection_, "due asteroid node state is malformed",
                            error_out);
        }
        std::int64_t ignored_id = 0;
        if (!connection_.execute(
                "UPDATE asteroid_node_runtime_state SET "
                "available_quantity_kg = ?, state = 'available', "
                "next_respawn_game_us = NULL, version = version + 1 "
                "WHERE asteroid_node_id = ? AND state = 'depleted' "
                "AND next_respawn_game_us <= ? AND version = ?",
                {DbParam::make_number(*number(row[2])),
                 DbParam::make_integer(*integer(row[0])),
                 DbParam::make_integer(game_time_us),
                 DbParam::make_integer(*integer(row[3]))},
                ignored_id, error_out)) {
            return rollback(connection_, "atomic asteroid respawn failed: " +
                                             error_out,
                            error_out);
        }
        std::vector<DbValue> updated;
        if (!query_one(
                connection_,
                "SELECT available_quantity_kg, state, next_respawn_game_us, "
                "version FROM asteroid_node_runtime_state "
                "WHERE asteroid_node_id = ?",
                {DbParam::make_integer(*integer(row[0]))}, updated,
                error_out) ||
            updated.size() != 4 || !number(updated[0]) || !text(updated[1]) ||
            !integer(updated[3]) || *number(updated[0]) != *number(row[2]) ||
            *text(updated[1]) != "available" ||
            updated[2].kind != DbValue::Kind::Null ||
            *integer(updated[3]) != *integer(row[3]) + 1) {
            return rollback(
                connection_,
                "respawn update did not persist the expected state", error_out);
        }
        result.stable_keys.push_back(*text(row[1]));
    }
    std::string commit_error;
    if (!connection_.commit(commit_error)) {
        error_out = "respawn commit outcome is unknown; inspect due runtime "
                    "rows before retrying: " +
                    commit_error;
        return false;
    }
    result.nodes_respawned = result.stable_keys.size();
    result_out = std::move(result);
    error_out.clear();
    return true;
}

} // namespace kepler::asteroids
