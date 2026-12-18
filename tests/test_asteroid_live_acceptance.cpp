#include "asteroids/asteroid_apply.hpp"
#include "asteroids/mining_state.hpp"
#include "asteroids/position_projection.hpp"
#include "catalog/sdk_connection.hpp"
#include "db/db_config.hpp"

#include <hisha/database/mariadb/MariaDbProvider.hpp>

#include <barrier>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using kepler::catalog::DbParam;
using kepler::catalog::DbValue;
using kepler::catalog::ICatalogConnection;
using kepler::catalog::SdkCatalogConnection;
using kepler::asteroids::ApplyReport;
using kepler::asteroids::ApplyRequest;
using kepler::asteroids::DepletionResult;
using kepler::asteroids::MiningStateService;
using kepler::asteroids::RespawnResult;
using hisha::database::IConnection;
using hisha::database::IConnectionFactory;

struct Database final {
    std::unique_ptr<IConnectionFactory> factory;
    std::unique_ptr<IConnection> connection;
    std::unique_ptr<SdkCatalogConnection> adapter;

    ~Database() {
        adapter.reset();
        if (connection) connection->close();
        connection.reset();
        factory.reset();
    }
};

struct Environment final {
    kepler::db::EnvVarNames names{kepler::db::development_env_names()};
    std::optional<hisha::database::ConnectionOptions> options;
    std::string error;

    Environment() : options(kepler::db::connection_options_from_env(
                     names, error)) {}
};

struct UnknownCommitConnection final : ICatalogConnection {
    explicit UnknownCommitConnection(ICatalogConnection& inner) : inner_(inner) {}

    bool execute(std::string_view sql, const std::vector<DbParam>& params,
                 std::int64_t& id, std::string& error) override {
        return inner_.execute(sql, params, id, error);
    }
    bool query(std::string_view sql, const std::vector<DbParam>& params,
               std::vector<std::vector<DbValue>>& rows,
               std::string& error) override {
        return inner_.query(sql, params, rows, error);
    }
    bool begin(std::string& error) override { return inner_.begin(error); }
    bool commit(std::string& error) override {
        if (!inner_.commit(error)) return false;
        error = "injected transport loss after successful commit";
        return false;
    }
    bool rollback(std::string& error) override {
        return inner_.rollback(error);
    }

private:
    ICatalogConnection& inner_;
};

std::unique_ptr<Database> open_database(const Environment& environment,
                                        std::string& error_out) {
    if (!environment.options) {
        error_out = environment.error;
        return nullptr;
    }
    auto database = std::make_unique<Database>();
    database->factory = hisha::database::mariadb::create_factory();
    kepler::db::EnvironmentCredentialSource credentials(
        environment.names.password);
    auto connected = database->factory->connect(
        *environment.options, hisha::database::DatabaseLimits{}, credentials);
    if (!connected) {
        error_out = "database connection failed: " +
                    connected.error().safe_message;
        return nullptr;
    }
    database->connection = std::move(connected).value();
    database->adapter =
        std::make_unique<SdkCatalogConnection>(*database->connection);
    return database;
}

bool query(ICatalogConnection& connection, std::string_view sql,
           const std::vector<DbParam>& params,
           std::vector<std::vector<DbValue>>& rows, std::string& error) {
    return connection.query(sql, params, rows, error);
}

bool execute(ICatalogConnection& connection, std::string_view sql,
             const std::vector<DbParam>& params, std::string& error) {
    std::int64_t ignored_id = 0;
    return connection.execute(sql, params, ignored_id, error);
}

bool scalar_integer(ICatalogConnection& connection, std::string_view sql,
                    const std::vector<DbParam>& params,
                    std::int64_t& value_out, std::string& error) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection, sql, params, rows, error) || rows.size() != 1 ||
        rows[0].size() != 1 ||
        rows[0][0].kind != DbValue::Kind::Integer) {
        if (error.empty()) error = "expected one integer result";
        return false;
    }
    value_out = rows[0][0].integer;
    return true;
}

bool scalar_text(ICatalogConnection& connection, std::string_view sql,
                 const std::vector<DbParam>& params, std::string& value_out,
                 std::string& error) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection, sql, params, rows, error) || rows.size() != 1 ||
        rows[0].size() != 1 || rows[0][0].kind != DbValue::Kind::Text) {
        if (error.empty()) error = "expected one text result";
        return false;
    }
    value_out = rows[0][0].text;
    return true;
}

bool check(bool condition, std::string_view label, std::string_view detail,
           int& failures) {
    std::cout << (condition ? "PASS " : "FAIL ") << label;
    if (!detail.empty()) std::cout << ": " << detail;
    std::cout << '\n';
    if (!condition) ++failures;
    return condition;
}

