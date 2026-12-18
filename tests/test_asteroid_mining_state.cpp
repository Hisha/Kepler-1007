#include "asteroids/mining_state.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using kepler::catalog::DbParam;
using kepler::catalog::DbValue;
using kepler::catalog::ICatalogConnection;

DbValue int_value(std::int64_t value) {
    DbValue out;
    out.kind = DbValue::Kind::Integer;
    out.integer = value;
    return out;
}

DbValue double_value(double value) {
    DbValue out;
    out.kind = DbValue::Kind::Double;
    out.number = value;
    return out;
}

DbValue text_value(std::string value) {
    DbValue out;
    out.kind = DbValue::Kind::Text;
    out.text = std::move(value);
    return out;
}

class FakeConnection final : public ICatalogConnection {
public:
    struct State final {
        std::int64_t node_id{1};
        std::int64_t run_id{7};
        std::string stable_key{"AST-7/F0/P0/N0"};
        double capacity{100.0};
        double available{100.0};
        std::string status{"available"};
        std::int64_t next_respawn{0};
        std::string runtime_policy{kepler::asteroids::kRuntimePolicyVersion};
        std::int64_t version{0};
    } state;

    bool begin(std::string& error_out) override {
        ++begin_count;
        backup = state;
        in_transaction = true;
        error_out.clear();
        return true;
    }

    bool commit(std::string& error_out) override {
        if (!in_transaction) {
            error_out = "commit outside transaction";
            return false;
        }
        in_transaction = false;
        ++commit_count;
        error_out.clear();
        return true;
    }

    bool rollback(std::string& error_out) override {
        if (in_transaction) state = backup;
        in_transaction = false;
        ++rollback_count;
        error_out.clear();
        return true;
    }

    bool query(std::string_view sql, const std::vector<DbParam>& params,
               std::vector<std::vector<DbValue>>& rows_out,
               std::string& error_out) override {
        ++query_count;
        rows_out.clear();
        error_out.clear();
        if (sql.find("s.available_quantity_kg, s.state") != std::string_view::npos) {
            if (params.size() != 2 || params[0].integer != state.run_id ||
                params[1].text != state.stable_key)
                return true;
            rows_out.push_back(
                {int_value(state.node_id), double_value(state.capacity),
                 double_value(state.available), text_value(state.status),
                 state.status == "depleted" ? int_value(state.next_respawn)
                                            : DbValue{},
                 text_value(state.runtime_policy), int_value(state.version)});
            return true;
        }
        if (sql.find("FROM game_constants") != std::string_view::npos) {
            rows_out.push_back({int_value(cooldown_us)});
            return true;
        }
        if (sql.find("SELECT available_quantity_kg, state, next_respawn_game_us, version") !=
            std::string_view::npos) {
            if (params.size() != 1 || params[0].integer != state.node_id)
                return true;
            rows_out.push_back(
                {double_value(state.available), text_value(state.status),
                 state.status == "depleted" ? int_value(state.next_respawn)
                                            : DbValue{},
                 int_value(state.version)});
            return true;
        }
        if (sql.find("AND s.state = 'depleted'") != std::string_view::npos) {
            if (params.size() != 4) {
                error_out = "bad respawn query params";
                return false;
            }
            const auto time = params[1].integer;
            if (params[0].integer == state.run_id &&
                state.status == "depleted" && state.next_respawn <= time &&
                state.runtime_policy == params[2].text) {
                rows_out.push_back(
                    {int_value(state.node_id), text_value(state.stable_key),
                     double_value(state.capacity), int_value(state.version)});
            }
            return true;
        }
        error_out = "unrecognized query";
        return false;
    }

    bool execute(std::string_view sql, const std::vector<DbParam>& params,
                 std::int64_t& last_insert_id_out,
                 std::string& error_out) override {
        ++execute_count;
        last_insert_id_out = 0;
        error_out.clear();
        if (!in_transaction) {
            error_out = "write outside transaction";
            return false;
        }
        if (fail_next_execute) {
            fail_next_execute = false;
            error_out = "injected write failure";
            return false;
        }
        if (sql.find("SET available_quantity_kg = ?, state = ?,") !=
            std::string_view::npos) {
            if (params.size() != 6 || params[3].integer != state.node_id ||
                params[4].integer != state.version ||
                params[5].number != state.available ||
                state.status != "available") {
                error_out = "depletion optimistic predicate mismatch";
                return false;
            }
            state.available = params[0].number;
            state.status = params[1].text;
            state.next_respawn = params[2].kind == DbParam::Kind::Null
                                     ? 0
                                     : params[2].integer;
            ++state.version;
            return true;
        }
        if (sql.find("SET available_quantity_kg = ?, state = 'available'") !=
            std::string_view::npos) {
            if (params.size() != 4 || params[1].integer != state.node_id ||
                params[3].integer != state.version ||
                state.status != "depleted" ||
                state.next_respawn > params[2].integer) {
                error_out = "respawn optimistic predicate mismatch";
                return false;
            }
            state.available = params[0].number;
            state.status = "available";
            state.next_respawn = 0;
            ++state.version;
            return true;
        }
        error_out = "unrecognized execute";
        return false;
    }