bool zero_asteroid_state(ICatalogConnection& connection, std::string& error) {
    static constexpr std::string_view queries[] = {
        "SELECT COUNT(*) FROM asteroid_generation_runs",
        "SELECT COUNT(*) FROM asteroid_generation_batches",
        "SELECT COUNT(*) FROM asteroid_system_completions",
        "SELECT COUNT(*) FROM asteroid_fields",
        "SELECT COUNT(*) FROM asteroid_resource_pockets",
        "SELECT COUNT(*) FROM asteroid_mineable_nodes",
        "SELECT COUNT(*) FROM asteroid_node_runtime_state",
        "SELECT COUNT(*) FROM generation_runs WHERE generator_key = "
        "'asteroid-fields'"};
    for (const auto sql : queries) {
        std::int64_t count = -1;
        if (!scalar_integer(connection, sql, {}, count, error) || count != 0) {
            if (error.empty()) error = "unexpected pre-existing asteroid rows";
            return false;
        }
    }
    return true;
}

bool run_preview(ICatalogConnection& connection, const ApplyRequest& request,
                 ApplyReport& report_out, std::string& error_out) {
    ApplyRequest preview = request;
    preview.apply_authorized = false;
    preview.approved_batch_hash.clear();
    report_out = kepler::asteroids::apply_asteroid_batch(connection, preview);
    error_out = report_out.error;
    return error_out.empty();
}

bool expect_transaction_rejection(ICatalogConnection& connection,
                                  std::string_view sql,
                                  const std::vector<DbParam>& params,
                                  std::string_view label, int& failures) {
    std::string error;
    if (!connection.begin(error)) {
        return check(false, label, "could not begin isolated probe", failures);
    }
    const bool unexpectedly_executed =
        execute(connection, sql, params, error);
    std::string rollback_error;
    const bool rolled_back = connection.rollback(rollback_error);
    const bool rejected = !unexpectedly_executed && !error.empty();
    return check(rejected && rolled_back, label,
                 rejected ? "statement rejected and transaction rolled back"
                          : (unexpectedly_executed
                                 ? "invalid statement unexpectedly succeeded"
                                 : error + "; rollback=" + rollback_error),
                 failures);
}

bool schema_constraint_acceptance(ICatalogConnection& connection,
                                   int& failures) {
    std::string error;
    std::vector<std::vector<DbValue>> fields;
    if (!query(connection,
               "SELECT asteroid_field_id, stable_key, host_body_id "
               "FROM asteroid_fields ORDER BY asteroid_field_id LIMIT 2",
               {}, fields, error) ||
        fields.size() != 2 || fields[0].size() != 3 ||
        fields[1].size() != 3 ||
        fields[0][0].kind != DbValue::Kind::Integer ||
        fields[0][1].kind != DbValue::Kind::Text ||
        fields[0][2].kind != DbValue::Kind::Integer ||
        fields[1][1].kind != DbValue::Kind::Text) {
        return check(false, "V012 constraint fixture", error, failures);
    }
    const auto field_id = fields[0][0].integer;
    const auto host_id = fields[0][2].integer;
    const auto duplicate_key = fields[1][1].text;
    const bool duplicate_rejected = expect_transaction_rejection(
        connection,
        "UPDATE asteroid_fields SET stable_key = ? "
        "WHERE asteroid_field_id = ?",
        {DbParam::make_text(duplicate_key), DbParam::make_integer(field_id)},
        "V012 duplicate natural key rejected", failures);
    const bool missing_host_rejected = expect_transaction_rejection(
        connection,
        "UPDATE asteroid_fields SET host_body_id = ? "
        "WHERE asteroid_field_id = ?",
        {DbParam::make_integer(INT64_MAX), DbParam::make_integer(field_id)},
        "V012 missing host FK rejected", failures);
    const bool invalid_zone_rejected = expect_transaction_rejection(
        connection,
        "UPDATE asteroid_fields SET width_fraction = 0 "
        "WHERE asteroid_field_id = ?",
        {DbParam::make_integer(field_id)},
        "V012 invalid field zone CHECK rejected", failures);

    std::vector<std::vector<DbValue>> runtime;
    if (!query(connection,
               "SELECT asteroid_node_id FROM asteroid_node_runtime_state "
               "ORDER BY asteroid_node_id LIMIT 1",
               {}, runtime, error) ||
        runtime.size() != 1 || runtime[0].size() != 1 ||
        runtime[0][0].kind != DbValue::Kind::Integer) {
        return check(false, "V012 runtime constraint fixture", error, failures);
    }
    const bool invalid_runtime_rejected = expect_transaction_rejection(
        connection,
        "UPDATE asteroid_node_runtime_state SET available_quantity_kg = -1 "
        "WHERE asteroid_node_id = ?",
        {DbParam::make_integer(runtime[0][0].integer)},
        "V012 negative runtime quantity CHECK rejected", failures);

    std::vector<std::vector<DbValue>> unchanged;
    const bool identity_unchanged =
        query(connection,
              "SELECT host_body_id FROM asteroid_fields "
              "WHERE asteroid_field_id = ?",
              {DbParam::make_integer(field_id)}, unchanged, error) &&
        unchanged.size() == 1 && unchanged[0].size() == 1 &&
        unchanged[0][0].kind == DbValue::Kind::Integer &&
        unchanged[0][0].integer == host_id;
    check(identity_unchanged, "V012 rollback probe preservation",
          "field host identity unchanged after all negative probes", failures);
    return duplicate_rejected && missing_host_rejected &&
           invalid_zone_rejected && invalid_runtime_rejected &&
           identity_unchanged;
}

void apply_worker(const Environment& environment, const ApplyRequest& request,
                  std::barrier<>& gate, ApplyReport& report,
                  std::string& error) {
    auto database = open_database(environment, error);
    gate.arrive_and_wait();
    if (!database) return;
    report = kepler::asteroids::apply_asteroid_batch(*database->adapter, request);
}

void deplete_worker(const Environment& environment, std::int64_t run_id,
                    const std::string& node_key, double amount,
                    std::barrier<>& gate, bool& succeeded, std::string& error) {
    auto database = open_database(environment, error);
    gate.arrive_and_wait();
    if (!database) return;
    MiningStateService service(*database->adapter);
    DepletionResult result;
    succeeded = service.deplete(run_id, node_key, amount, 1000, result, error);
}

bool check_changed_prior_identity(ICatalogConnection& connection,
                                  const ApplyRequest& request,
                                  std::string_view select_sql,
                                  std::string_view update_sql,
                                  std::string_view expected_error,
                                  std::string_view label, int& failures) {
    std::string error;
    if (!connection.begin(error)) {
        check(false, label, "could not begin isolated mutation transaction",
              failures);
        return false;
    }
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection, select_sql, {}, rows, error) || rows.size() != 1 ||
        rows[0].size() != 1 ||
        rows[0][0].kind != DbValue::Kind::Integer) {
        std::string rollback_error;
        connection.rollback(rollback_error);
        check(false, label, "could not identify prior-stage row", failures);
        return false;
    }
    const auto id = rows[0][0].integer;
    if (!execute(connection, update_sql, {DbParam::make_integer(id)}, error)) {
        std::string rollback_error;
        connection.rollback(rollback_error);
        check(false, label, "could not apply isolated mutation", failures);
        return false;
    }
    ApplyRequest preview = request;
    preview.apply_authorized = false;
    preview.approved_batch_hash.clear();
    const auto report =
        kepler::asteroids::apply_asteroid_batch(connection, preview);
    std::string rollback_error;
    const bool rolled_back = connection.rollback(rollback_error);
    const bool rejected =
        !report.error.empty() &&
        report.error.find(expected_error) != std::string::npos;
    return check(rolled_back && rejected, label,
                 rolled_back ? report.error : rollback_error, failures);
}