    std::int64_t cooldown_us{604800000000LL};
    bool in_transaction{false};
    bool fail_next_execute{false};
    std::size_t begin_count{0};
    std::size_t commit_count{0};
    std::size_t rollback_count{0};
    std::size_t query_count{0};
    std::size_t execute_count{0};
    State backup;
};

int failures = 0;
int checks = 0;

void check(bool condition, std::string_view message) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

void run_tests() {
    using kepler::asteroids::DepletionResult;
    using kepler::asteroids::MiningStateService;
    using kepler::asteroids::RespawnResult;

    FakeConnection connection;
    MiningStateService service(connection);
    DepletionResult depletion;
    RespawnResult respawn;
    std::string error;

    const auto begins_before_invalid = connection.begin_count;
    check(!service.deplete(7, connection.state.stable_key, -1.0, 0,
                           depletion, error),
          "negative depletion is rejected");
    check(connection.begin_count == begins_before_invalid,
          "invalid amount is rejected before transaction begin");
    check(!service.deplete(7, connection.state.stable_key,
                           std::numeric_limits<double>::quiet_NaN(), 0,
                           depletion, error),
          "NaN depletion is rejected");
    check(!service.deplete(7, connection.state.stable_key, 1.0, -1,
                           depletion, error),
          "negative game time is rejected");

    check(service.deplete(7, connection.state.stable_key, 40.0, 100,
                          depletion, error),
          "partial depletion succeeds");
    check(!depletion.depleted && depletion.available_quantity_kg == 60.0 &&
              depletion.version == 1 && depletion.next_respawn_game_us == 0,
          "partial depletion changes quantity/version but schedules no respawn");
    check(!service.deplete(7, connection.state.stable_key, 70.0, 200,
                           depletion, error),
          "overdraw is rejected");
    check(connection.state.available == 60.0 && connection.state.version == 1,
          "overdraw leaves state unchanged");

    check(service.deplete(7, connection.state.stable_key, 60.0, 1000,
                          depletion, error),
          "exhausting depletion succeeds");
    check(depletion.depleted && depletion.available_quantity_kg == 0.0 &&
              depletion.version == 2 &&
              depletion.next_respawn_game_us ==
                  1000 + connection.cooldown_us,
          "exhaustion schedules the fixed game-time cooldown");
    check(!service.deplete(7, connection.state.stable_key, 1.0, 2000,
                           depletion, error),
          "already depleted node rejects more depletion");

    check(service.respawn_due(7, depletion.next_respawn_game_us - 1, 16,
                              respawn, error),
          "respawn before deadline succeeds without changing nodes");
    check(respawn.nodes_respawned == 0 && connection.state.version == 2,
          "node remains depleted before deadline");
    check(service.respawn_due(7, depletion.next_respawn_game_us, 16,
                              respawn, error),
          "due node respawn succeeds");
    check(respawn.nodes_respawned == 1 &&
              respawn.stable_keys ==
                  std::vector<std::string>{connection.state.stable_key} &&
              connection.state.available == connection.state.capacity &&
              connection.state.status == "available" &&
              connection.state.next_respawn == 0 &&
              connection.state.version == 3,
          "respawn restores exactly capacity and increments version");
    check(service.respawn_due(7, depletion.next_respawn_game_us, 16,
                              respawn, error),
          "repeated respawn request succeeds");
    check(respawn.nodes_respawned == 0 && connection.state.version == 3 &&
              connection.state.available == connection.state.capacity,
          "repeat does not duplicate quantity");

    const auto old_version = connection.state.version;
    connection.fail_next_execute = true;
    check(!service.deplete(7, connection.state.stable_key, 10.0, 5000,
                           depletion, error),
          "injected database write failure is returned");
    check(connection.state.version == old_version &&
              connection.state.available == connection.state.capacity &&
              !connection.in_transaction,
          "failed write rolls back all runtime mutation");
}

} // namespace

int main() {
    run_tests();
    std::cout << "kepler_validation_asteroid_mining_state: " << checks
              << " checks, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}