bool existing_data_acceptance(ICatalogConnection& connection, int& failures) {
    std::string error;
    std::vector<std::vector<DbValue>> runs;
    if (!query(connection,
               "SELECT asteroid_run_id, completed_through, requested_target, "
               "status FROM asteroid_generation_runs",
               {}, runs, error) ||
        runs.size() != 1 || runs[0].size() != 4 ||
        runs[0][0].kind != DbValue::Kind::Integer ||
        runs[0][1].kind != DbValue::Kind::Integer ||
        runs[0][2].kind != DbValue::Kind::Integer ||
        runs[0][3].kind != DbValue::Kind::Text) {
        return check(false, "completed asteroid run", error, failures);
    }
    const auto run_id = runs[0][0].integer;
    const auto through = runs[0][1].integer;
    const auto target = runs[0][2].integer;
    const bool completed =
        through == target && runs[0][3].text == "completed";
    check(completed, "completed asteroid run",
          "completed_through=" + std::to_string(through) +
              " requested_target=" + std::to_string(target) +
              " status=" + runs[0][3].text,
          failures);

    std::int64_t completions = -1;
    std::int64_t fields = -1;
    std::int64_t pockets = -1;
    std::int64_t nodes = -1;
    std::int64_t runtime = -1;
    if (!scalar_integer(connection,
                        "SELECT COUNT(*) FROM asteroid_system_completions "
                        "WHERE asteroid_run_id = ?",
                        {DbParam::make_integer(run_id)}, completions, error) ||
        !scalar_integer(connection,
                        "SELECT COUNT(*) FROM asteroid_fields "
                        "WHERE asteroid_run_id = ?",
                        {DbParam::make_integer(run_id)}, fields, error) ||
        !scalar_integer(connection,
                        "SELECT COUNT(*) FROM asteroid_resource_pockets p "
                        "JOIN asteroid_fields f USING (asteroid_field_id) "
                        "WHERE f.asteroid_run_id = ?",
                        {DbParam::make_integer(run_id)}, pockets, error) ||
        !scalar_integer(connection,
                        "SELECT COUNT(*) FROM asteroid_mineable_nodes "
                        "WHERE asteroid_run_id = ?",
                        {DbParam::make_integer(run_id)}, nodes, error) ||
        !scalar_integer(connection,
                        "SELECT COUNT(*) FROM asteroid_node_runtime_state s "
                        "JOIN asteroid_mineable_nodes n USING (asteroid_node_id) "
                        "WHERE n.asteroid_run_id = ?",
                        {DbParam::make_integer(run_id)}, runtime, error)) {
        return check(false, "persisted asteroid counts", error, failures);
    }
    const bool counts_match =
        completions == through && fields > 0 && pockets > 0 && nodes > 0 &&
        nodes == runtime;
    check(counts_match, "persisted asteroid counts",
          "systems=" + std::to_string(completions) +
              " fields=" + std::to_string(fields) +
              " pockets=" + std::to_string(pockets) +
              " nodes=" + std::to_string(nodes) +
              " runtime=" + std::to_string(runtime),
          failures);

    std::int64_t invalid_fields = -1;
    std::int64_t invalid_nodes = -1;
    if (!scalar_integer(
            connection,
            "SELECT COUNT(*) FROM (SELECT f.asteroid_field_id, "
            "COUNT(n.asteroid_node_id) AS node_count "
            "FROM asteroid_fields f LEFT JOIN asteroid_mineable_nodes n "
            "USING (asteroid_field_id) WHERE f.asteroid_run_id = ? "
            "GROUP BY f.asteroid_field_id "
            "HAVING node_count < 10 OR node_count > 50) invalid_fields",
            {DbParam::make_integer(run_id)}, invalid_fields, error) ||
        !scalar_integer(
            connection,
            "SELECT COUNT(*) FROM asteroid_mineable_nodes n "
            "JOIN asteroid_node_runtime_state s USING (asteroid_node_id) "
            "WHERE n.asteroid_run_id = ? AND "
            "(s.available_quantity_kg < 0 OR "
            "s.available_quantity_kg > n.initial_quantity_kg OR "
            "(s.state = 'depleted' AND "
            "(s.available_quantity_kg <> 0 OR s.next_respawn_game_us IS NULL)))",
            {DbParam::make_integer(run_id)}, invalid_nodes, error)) {
        return check(false, "field/node invariants", error, failures);
    }
    check(invalid_fields == 0 && invalid_nodes == 0,
          "field/node invariants",
          "invalid_fields=" + std::to_string(invalid_fields) +
              " invalid_runtime_rows=" + std::to_string(invalid_nodes),
          failures);

    std::vector<std::vector<DbValue>> representative;
    if (!query(connection,
               "SELECT stable_key FROM asteroid_mineable_nodes "
               "WHERE asteroid_run_id = ? ORDER BY stable_key LIMIT 1",
               {DbParam::make_integer(run_id)}, representative, error) ||
        representative.size() != 1 || representative[0].size() != 1 ||
        representative[0][0].kind != DbValue::Kind::Text) {
        return check(false, "representative node", error, failures);
    }
    const std::string node_key = representative[0][0].text;
    const std::int64_t representative_times[] = {
        0,
        static_cast<std::int64_t>(
            (2.0 * 365.25 * 86400.0 + 14.0 * 86400.0 + 23.0 * 60.0) *
            1.0e6),
        INT64_MAX};
    for (const auto game_time : representative_times) {
        kepler::sim::Vec3d position;
        if (!kepler::asteroids::load_node_position(
                connection, run_id, node_key, game_time, position, error)) {
            check(false, "bounded node position projection", error, failures);
            return false;
        }
        const bool finite = std::isfinite(position.x) &&
                            std::isfinite(position.y) &&
                            std::isfinite(position.z);
        check(finite, "bounded node position projection",
              "node=" + node_key + " game_time_us=" +
                  std::to_string(game_time),
              failures);
        if (!finite) return false;
        std::cout << "position game_time_us=" << game_time << " xyz_m="
                  << position.x << ',' << position.y << ',' << position.z
                  << '\n';
    }

    std::vector<std::vector<DbValue>> runtime_before;
    if (!query(connection,
               "SELECT s.available_quantity_kg, s.state, "
               "s.next_respawn_game_us, s.version "
               "FROM asteroid_mineable_nodes n "
               "JOIN asteroid_node_runtime_state s "
               "USING (asteroid_node_id) "
               "WHERE n.asteroid_run_id = ? AND n.stable_key = ?",
               {DbParam::make_integer(run_id), DbParam::make_text(node_key)},
               runtime_before, error) ||
        runtime_before.size() != 1 || runtime_before[0].size() != 4 ||
        runtime_before[0][0].kind != DbValue::Kind::Double ||
        runtime_before[0][1].kind != DbValue::Kind::Text ||
        runtime_before[0][3].kind != DbValue::Kind::Integer) {
        return check(false, "depleted-node projection fixture", error, failures);
    }
    if (!connection.begin(error)) {
        return check(false, "depleted-node projection transaction", error,
                     failures);
    }
    bool depleted = execute(
        connection,
        "UPDATE asteroid_node_runtime_state SET available_quantity_kg = 0, "
        "state = 'depleted', next_respawn_game_us = 0, version = version + 1 "
        "WHERE asteroid_node_id = (SELECT asteroid_node_id "
        "FROM asteroid_mineable_nodes WHERE asteroid_run_id = ? "
        "AND stable_key = ?)",
        {DbParam::make_integer(run_id), DbParam::make_text(node_key)}, error);
    std::vector<std::vector<DbValue>> depleted_row;
    depleted = depleted &&
               query(connection,
                     "SELECT s.state FROM asteroid_mineable_nodes n "
                     "JOIN asteroid_node_runtime_state s "
                     "USING (asteroid_node_id) "
                     "WHERE n.asteroid_run_id = ? AND n.stable_key = ?",
                     {DbParam::make_integer(run_id),
                      DbParam::make_text(node_key)},
                     depleted_row, error) &&
               depleted_row.size() == 1 && depleted_row[0].size() == 1 &&
               depleted_row[0][0].kind == DbValue::Kind::Text &&
               depleted_row[0][0].text == "depleted";
    kepler::sim::Vec3d depleted_position;
    const bool projected_while_depleted =
        depleted && kepler::asteroids::load_node_position(
                        connection, run_id, node_key, 0,
                        depleted_position, error) &&
        std::isfinite(depleted_position.x) &&
        std::isfinite(depleted_position.y) &&
        std::isfinite(depleted_position.z);
    std::string rollback_error;
    const bool rolled_back = connection.rollback(rollback_error);
    check(projected_while_depleted && rolled_back,
          "bounded node projection while runtime state is depleted",
          projected_while_depleted ? "projection finite; transaction rolled back"
                                   : error + "; rollback=" + rollback_error,
          failures);
    if (!projected_while_depleted || !rolled_back) return false;

    std::vector<std::vector<DbValue>> runtime_after;
    const bool restored =
        query(connection,
              "SELECT s.available_quantity_kg, s.state, "
              "s.next_respawn_game_us, s.version "
              "FROM asteroid_mineable_nodes n "
              "JOIN asteroid_node_runtime_state s "
              "USING (asteroid_node_id) "
              "WHERE n.asteroid_run_id = ? AND n.stable_key = ?",
              {DbParam::make_integer(run_id), DbParam::make_text(node_key)},
              runtime_after, error) &&
        runtime_after.size() == 1 && runtime_after[0].size() == 4 &&
        runtime_after[0][0].kind == runtime_before[0][0].kind &&
        runtime_after[0][0].number == runtime_before[0][0].number &&
        runtime_after[0][1].kind == runtime_before[0][1].kind &&
        runtime_after[0][1].text == runtime_before[0][1].text &&
        runtime_after[0][2].kind == runtime_before[0][2].kind &&
        (runtime_after[0][2].kind != DbValue::Kind::Integer ||
         runtime_after[0][2].integer == runtime_before[0][2].integer) &&
        runtime_after[0][3].kind == runtime_before[0][3].kind &&
        runtime_after[0][3].integer == runtime_before[0][3].integer;
    check(restored, "depleted-node projection leaves runtime state unchanged",
          error, failures);
    if (!restored) return false;

    return schema_constraint_acceptance(connection, failures);
}

bool mining_acceptance(const Environment& environment,
                       ICatalogConnection& connection,
                       std::int64_t run_id, int& failures) {
    std::string error;
    std::vector<std::vector<DbValue>> node_rows;
    if (!query(connection,
               "SELECT n.stable_key, n.initial_quantity_kg, n.canonical_hash, "
               "f.canonical_hash, p.canonical_hash "
               "FROM asteroid_mineable_nodes n "
               "JOIN asteroid_fields f ON f.asteroid_field_id = n.asteroid_field_id "
               "JOIN asteroid_resource_pockets p "
               "ON p.asteroid_pocket_id = n.asteroid_pocket_id "
               "WHERE n.asteroid_run_id = ? ORDER BY n.stable_key LIMIT 1",
               {DbParam::make_integer(run_id)}, node_rows, error) ||
        node_rows.size() != 1 || node_rows[0].size() != 5 ||
        node_rows[0][0].kind != DbValue::Kind::Text ||
        node_rows[0][1].kind != DbValue::Kind::Double ||
        node_rows[0][2].kind != DbValue::Kind::Text ||
        node_rows[0][3].kind != DbValue::Kind::Text ||
        node_rows[0][4].kind != DbValue::Kind::Text) {
        check(false, "mining node fixture", error, failures);
        return false;
    }
    const std::string node_key = node_rows[0][0].text;
    const double capacity = node_rows[0][1].number;
    const std::string node_hash = node_rows[0][2].text;
    const std::string field_hash = node_rows[0][3].text;
    const std::string pocket_hash = node_rows[0][4].text;
    check(std::isfinite(capacity) && capacity > 0.0, "positive node capacity",
          node_key, failures);

    std::barrier gate(3);
    bool success[2]{false, false};
    std::string errors[2];
    std::thread first(deplete_worker, std::cref(environment), run_id,
                      std::cref(node_key), capacity * 0.6,
                      std::ref(gate), std::ref(success[0]),
                      std::ref(errors[0]));
    std::thread second(deplete_worker, std::cref(environment), run_id,
                       std::cref(node_key), capacity * 0.6,
                       std::ref(gate), std::ref(success[1]),
                       std::ref(errors[1]));
    gate.arrive_and_wait();
    first.join();
    second.join();
    const bool one_success = success[0] != success[1];
    check(one_success, "concurrent depletion serialization",
          one_success ? "one 60% depletion accepted; the competing overdraw refused"
                      : errors[0] + " / " + errors[1],
          failures);
    if (!one_success) return false;

    const std::string winner_error = success[0] ? errors[0] : errors[1];
    check(winner_error.empty(), "depletion worker outcome", winner_error,
          failures);
    std::vector<std::vector<DbValue>> current;
    if (!query(connection,
               "SELECT available_quantity_kg, state, next_respawn_game_us "
               "FROM asteroid_node_runtime_state s "
               "JOIN asteroid_mineable_nodes n USING (asteroid_node_id) "
               "WHERE n.asteroid_run_id = ? AND n.stable_key = ?",
               {DbParam::make_integer(run_id), DbParam::make_text(node_key)},
               current, error) ||
        current.size() != 1 || current[0].size() != 3 ||
        current[0][0].kind != DbValue::Kind::Double ||
        current[0][1].kind != DbValue::Kind::Text ||
        current[0][1].text != "available" ||
        current[0][2].kind != DbValue::Kind::Null) {
        check(false, "runtime quantity after concurrent depletion", error,
              failures);
        return false;
    }
    const double remaining = current[0][0].number;
    const bool bounded_remaining =
        std::abs(remaining - capacity * 0.4) <= capacity * 1.0e-12;
    check(bounded_remaining, "no concurrent overdraw", node_key, failures);

    MiningStateService service(connection);
    DepletionResult depleted;
    if (!service.deplete(run_id, node_key, remaining, 2000, depleted, error)) {
        check(false, "final depletion", error, failures);
        return false;
    }
    check(depleted.depleted &&
              depleted.next_respawn_game_us == 604800002000LL,
          "game-time cooldown deadline",
          std::to_string(depleted.next_respawn_game_us), failures);

    RespawnResult respawn;
    if (!service.respawn_due(run_id, depleted.next_respawn_game_us - 1, 16,
                             respawn, error)) {
        check(false, "early respawn probe", error, failures);
        return false;
    }
    check(respawn.nodes_respawned == 0, "not respawned before deadline", "",
          failures);
    if (!service.respawn_due(run_id, depleted.next_respawn_game_us, 16,
                             respawn, error)) {
        check(false, "due respawn", error, failures);
        return false;
    }
    check(respawn.nodes_respawned == 1 &&
              respawn.stable_keys.front() == node_key,
          "due node restored once", node_key, failures);
    if (!service.respawn_due(run_id, depleted.next_respawn_game_us, 16,
                             respawn, error)) {
        check(false, "idempotent respawn", error, failures);
        return false;
    }
    check(respawn.nodes_respawned == 0, "respawn retry is idempotent", "",
          failures);

    std::vector<std::vector<DbValue>> hashes;
    if (!query(connection,
               "SELECT n.canonical_hash, f.canonical_hash, p.canonical_hash "
               "FROM asteroid_mineable_nodes n "
               "JOIN asteroid_fields f ON f.asteroid_field_id = n.asteroid_field_id "
               "JOIN asteroid_resource_pockets p "
               "ON p.asteroid_pocket_id = n.asteroid_pocket_id "
               "WHERE n.asteroid_run_id = ? AND n.stable_key = ?",
               {DbParam::make_integer(run_id), DbParam::make_text(node_key)},
               hashes, error) ||
        hashes.size() != 1 || hashes[0].size() != 3 ||
        hashes[0][0].kind != DbValue::Kind::Text ||
        hashes[0][1].kind != DbValue::Kind::Text ||
        hashes[0][2].kind != DbValue::Kind::Text) {
        check(false, "immutable hash reload", error, failures);
        return false;
    }
    const bool immutable =
        hashes[0][0].text == node_hash && hashes[0][1].text == field_hash &&
        hashes[0][2].text == pocket_hash;
    check(immutable, "mining preserves immutable definitions", node_key,
          failures);

    DepletionResult invalid;
    const bool invalid_rejected =
        !service.deplete(run_id, node_key, -1.0, 3000, invalid, error);
    check(invalid_rejected, "negative depletion rejected", error, failures);
    const bool overdraw_rejected =
        !service.deplete(run_id, node_key, capacity + 1.0, 3000, invalid,
                         error);
    check(overdraw_rejected, "overdraw after respawn rejected", error,
          failures);
    return true;
}

} // namespace

int main(int argc, char** argv) {
    const bool verify_existing =
        argc == 2 && std::string_view(argv[1]) == "--verify-existing";
    if (argc > 2 || (argc == 2 && !verify_existing)) {
        std::cerr << "usage: kepler_validation_asteroid_live [--verify-existing]\n";
        return EXIT_FAILURE;
    }
    Environment environment;
    int failures = 0;
    if (!environment.options) {
        std::cerr << "asteroid live acceptance: " << environment.error << '\n';
        return EXIT_FAILURE;
    }
    if (environment.options->database != "kepler1007" ||
        environment.options->host != "127.0.0.1") {
        std::cerr << "asteroid live acceptance: refusing non-local kepler1007\n";
        return EXIT_FAILURE;
    }
    std::string error;
    auto database = open_database(environment, error);
    if (!database) {
        std::cerr << "asteroid live acceptance: " << error << '\n';
        return EXIT_FAILURE;
    }
    std::string connected_database;
    if (!scalar_text(*database->adapter, "SELECT DATABASE()", {},
                     connected_database, error) ||
        connected_database != "kepler1007") {
        std::cerr << "asteroid live acceptance: connected database guard failed\n";
        return EXIT_FAILURE;
    }
    check(true, "local database identity", "kepler1007@127.0.0.1", failures);
    if (verify_existing) {
        existing_data_acceptance(*database->adapter, failures);
        if (failures != 0) {
            std::cerr << "asteroid live acceptance: " << failures
                      << " read-only check(s) failed\n";
            return EXIT_FAILURE;
        }
        std::cout << "ASTEROID EXISTING-DATA ACCEPTANCE PASS\n";
        return EXIT_SUCCESS;
    }
    if (!zero_asteroid_state(*database->adapter, error)) {
        std::cerr << "asteroid live acceptance: requires a fresh V012 database "
                     "without asteroid rows: "
                  << error << '\n';
        return EXIT_FAILURE;
    }
    check(true, "fresh asteroid tables", "all V012 asteroid tables empty",
          failures);

    ApplyRequest request;
    request.target_system_count = 1101;
    request.batch_size = 64;
    ApplyReport preview;
    if (!run_preview(*database->adapter, request, preview, error)) {
        std::cerr << "asteroid live acceptance: initial preview failed: "
                  << error << '\n';
        return EXIT_FAILURE;
    }
    check(preview.first_ordinal == 1 && preview.last_ordinal == 64 &&
              preview.systems_evaluated == 64,
          "initial approved batch shape", "ordinals 1-64", failures);

    ApplyRequest wrong_approval = request;
    wrong_approval.apply_authorized = true;
    wrong_approval.approved_batch_hash = std::string(64, '0');
    const auto wrong_approval_report =
        kepler::asteroids::apply_asteroid_batch(*database->adapter,
                                                wrong_approval);
    check(wrong_approval_report.error.find(
              "approved batch hash does not match") != std::string::npos,
          "wrong approval refused", wrong_approval_report.error, failures);

    ApplyRequest wrong_seed = request;
    ++wrong_seed.policy.seed;
    wrong_seed.apply_authorized = true;
    wrong_seed.approved_batch_hash = preview.batch_hash;
    const auto wrong_seed_report =
        kepler::asteroids::apply_asteroid_batch(*database->adapter, wrong_seed);
    check(wrong_seed_report.error.find(
              "approved batch hash does not match") != std::string::npos,
          "wrong seed approval refused", wrong_seed_report.error, failures);

    ApplyRequest wrong_policy = request;
    wrong_policy.policy.policy_version += "-negative-test";
    wrong_policy.apply_authorized = true;
    wrong_policy.approved_batch_hash = preview.batch_hash;
    const auto wrong_policy_report =
        kepler::asteroids::apply_asteroid_batch(*database->adapter,
                                                wrong_policy);
    check(wrong_policy_report.error.find(
              "approved batch hash does not match") != std::string::npos,
          "wrong policy approval refused", wrong_policy_report.error, failures);

    check_changed_prior_identity(
        *database->adapter, request,
        "SELECT expansion_id FROM universe_expansions ORDER BY expansion_id "
        "LIMIT 1",
        "UPDATE universe_expansions SET config_identity = REPEAT('0', 64) "
        "WHERE expansion_id = ?",
        "V010 expansion config identity does not recompute",
        "altered V010 identity refused", failures);
    check_changed_prior_identity(
        *database->adapter, request,
        "SELECT population_run_id FROM synthetic_population_runs "
        "ORDER BY population_run_id LIMIT 1",
        "UPDATE synthetic_population_runs SET config_identity = REPEAT('0', 64) "
        "WHERE population_run_id = ?",
        "V011 population policy/constants identity mismatch",
        "altered V011 identity refused", failures);

    ApplyRequest injected_failure = request;
    injected_failure.apply_authorized = true;
    injected_failure.approved_batch_hash = preview.batch_hash;
    injected_failure.fault_after_writes = 3;
    const auto injected_report =
        kepler::asteroids::apply_asteroid_batch(*database->adapter,
                                                injected_failure);
    const bool injected_rollback =
        injected_report.error.find("injected failure") != std::string::npos &&
        !injected_report.committed;
    check(injected_rollback, "mid-batch failure injected",
          injected_report.error, failures);
    error.clear();
    check(zero_asteroid_state(*database->adapter, error),
          "mid-batch transaction rollback", error, failures);

    ApplyRequest approved = request;
    approved.apply_authorized = true;
    approved.approved_batch_hash = preview.batch_hash;
    std::barrier apply_gate(3);
    ApplyReport apply_reports[2];
    std::string apply_errors[2];
    std::thread apply_first(apply_worker, std::cref(environment),
                            std::cref(approved), std::ref(apply_gate),
                            std::ref(apply_reports[0]),
                            std::ref(apply_errors[0]));
    std::thread apply_second(apply_worker, std::cref(environment),
                             std::cref(approved), std::ref(apply_gate),
                             std::ref(apply_reports[1]),
                             std::ref(apply_errors[1]));
    apply_gate.arrive_and_wait();
    apply_first.join();
    apply_second.join();
    const int apply_commits =
        static_cast<int>(apply_reports[0].committed) +
        static_cast<int>(apply_reports[1].committed);
    check(apply_commits == 1, "concurrent apply serialization",
          apply_commits == 1 ? "exactly one transaction committed"
                             : apply_errors[0] + " / " + apply_errors[1],
          failures);

    std::int64_t checkpoint = -1;
    if (!scalar_integer(*database->adapter,
                        "SELECT completed_through FROM asteroid_generation_runs",
                        {}, checkpoint, error)) {
        check(false, "concurrent apply checkpoint", error, failures);
        return EXIT_FAILURE;
    }
    check(checkpoint == 64, "first batch checkpoint", "completed_through=64",
          failures);

    ApplyReport second_preview;
    if (!run_preview(*database->adapter, request, second_preview, error) ||
        second_preview.first_ordinal != 65 ||
        second_preview.last_ordinal != 128) {
        std::cerr << "asteroid live acceptance: resume preview failed: "
                  << error << '\n';
        return EXIT_FAILURE;
    }
    ApplyRequest interrupted = request;
    interrupted.apply_authorized = true;
    interrupted.approved_batch_hash = second_preview.batch_hash;
    interrupted.fault_after_writes = 3;
    const auto interrupted_report =
        kepler::asteroids::apply_asteroid_batch(*database->adapter, interrupted);
    check(interrupted_report.error.find("injected failure") !=
              std::string::npos &&
              !interrupted_report.committed,
          "resumed batch interruption", interrupted_report.error, failures);
    if (!scalar_integer(*database->adapter,
                        "SELECT completed_through FROM asteroid_generation_runs",
                        {}, checkpoint, error)) {
        check(false, "checkpoint after interrupted resume", error, failures);
        return EXIT_FAILURE;
    }
    check(checkpoint == 64, "interrupted resume left checkpoint unchanged",
          "completed_through=64", failures);

    ApplyRequest uncertain = request;
    uncertain.apply_authorized = true;
    uncertain.approved_batch_hash = second_preview.batch_hash;
    UnknownCommitConnection uncertain_connection(*database->adapter);
    const auto uncertain_report =
        kepler::asteroids::apply_asteroid_batch(uncertain_connection, uncertain);
    check(uncertain_report.commit_outcome_unknown,
          "unknown commit surfaced", uncertain_report.error, failures);
    auto reconciliation_database = open_database(environment, error);
    if (!reconciliation_database) {
        std::cerr << "asteroid live acceptance: reconciliation connection "
                     "failed: "
                  << error << '\n';
        return EXIT_FAILURE;
    }
    ApplyReport reconciliation;
    if (!run_preview(*reconciliation_database->adapter, request,
                     reconciliation, error)) {
        std::cerr << "asteroid live acceptance: fresh reconciliation failed: "
                  << error << '\n';
        return EXIT_FAILURE;
    }
    check(reconciliation.first_ordinal == uncertain_report.last_ordinal + 1,
          "fresh-connection commit reconciliation",
          "next preview begins after the committed uncertain batch; no replay",
          failures);

    std::int64_t run_id = -1;
    if (!scalar_integer(*database->adapter,
                        "SELECT asteroid_run_id FROM asteroid_generation_runs",
                        {}, run_id, error)) {
        check(false, "asteroid run lookup", error, failures);
        return EXIT_FAILURE;
    }
    mining_acceptance(environment, *database->adapter, run_id, failures);

    if (failures != 0) {
        std::cerr << "asteroid live acceptance: " << failures
                  << " check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "ASTEROID LIVE ACCEPTANCE PASS; completed_through="
              << reconciliation.first_ordinal - 1
              << "; next_ordinal=" << reconciliation.first_ordinal << '\n';
    return EXIT_SUCCESS;
}
