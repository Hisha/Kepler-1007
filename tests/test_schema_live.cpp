// Kepler-1007 live schema integration test (K1007-003 Phase B, plan §3.2,
// §8 matrix P1–P17 / N1–N25, §6.2 concurrency, §7 binary verification).
//
// CTest name: kepler_schema_live_integration. Registered ONLY when the
// project is deliberately configured with -DKEPLER_ENABLE_SCHEMA_TESTS=ON
// (default OFF) and labeled "schema-live"; it is NEVER registered or run by
// an unrestricted CTest. Actual execution additionally requires the
// owner-authorized development-database environment (KEPLER_DB_* variables;
// owner correction 2026-12-14: `kepler1007` IS the development database,
// former KEPLER_TEST_DB_* / decision D9 void).
//
// HARD GUARDS (before any I/O):
//   - all six KEPLER_DB_* variables must be present (names reported,
//     values never printed);
//   - KEPLER_DB_NAME must be exactly "kepler1007" — any other configured
//     database name is refused before any I/O;
//   - after connecting, SELECT DATABASE() must equal the configured name
//     and must be "kepler1007".
//
// Scope discipline:
//   - migrations run only against kepler1007; the migration files are
//     never modified (checksums are locked once applied);
//   - every fixture row uses designations/keys prefixed "K1007-TEST" (or
//     the singleton clock_id=1 row) and is deleted again by the final
//     cleanup section; cleanup removes ONLY test-generated data and never
//     drops or recreates schema objects;
//   - destructive migration cases (checksum tamper, partial-failure probe)
//     are covered by the deterministic FakeConnection harness in
//     kepler_validation_orbit_rules (N19/N20) and are NEVER exercised
//     against the persistent development schema;
//   - no user/permission/database provisioning happens here.
//
// All checks are explicit result inspections (no assert) and remain active
// in Release. Every bounded wait is deterministic; lock-wait timeouts are
// set per session so a stuck interleave fails rather than hangs.

#include "db/db_cell.hpp"
#include "db/db_config.hpp"
#include "db/migration_runner.hpp"
#include "db/orbit_rules.hpp"
#include "db/universe_store.hpp"

#include <hisha/database/mariadb/MariaDbProvider.hpp>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace kepler::db;
using hisha::database::Cell;
using hisha::database::Error;
using hisha::database::ExecutionInfo;
using hisha::database::IConnection;
using hisha::database::Null;
using hisha::database::Parameter;

int g_checks = 0;
int g_failures = 0;

void report(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

#define CHECK(cond) report(static_cast<bool>(cond), #cond)
// The condition is evaluated (and fully sequenced) before the message
// expression, so messages may safely reference `error` out-parameters that
// the condition's calls write. Passing both directly to report() would
// leave their evaluation order unspecified (stale message text).
#define CHECK_MSG(cond, msg)                                            \
    do {                                                                \
        const bool kepler_cond_ok = static_cast<bool>(cond);            \
        report(kepler_cond_ok, msg);                                    \
    } while (0)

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

// ── Small SQL helpers over the SDK connection contract ─────────────────────

bool exec(IConnection& connection, std::string_view sql,
          const std::vector<Parameter>& params, ExecutionInfo* info_out,
          std::string& error_out) {
    auto prepared = connection.prepare(sql);
    if (!prepared) {
        error_out = "prepare failed: " + error_text(prepared.error());
        return false;
    }
    auto executed = prepared.value()->execute(params);
    if (!executed) {
        error_out = "execute failed: " + error_text(executed.error());
        return false;
    }
    if (info_out != nullptr) {
        *info_out = executed.value();
    }
    return true;
}

// Expects the statement to FAIL and validates its error identity.
// `accepted_sqlstates` lists acceptable SQLSTATE prefixes OR exact MariaDB
// native error codes (e.g. 4025 = CHECK constraint violation, which the
// server surfaces as SQLSTATE 23000 with native_code 4025); empty list = any
// failure acceptable. A statement that succeeds always fails the check.
bool expect_rejected_with_sqlstate(
    IConnection& connection, std::string_view sql,
    const std::vector<Parameter>& params,
    const std::vector<std::string>& accepted_sqlstates,
    const std::string& label) {
    auto prepared = connection.prepare(sql);
    if (!prepared) {
        report(false, label + ": prepare failed: " +
                          error_text(prepared.error()));
        return false;
    }
    auto executed = prepared.value()->execute(params);
    if (executed) {
        report(false, label + ": statement unexpectedly SUCCEEDED");
        return false;
    }
    const std::string state = sqlstate_of(executed.error());
    const std::string native = std::to_string(executed.error().native_code);
    bool accepted = accepted_sqlstates.empty();
    for (const std::string& entry : accepted_sqlstates) {
        if (state.compare(0, entry.size(), entry) == 0 || native == entry) {
            accepted = true;
            break;
        }
    }
    if (!accepted) {
        report(false, label + ": rejected with unexpected sqlstate '" +
                          state + "' (" + error_text(executed.error()) + ")");
        return false;
    }
    report(true, label + ": rejected as expected (sqlstate '" + state +
                   "', native " + native + ")");
    return true;
}

using Row = std::vector<Cell>;

bool query(IConnection& connection, std::string_view sql,
           const std::vector<Parameter>& params, std::vector<Row>& rows_out,
           std::string& error_out) {
    rows_out.clear();
    auto prepared = connection.prepare(sql);
    if (!prepared) {
        error_out = "prepare failed: " + error_text(prepared.error());
        return false;
    }
    auto result = prepared.value()->query(params);
    if (!result) {
        error_out = "query failed: " + error_text(result.error());
        return false;
    }
    auto& rows = result.value();
    for (;;) {
        auto next = rows->next();
        if (!next) {
            error_out = "iteration failed: " + error_text(next.error());
            return false;
        }
        if (!next.value()) {
            break;
        }
        Row row;
        const auto& columns = rows->columns();
        row.reserve(columns.size());
        for (std::size_t c = 0; c < columns.size(); ++c) {
            auto cell = rows->cell(c);
            if (!cell) {
                error_out = "cell read failed: " + error_text(cell.error());
                return false;
            }
            Cell value = std::move(cell).value();
            // The provider returns binary-collated text columns (the schema's
            // ascii_bin identifiers) as Bytes; normalize them here so every
            // downstream cell helper sees plain std::string text.
            normalize_binary_text_cell(value);
            row.push_back(std::move(value));
        }
        rows_out.push_back(std::move(row));
    }
    return true;
}

bool cell_u64(const Cell& cell, std::uint64_t& out) {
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

bool cell_i64(const Cell& cell, std::int64_t& out) {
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

bool cell_f64(const Cell& cell, double& out) {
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

const std::string* cell_string(const Cell& cell) {
    return std::get_if<std::string>(&cell);
}

bool cell_is_null(const Cell& cell) { return std::get_if<Null>(&cell) != nullptr; }

std::uint64_t query_count(IConnection& connection, std::string_view sql,
                          const std::vector<Parameter>& params,
                          std::string& error_out) {
    std::vector<Row> rows;
    if (!query(connection, sql, params, rows, error_out) || rows.empty()) {
        error_out = "count query returned nothing";
        return 0;
    }
    std::uint64_t count = 0;
    if (!cell_u64(rows[0][0], count)) {
        error_out = "count cell has an unexpected type";
        return 0;
    }
    return count;
}

// ── Migration adapter over the live connection ─────────────────────────────

class LiveMigrationConnection final : public IMigrationConnection {
public:
    explicit LiveMigrationConnection(IConnection& connection)
        : connection_(&connection) {}

    bool execute(const std::string& sql, std::string& failure_out) override {
        std::string error;
        if (!exec(*connection_, sql, {}, nullptr, error)) {
            failure_out = error;
            return false;
        }
        return true;
    }

    bool load_history(std::vector<MigrationHistoryRow>& out_rows,
                      std::string& error_out) override {
        out_rows.clear();
        std::vector<Row> rows;
        if (!query(*connection_,
                   "SELECT version, name, checksum_hex FROM schema_migrations "
                   "ORDER BY version",
                   {}, rows, error_out)) {
            return false;
        }
        for (Row& row : rows) {
            MigrationHistoryRow history;
            std::uint64_t raw_version = 0;
            if (row.size() < 3 || !cell_u64(row[0], raw_version) ||
                cell_string(row[1]) == nullptr ||
                cell_string(row[2]) == nullptr) {
                error_out = "history row has an unexpected cell type";
                return false;
            }
            history.version = static_cast<std::uint32_t>(raw_version);
            history.name = *cell_string(row[1]);
            history.checksum_hex = *cell_string(row[2]);
            out_rows.push_back(std::move(history));
        }
        return true;
    }

    bool record_applied(std::uint32_t version, std::string_view name,
                        std::string_view checksum_hex,
                        std::string& error_out) override {
        std::vector<Parameter> params;
        params.push_back(static_cast<std::int64_t>(version));
        params.push_back(std::string(name));
        params.push_back(std::string(checksum_hex));
        params.push_back(std::string("kepler1007-schema-live-test"));
        std::string error;
        if (!exec(*connection_,
                  "INSERT INTO schema_migrations (version, name, "
                  "checksum_hex, tool_id) VALUES (?,?,?,?)",
                  params, nullptr, error)) {
            error_out = error;
            return false;
        }
        return true;
    }

    bool connected_database_name(std::string& out_name,
                                 std::string& error_out) override {
        std::vector<Row> rows;
        if (!query(*connection_, "SELECT DATABASE()", {}, rows, error_out) ||
            rows.empty() || cell_string(rows[0][0]) == nullptr) {
            if (error_out.empty()) {
                error_out = "DATABASE() returned no usable row";
            }
            return false;
        }
        out_name = *cell_string(rows[0][0]);
        return true;
    }

private:
    IConnection* connection_;
};

// ── Fixture helpers ────────────────────────────────────────────────────────

std::uint64_t insert_system(IConnection& connection,
                            const std::string& designation,
                            bool is_origin, std::string& error_out) {
    std::vector<Parameter> params;
    params.push_back(designation);
    params.push_back(std::string("Kepler test " + designation));
    params.push_back(static_cast<std::int64_t>(is_origin ? 1 : 0));
    ExecutionInfo info;
    if (!exec(connection,
              "INSERT INTO systems (internal_designation, display_name, "
              "membership_status, is_origin) VALUES (?,?,'selected',?)",
              params, &info, error_out)) {
        return 0;
    }
    return info.last_insert_id;
}

// Inserts one body directly (test setup), returning body_id.
std::uint64_t insert_body_direct(IConnection& connection,
                                 std::uint64_t system_id,
                                 const std::string& type_key,
                                 const std::string& designation,
                                 std::optional<double> mass_kg,
                                 std::string& error_out) {
    std::vector<Parameter> params;
    params.push_back(system_id);
    params.push_back(type_key);
    params.push_back(designation);
    if (mass_kg) {
        params.push_back(*mass_kg);
        params.push_back(std::string("generated"));
    } else {
        params.push_back(Null{});
        params.push_back(std::string("unknown"));
    }
    ExecutionInfo info;
    if (!exec(connection,
              "INSERT INTO celestial_bodies (system_id, type_key, "
              "local_designation, mass_kg, mass_quality) VALUES (?,?,?,?,?)",
              params, &info, error_out)) {
        return 0;
    }
    return info.last_insert_id;
}

bool insert_orbit_direct(IConnection& connection, std::uint64_t body_id,
                         std::uint64_t parent_id, double a, double e,
                         double inclination, double omega, double peri,
                         double m0, std::int64_t epoch, double mu,
                         const std::string& mu_source, std::string& error_out) {
    std::vector<Parameter> params;
    params.push_back(body_id);
    params.push_back(parent_id);
    params.push_back(a);
    params.push_back(e);
    params.push_back(inclination);
    params.push_back(omega);
    params.push_back(peri);
    params.push_back(m0);
    params.push_back(epoch);
    params.push_back(mu);
    params.push_back(mu_source);
    params.push_back(std::string("generated"));
    return exec(connection,
                "INSERT INTO orbits (body_id, parent_body_id, "
                "semi_major_axis_m, eccentricity, inclination_deg, "
                "lon_asc_node_deg, arg_periapsis_deg, "
                "mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2, "
                "mu_source, orbit_provenance) VALUES (?,?,?,?,?,?,?,?,?,?,?,?)",
                params, nullptr, error_out);
}

// Loads one seeded game constant (DOUBLE exact round trip).
bool load_game_constant(IConnection& connection, const std::string& key,
                        double& out, std::string& error_out) {
    std::vector<Row> rows;
    if (!query(connection,
               "SELECT value FROM game_constants WHERE constant_key = ?",
               {key}, rows, error_out) ||
        rows.size() != 1 || !cell_f64(rows[0][0], out) || out <= 0) {
        if (error_out.empty()) {
            error_out =
                "constant '" + key + "' missing or not a positive number";
        }
        return false;
    }
    return true;
}

// ── Section: migrations (P1, P2, P11; N19/N20 covered deterministically) ────

bool section_migrations(IConnection& connection) {
    std::cout << "[migrations] applying V001–V012\n";
    LiveMigrationConnection adapter(connection);
    const std::string migrations_dir = KEPLER_MIGRATIONS_DIR;

    const auto first = run_migrations(adapter, migrations_dir, "live-test");
    CHECK_MSG(first.status == MigrationRunStatus::Success,
              "P1: migrations apply cleanly: " + first.error);
    const std::size_t total = first.applied_versions.size() +
                              first.skipped_versions.size();
    // K1007-014: the schema now spans V001–V012.
    CHECK_MSG(total == 11, "P1: all eleven versions accounted for");

    // History: exactly eleven rows with the expected names and checksums.
    std::vector<MigrationHistoryRow> history;
    std::string error;
    CHECK_MSG(adapter.load_history(history, error),
              "P1: history loads: " + error);
    CHECK_MSG(history.size() == 12, "P1: schema_migrations has 12 rows, got " +
                                        std::to_string(history.size()));
    const char* expected_names[] = {"foundation", "bodies_and_orbits_core",
                                    "provenance_and_clock", "orbit_solutions",
                                    "orbit_element_provenance",
                                    "orbit_scientific_warnings",
                                    "catalog_eligibility",
                                    "orbit_apply_ledger",
                                     "moon_population", "universe_expansion",
                                     "synthetic_population"};
    for (std::size_t i = 0; i < history.size() && i < 11; ++i) {
        std::string checksum;
        std::string hash_error;
        const std::filesystem::path path =
            std::filesystem::path(migrations_dir) /
             ((i + 1 < 10 ? "V00" : "V0") + std::to_string(i + 1) +
             "__" + expected_names[i] +
             ".sql");
        const bool hashed = sha256_file_hex(path.string(), checksum, hash_error);
        CHECK_MSG(hashed && history[i].checksum_hex == checksum,
                  "P1: V" + std::to_string(i + 1) + " checksum matches file");
        CHECK_MSG(history[i].version == i + 1 &&
                      history[i].name == expected_names[i],
                  "P1: V" + std::to_string(i + 1) + " history row correct");
    }

    // P11: seed counts.
    std::string count_error;
    const std::uint64_t constants =
        query_count(connection, "SELECT COUNT(*) FROM game_constants", {},
                    count_error);
    const std::uint64_t body_types =
        query_count(connection, "SELECT COUNT(*) FROM body_types", {},
                    count_error);
    CHECK_MSG(constants == 14, "P11: 14 game constants seeded, got " +
                                   std::to_string(constants));
    CHECK_MSG(body_types == 5, "P11: 5 body types seeded, got " +
                                   std::to_string(body_types));

    // P2: re-run is a no-op (everything skipped, nothing applied).
    const auto rerun = run_migrations(adapter, migrations_dir, "live-test");
    CHECK_MSG(rerun.status == MigrationRunStatus::Success &&
                  rerun.applied_versions.empty() &&
                   rerun.skipped_versions.size() == 12,
              "P2: re-run skips all eleven: applied=" +
                  std::to_string(rerun.applied_versions.size()) +
                  " skipped=" + std::to_string(rerun.skipped_versions.size()));
    const std::uint64_t constants_after =
        query_count(connection, "SELECT COUNT(*) FROM game_constants", {},
                    count_error);
    const std::uint64_t body_types_after =
        query_count(connection, "SELECT COUNT(*) FROM body_types", {},
                    count_error);
    CHECK_MSG(constants_after == constants && body_types_after == body_types,
              "P11: seed counts unchanged after re-run");

    // N19 (tampered migration file → hard fail, fail closed) and N20
    // (statement failure inside a migration → version/statement reporting,
    // inspectable partial state, no automatic recovery) are covered
    // DETERMINISTICALLY by the FakeConnection harness in
    // kepler_validation_orbit_rules (test_run_migrations_fake). Per the
    // owner's 2026-12-14 dev-DB correction, destructive migration cases are
    // NEVER exercised against the persistent development schema.
    return g_failures == 0;
}

// ── Section: systems (P12, N1, N6) ─────────────────────────────────────────

bool section_systems(IConnection& connection) {
    std::cout << "[systems] uniqueness and position-quality checks\n";
    std::string error;

    // Baseline system for other sections.
    const std::uint64_t base_system =
        insert_system(connection, "K1007-TEST-BASE", false, error);
    CHECK_MSG(base_system != 0, "baseline test system inserted: " + error);

    // N1: duplicate internal_designation rejected.
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO systems (internal_designation, membership_status) "
        "VALUES ('K1007-TEST-BASE','candidate')",
        {}, {"23000", "1062"}, "N1: duplicate designation");

    // P12: second is_origin system rejected (generated-column UNIQUE).
    const std::uint64_t origin_a =
        insert_system(connection, "K1007-TEST-ORIGIN-A", true, error);
    CHECK_MSG(origin_a != 0, "first origin system inserted: " + error);
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO systems (internal_designation, membership_status, "
        "is_origin) VALUES ('K1007-TEST-ORIGIN-B','candidate',1)",
        {}, {"23000", "1062"}, "P12: second is_origin system");

    // N6: position quality violations.
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO systems (internal_designation, membership_status, "
        "position_quality, position_x_m) VALUES ('K1007-TEST-N6A',"
        "'candidate','unknown',1.0)",
        {}, {"4025"}, "N6: unknown quality with a position");
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO systems (internal_designation, membership_status, "
        "position_quality) VALUES ('K1007-TEST-N6B','candidate','estimated')",
        {}, {"4025"}, "N6: estimated quality without a position");

    // Valid system with an estimated position (also used by fixtures).
    {
        std::vector<Parameter> params;
        params.push_back(std::string("K1007-TEST-POS"));
        params.push_back(static_cast<double>(1.0e17));
        params.push_back(static_cast<double>(-5.0e16));
        params.push_back(static_cast<double>(2.5e16));
        ExecutionInfo info;
        CHECK_MSG(exec(connection,
                       "INSERT INTO systems (internal_designation, "
                       "membership_status, position_quality, position_x_m, "
                       "position_y_m, position_z_m) "
                       "VALUES (?, 'candidate', 'estimated', ?, ?, ?)",
                       params, &info, error),
                  "valid estimated-position system inserted: " + error);
    }
    return true;
}

// ── Section: fixtures (P3, P4, P5) ─────────────────────────────────────────

struct FixtureIds {
    std::uint64_t system_a{0};
    std::uint64_t system_b{0};
    std::uint64_t star_s{0};
    std::uint64_t planet_b{0};
    std::uint64_t moon_bi{0};
    std::uint64_t field_a{0};
    std::uint64_t bc{0};
    std::uint64_t star_a{0};
    std::uint64_t star_b{0};
    std::uint64_t planet_c{0};
    std::uint64_t moon_ci{0};
    std::uint64_t field_b{0};
};

bool section_fixtures(IConnection& connection, FixtureIds& ids) {
    std::cout << "[fixtures] single-star and binary fixtures via "
                 "UniverseStore\n";
    std::string error;

    ids.system_a = insert_system(connection, "K1007-TEST-A", false, error);
    ids.system_b = insert_system(connection, "K1007-TEST-B", false, error);
    if (ids.system_a == 0 || ids.system_b == 0) {
        report(false, "fixture systems inserted: " + error);
        return false;
    }

    UniverseStore store(connection);

    // Single-star fixture (proposal §14.1).
    {
        std::vector<BodyChange> bodies = {
            {ids.system_a, "star", "S", "Sample star S", 1.98847e30, 6.957e8},
            {ids.system_a, "planet", "b", "Sample planet b", 5.9722e24, 6.371e6},
            {ids.system_a, "moon", "b-I", "Sample moon b-I", 7.342e22,
             std::nullopt},
            {ids.system_a, "asteroid_field", "Field-1", "Sample field",
             std::nullopt, std::nullopt},
        };
        std::vector<OrbitChange> orbits = {
            // planet b → star S
            {1, 0, false, 0, 1.495978707e11, 0.0167, 0.1, 10.0, 80.0, 270.0, 0,
             1.32712e20, "catalog_gm", "generated"},
            // moon b-I → planet b
            {2, 1, false, 0, 3.844e8, 0.0549, 5.1, 125.0, 334.0, 12.0, 0,
             3.986e14, "derived_from_parent_mass", "generated"},
            // Field-1 → star S
            {3, 0, false, 0, 5.2e11, 0.09, 1.8, 44.0, 160.0, 200.0, 0,
             1.32712e20, "derived_from_parent_mass", "generated"},
        };
        const auto report_applied = store.apply(bodies, orbits);
        CHECK_MSG(report_applied.success,
                  "single-star fixture applied: " + report_applied.error);
        if (report_applied.inserted_body_ids.size() == 4) {
            ids.star_s = report_applied.inserted_body_ids[0];
            ids.planet_b = report_applied.inserted_body_ids[1];
            ids.moon_bi = report_applied.inserted_body_ids[2];
            ids.field_a = report_applied.inserted_body_ids[3];
        }
        // Asteroid field properties (1:1).
        std::vector<Parameter> params;
        params.push_back(ids.field_a);
        params.push_back(static_cast<double>(3.3e11));
        params.push_back(static_cast<double>(4.1e11));
        params.push_back(static_cast<double>(1e-14));
        CHECK_MSG(exec(connection,
                       "INSERT INTO asteroid_field_properties (body_id, "
                       "inner_radius_m, outer_radius_m, "
                       "particle_density_per_m3) VALUES (?,?,?,?)",
                       params, nullptr, error),
                  "asteroid field properties inserted: " + error);
    }

    // Binary fixture (proposal §14.2, as adjudicated by the owner on
    // 2026-12-14 — see assignments/K1007-003/assignment-progress.md).
    //
    // The proposal's literal fixture (6-significant-figure rounded a/μ
    // values with ω_A = ω_B = 0°, M0_A = 0°, M0_B = 180°) is
    // mathematically inconsistent with plan §7.2 check 1 (barycentric
    // consistency) for e ≠ 0, and its check-3 formulation (ΔM ≡ 180°)
    // contradicts check 1 for e ≠ 0. The fixture therefore stores
    // FULL-PRECISION derived values from the defining quantities
    // (M_A, M_B, a_rel = 3·AU from the stored astronomical unit,
    // e = 0.3, stored G):
    //   a_A = a_rel·M_B/M,   a_B = a_rel·M_A/M,
    //   μ_A = G·M_B³/M²,     μ_B = G·M_A³/M²
    // with the corrected two-body orientation ω_A = ω_rel + 180°,
    // ω_B = ω_rel, M0_A = M0_B = 0 (equal eccentric anomalies). The two
    // position vectors are then exactly antipodal at every epoch — the
    // physically meaningful "opposition" the plan's check 3 intended
    // (ΔM ≡ 180° would only be equivalent for e = 0).
    double gravitational_constant = 0;
    double astronomical_unit_m = 0;
    if (!load_game_constant(connection, "gravitational_constant",
                            gravitational_constant, error) ||
        !load_game_constant(connection, "astronomical_unit_m",
                            astronomical_unit_m, error)) {
        report(false, "binary fixture constants load: " + error);
        return false;
    }
    const double mass_a = 2.18732e30; // proposal §14.2 defining quantity
    const double mass_b = 1.78962e30; // proposal §14.2 defining quantity
    const double total_mass = mass_a + mass_b;
    const double eccentricity_binary = 0.3;
    const double a_rel_binary = 3.0 * astronomical_unit_m;
    const double a_a = a_rel_binary * mass_b / total_mass;
    const double a_b = a_rel_binary * mass_a / total_mass;
    const double mu_a = gravitational_constant * mass_b * mass_b * mass_b /
                        (total_mass * total_mass);
    const double mu_b = gravitational_constant * mass_a * mass_a * mass_a /
                        (total_mass * total_mass);
    {
        std::vector<BodyChange> bodies = {
            {ids.system_b, "barycenter", "BC", "Sample barycenter",
             std::nullopt, std::nullopt},
            {ids.system_b, "star", "A", "Sample star A", mass_a,
             std::nullopt},
            {ids.system_b, "star", "B", "Sample star B", mass_b,
             std::nullopt},
            {ids.system_b, "planet", "c", "Sample circumbinary planet c",
             1.8982e27, std::nullopt},
            {ids.system_b, "moon", "c-I", "Sample moon c-I", std::nullopt,
             std::nullopt},
            {ids.system_b, "asteroid_field", "Field-1", "Sample field",
             std::nullopt, std::nullopt},
        };
        std::vector<OrbitChange> orbits = {
            // A → BC (corrected orientation: ω_A = ω_rel + 180°, M0 = 0)
            {1, 0, false, 0, a_a, eccentricity_binary, 0.0, 0.0, 180.0, 0.0,
             0, mu_a, "derived_from_relative_orbit", "generated"},
            // B → BC (reference orientation ω_B = ω_rel, M0 = 0)
            {2, 0, false, 0, a_b, eccentricity_binary, 0.0, 0.0, 0.0, 0.0,
             0, mu_b, "derived_from_relative_orbit", "generated"},
            // c → BC
            {3, 0, false, 0, 8.97587e11, 0.05, 2.0, 90.0, 45.0, 310.0, 0,
             2.65432e20, "derived_from_parent_mass", "generated"},
            // c-I → c
            {4, 3, false, 0, 4.2e8, 0.02, 0.5, 200.0, 15.0, 95.0, 0,
             1.26692e17, "derived_from_parent_mass", "generated"},
            // Field-1 → BC
            {5, 0, false, 0, 8.0e11, 0.04, 1.0, 300.0, 70.0, 45.0, 0,
             2.65432e20, "derived_from_parent_mass", "generated"},
        };
        const auto report_applied = store.apply(bodies, orbits);
        CHECK_MSG(report_applied.success,
                  "binary fixture applied: " + report_applied.error);
        if (report_applied.inserted_body_ids.size() == 6) {
            ids.bc = report_applied.inserted_body_ids[0];
            ids.star_a = report_applied.inserted_body_ids[1];
            ids.star_b = report_applied.inserted_body_ids[2];
            ids.planet_c = report_applied.inserted_body_ids[3];
            ids.moon_ci = report_applied.inserted_body_ids[4];
            ids.field_b = report_applied.inserted_body_ids[5];
        }
        std::vector<Parameter> params;
        params.push_back(ids.field_b);
        params.push_back(static_cast<double>(5.2359e11));
        params.push_back(static_cast<double>(6.2831e11));
        params.push_back(Null{});
        CHECK_MSG(exec(connection,
                       "INSERT INTO asteroid_field_properties (body_id, "
                       "inner_radius_m, outer_radius_m, "
                       "particle_density_per_m3) VALUES (?,?,?,?)",
                       params, nullptr, error),
                  "binary field properties inserted: " + error);
    }

    if (g_failures != 0) {
        return false;
    }

    // P3/P5: single-star round trip without loss (DOUBLE exactness).
    {
        std::vector<Row> rows;
        std::string query_error;
        CHECK_MSG(query(connection,
                        "SELECT o.semi_major_axis_m, o.eccentricity, "
                        "o.inclination_deg, o.lon_asc_node_deg, "
                        "o.arg_periapsis_deg, o.mean_anomaly_at_epoch_deg, "
                        "o.epoch_game_us, o.mu_m3_s2, o.mu_source, "
                        "o.orbit_provenance, b.mass_kg, b.radius_m FROM orbits "
                        "o JOIN celestial_bodies b ON o.body_id = b.body_id "
                        "WHERE b.body_id = ?",
                        {ids.planet_b}, rows, query_error),
                  "planet b orbit reloads: " + query_error);
        if (rows.size() == 1 && rows[0].size() == 12) {
            double a = 0, e = 0, inc = 0, omega = 0, peri = 0, m0 = 0, mu = 0;
            std::int64_t epoch = -1;
            const bool typed =
                cell_f64(rows[0][0], a) && cell_f64(rows[0][1], e) &&
                cell_f64(rows[0][2], inc) && cell_f64(rows[0][3], omega) &&
                cell_f64(rows[0][4], peri) && cell_f64(rows[0][5], m0) &&
                cell_i64(rows[0][6], epoch) && cell_f64(rows[0][7], mu);
            CHECK_MSG(typed, "planet b orbit cells have expected types");
            CHECK_MSG(a == 1.495978707e11 && e == 0.0167 && inc == 0.1 &&
                          omega == 10.0 && peri == 80.0 && m0 == 270.0 &&
                          epoch == 0 && mu == 1.32712e20,
                      "P3/P5: planet b elements round-trip exactly");
            CHECK_MSG(cell_string(rows[0][8]) &&
                          *cell_string(rows[0][8]) == "catalog_gm",
                      "P3: mu_source round-trips");
            CHECK_MSG(cell_string(rows[0][9]) &&
                          *cell_string(rows[0][9]) == "generated",
                      "P3: provenance round-trips");
            double mass = 0, radius = 0;
            CHECK_MSG(cell_f64(rows[0][10], mass) &&
                          mass == 5.9722e24 &&
                          cell_f64(rows[0][11], radius) &&
                          radius == 6.371e6,
                      "P3: body mass/radius round-trip exactly");
        }
    }

    // P4: binary hierarchy shape: BC(root) ← {A, B, c, Field-1}; c ← c-I.
    {
        std::vector<Row> rows;
        std::string query_error;
        CHECK_MSG(query(connection,
                        "SELECT b.type_key, o.parent_body_id FROM orbits o "
                        "JOIN celestial_bodies b ON o.body_id = b.body_id "
                        "WHERE b.system_id = ? ORDER BY b.body_id",
                        {ids.system_b}, rows, query_error),
                  "binary hierarchy query: " + query_error);
        // Expect 5 orbit rows; parents must map exactly.
        bool shape_ok = rows.size() == 5;
        for (const Row& row : rows) {
            std::uint64_t parent = 0;
            if (!cell_u64(row[1], parent)) {
                shape_ok = false;
            }
        }
        CHECK_MSG(shape_ok, "P4: binary system has exactly 5 orbits");
        // BC must have no orbit.
        const std::uint64_t bc_orbits = query_count(
            connection, "SELECT COUNT(*) FROM orbits WHERE body_id = ?",
            {ids.bc}, query_error);
        CHECK_MSG(bc_orbits == 0, "P4: barycenter root has no orbit");
        // Field properties 1:1 for both fields.
        const std::uint64_t field_props = query_count(
            connection,
            "SELECT COUNT(*) FROM asteroid_field_properties WHERE body_id IN "
            "(?,?)",
            {ids.field_a, ids.field_b}, query_error);
        CHECK_MSG(field_props == 2, "P4: both fields have 1:1 properties");
    }
    return true;
}

// ── Section: binary verification (P15, plan §7) ────────────────────────────

// π as a local constant: M_PI is a POSIX extension and is not guaranteed
// under -std=c++20 with CMAKE_CXX_EXTENSIONS=OFF.
constexpr double kPi = 3.14159265358979323846;

struct Vec3 {
    double x{0};
    double y{0};
    double z{0};
};

double vec_norm(const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

Vec3 operator+(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator*(double s, const Vec3& v) { return {s * v.x, s * v.y, s * v.z}; }

// Newton–Raphson Kepler solver (test-side, plan §7.1).
bool solve_kepler(double mean_anomaly_rad, double e, double& out_eccentric) {
    double E = mean_anomaly_rad; // seed E0 = M
    for (int iteration = 0; iteration < 50; ++iteration) {
        const double f = E - e * std::sin(E) - mean_anomaly_rad;
        const double fp = 1.0 - e * std::cos(E);
        const double delta = f / fp;
        E -= delta;
        if (std::fabs(delta) < 1e-14) {
            out_eccentric = E;
            return true;
        }
    }
    return false; // non-convergence fails the test
}

// Perifocal → inertial rotation (i, Ω, ω in degrees; standard sequence).
Vec3 rotate_to_inertial(const Vec3& perifocal, double i_deg, double omega_deg,
                        double node_deg) {
    const double i = i_deg * kPi / 180.0;
    const double w = omega_deg * kPi / 180.0;
    const double n = node_deg * kPi / 180.0;
    const double cw = std::cos(w), sw = std::sin(w);
    const double cn = std::cos(n), sn = std::sin(n);
    const double ci = std::cos(i), si = std::sin(i);
    Vec3 out;
    out.x = perifocal.x * (cn * cw - sn * sw * ci) -
            perifocal.y * (cn * sw + sn * cw * ci);
    out.y = perifocal.x * (sn * cw + cn * sw * ci) -
            perifocal.y * (sn * sw - cn * cw * ci);
    out.z = perifocal.x * (sw * si) + perifocal.y * (cw * si);
    return out;
}

struct StarOrbitElements {
    double a{0};
    double e{0};
    double inclination{0};
    double node{0};
    double periapsis{0};
    double m0_deg{0};
    std::int64_t epoch{0};
    double mu{0};
    double mass_kg{0};
};

bool load_star_elements(IConnection& connection, std::uint64_t body_id,
                        StarOrbitElements& out) {
    std::vector<Row> rows;
    std::string error;
    if (!query(connection,
               "SELECT o.semi_major_axis_m, o.eccentricity, o.inclination_deg, "
               "o.lon_asc_node_deg, o.arg_periapsis_deg, "
               "o.mean_anomaly_at_epoch_deg, o.epoch_game_us, o.mu_m3_s2, "
               "b.mass_kg FROM orbits o JOIN celestial_bodies b ON "
               "o.body_id = b.body_id WHERE b.body_id = ?",
               {body_id}, rows, error)) {
        report(false, std::string("star elements load: ") + error);
        return false;
    }
    if (rows.size() != 1 || rows[0].size() != 9) {
        report(false, "star elements row shape");
        return false;
    }
    const Row& row = rows[0];
    return cell_f64(row[0], out.a) && cell_f64(row[1], out.e) &&
           cell_f64(row[2], out.inclination) && cell_f64(row[3], out.node) &&
           cell_f64(row[4], out.periapsis) && cell_f64(row[5], out.m0_deg) &&
           cell_i64(row[6], out.epoch) && cell_f64(row[7], out.mu) &&
           cell_f64(row[8], out.mass_kg);
}

Vec3 star_position(const StarOrbitElements& elements, double t_seconds) {
    const double period = 2.0 * kPi * std::sqrt(elements.a * elements.a *
                                                 elements.a / elements.mu);
    const double mean_motion = 2.0 * kPi / period;
    double mean_anomaly =
        elements.m0_deg * kPi / 180.0 +
        mean_motion * static_cast<double>(t_seconds - elements.epoch);
    // Wrap into [0, 2π) for solver conditioning.
    mean_anomaly = std::fmod(mean_anomaly, 2.0 * kPi);
    if (mean_anomaly < 0) {
        mean_anomaly += 2.0 * kPi;
    }
    double E = 0;
    if (!solve_kepler(mean_anomaly, elements.e, E)) {
        report(false, "Kepler solver non-convergence (cap 50)");
        return {};
    }
    const Vec3 perifocal{elements.a * (std::cos(E) - elements.e),
                         elements.a * std::sqrt(1.0 - elements.e * elements.e) *
                             std::sin(E),
                         0.0};
    return rotate_to_inertial(perifocal, elements.inclination,
                              elements.periapsis, elements.node);
}

bool section_binary(IConnection& connection, const FixtureIds& ids) {
    std::cout << "[binary] P15 convention verification, 7 epochs, 5 checks\n";

    StarOrbitElements star_a;
    StarOrbitElements star_b;
    if (!load_star_elements(connection, ids.star_a, star_a) ||
        !load_star_elements(connection, ids.star_b, star_b)) {
        return false;
    }

    // G from the stored constants (never hardcoded in the check).
    std::vector<Row> rows;
    std::string error;
    double G = 0;
    if (!query(connection, "SELECT value FROM game_constants WHERE "
                           "constant_key = 'gravitational_constant'",
               {}, rows, error) ||
        rows.size() != 1 || !cell_f64(rows[0][0], G) || G <= 0) {
        report(false, "G constant load: " + error);
        return false;
    }

    const double M = star_a.mass_kg + star_b.mass_kg;
    const double a_rel = star_a.a + star_b.a; // exact two-body identity
    const double e_rel = star_a.e;
    const double period_rel =
        2.0 * kPi * std::sqrt(a_rel * a_rel * a_rel / (G * M));

    // Check 4 (period agreement) is epoch-independent.
    const double period_a =
        2.0 * kPi * std::sqrt(star_a.a * star_a.a * star_a.a / star_a.mu);
    const double period_b =
        2.0 * kPi * std::sqrt(star_b.a * star_b.a * star_b.a / star_b.mu);
    CHECK_MSG(std::fabs(period_a - period_b) / period_rel <= 1e-12,
              "check 4: |T_A − T_B|/T ≤ 1e-12, got " +
                  std::to_string(std::fabs(period_a - period_b) / period_rel));
    CHECK_MSG(std::fabs(period_a - period_rel) / period_rel <= 1e-12,
              "check 4: |T_A − T_rel|/T ≤ 1e-12, got " +
                  std::to_string(std::fabs(period_a - period_rel) / period_rel));

    const double epochs[] = {0.0,
                             period_rel / 8.0,
                             period_rel / 4.0,
                             period_rel / 2.0,
                             period_rel,
                             2.37 * period_rel,
                             1000.0 * period_rel};
    const char* epoch_labels[] = {"epoch", "+P/8", "+P/4", "+P/2", "+P",
                                  "+2.37P", "+1000P"};

    for (std::size_t k = 0; k < 7; ++k) {
        const double t = epochs[k];
        const std::string tag =
            std::string("epoch ") + epoch_labels[k] + ": ";

        const Vec3 r_a = star_position(star_a, t);
        const Vec3 r_b = star_position(star_b, t);

        // Check 1: barycentric consistency (relative).
        const Vec3 momentum =
            star_a.mass_kg * r_a + star_b.mass_kg * r_b;
        const double momentum_norm = vec_norm(momentum);
        const double scale =
            std::max(star_a.mass_kg * vec_norm(r_a),
                     star_b.mass_kg * vec_norm(r_b));
        CHECK_MSG(momentum_norm <= 1e-9 * scale,
                  tag + "check 1: barycentric consistency, got " +
                      std::to_string(momentum_norm / scale));

        // Check 2: relative separation vs the relative-orbit equation.
        const Vec3 separation{r_a.x - r_b.x, r_a.y - r_b.y, r_a.z - r_b.z};
        const double mean_motion_rel = 2.0 * kPi / period_rel;
        double mean_anomaly_rel =
            std::fmod(mean_motion_rel * t, 2.0 * kPi); // M0_A = 0
        double E_rel = 0;
        if (!solve_kepler(mean_anomaly_rel, e_rel, E_rel)) {
            report(false, tag + "relative Kepler solver non-convergence");
            continue;
        }
        const double predicted = a_rel * (1.0 - e_rel * std::cos(E_rel));
        const double measured = vec_norm(separation);
        CHECK_MSG(std::fabs(measured - predicted) <= 1.0e-3,
                  tag + "check 2: separation, got |Δ|=" +
                      std::to_string(std::fabs(measured - predicted)) + " m");

        // Check 3 (owner-adjudicated replacement, 2026-12-14): position
        // antipodality. The proposal's ΔM ≡ 180° formulation is
        // incompatible with check 1 for e ≠ 0 — barycentric consistency
        // forces equal mean anomalies with a 180° ω offset, i.e. the two
        // ellipses are mirror images whose POSITIONS are antipodal while
        // their mean anomalies are equal. Antipodal position vectors are
        // the physically meaningful "opposition" the plan intended.
        const double norm_a = vec_norm(r_a);
        const double norm_b = vec_norm(r_b);
        const Vec3 unit_sum{r_a.x / norm_a + r_b.x / norm_b,
                            r_a.y / norm_a + r_b.y / norm_b,
                            r_a.z / norm_a + r_b.z / norm_b};
        CHECK_MSG(vec_norm(unit_sum) <= 1e-9,
                  tag + "check 3: position antipodality, got " +
                      std::to_string(vec_norm(unit_sum)));

        // Check 5: periodicity at t and t + P.
        const Vec3 r_a_next = star_position(star_a, t + period_rel);
        const Vec3 r_b_next = star_position(star_b, t + period_rel);
        const double periodicity_scale = 1e-10 * a_rel;
        CHECK_MSG(std::fabs(r_a_next.x - r_a.x) <= periodicity_scale &&
                      std::fabs(r_a_next.y - r_a.y) <= periodicity_scale &&
                      std::fabs(r_a_next.z - r_a.z) <= periodicity_scale,
                  tag + "check 5: star A periodicity");
        CHECK_MSG(std::fabs(r_b_next.x - r_b.x) <= periodicity_scale &&
                      std::fabs(r_b_next.y - r_b.y) <= periodicity_scale &&
                      std::fabs(r_b_next.z - r_b.z) <= periodicity_scale,
                  tag + "check 5: star B periodicity");
    }
    return true;
}

// ── Section: clock (P6, P7, N17, N18) ──────────────────────────────────────

bool section_clock(IConnection& connection) {
    std::cout << "[clock] init/advance/persist/reload and concurrency\n";
    std::string error;

    // Idempotent setup: remove the test singleton row from a previous run
    // (ck_clock_singleton enforces clock_id = 1; scoped to test data only).
    CHECK_MSG(exec(connection, "DELETE FROM simulation_clock WHERE clock_id "
                     "= 1", {}, nullptr, error),
               "clock cleanup: " + error);
    {
        std::vector<Parameter> params;
        params.push_back(static_cast<std::int64_t>(0)); // epoch
        params.push_back(static_cast<std::int64_t>(0)); // elapsed
        params.push_back(static_cast<double>(1.0));     // time_scale
        CHECK_MSG(exec(connection,
                       "INSERT INTO simulation_clock (clock_id, "
                       "contract_version, epoch_game_us, elapsed_game_us, "
                       "time_scale) VALUES (1, 1, ?, ?, ?)",
                       params, nullptr, error),
                  "clock initialized: " + error);
    }

    // P6: advance → persist → reload; monotonic; epoch unchanged.
    {
        ExecutionInfo info;
        CHECK_MSG(exec(connection,
                       "UPDATE simulation_clock SET elapsed_game_us = "
                       "elapsed_game_us + 1000 WHERE clock_id = 1",
                       {}, &info, error) &&
                      info.affected_rows == 1,
                  "clock advance affected 1 row: " + error);
        std::vector<Row> rows;
        CHECK_MSG(query(connection,
                        "SELECT epoch_game_us, elapsed_game_us FROM "
                        "simulation_clock WHERE clock_id = 1",
                        {}, rows, error) &&
                      rows.size() == 1,
                  "clock reload: " + error);
        std::int64_t epoch = -1;
        std::int64_t elapsed = -1;
        CHECK_MSG(rows.size() == 1 && cell_i64(rows[0][0], epoch) &&
                      cell_i64(rows[0][1], elapsed),
                  "clock cells typed");
        CHECK_MSG(epoch == 0 && elapsed == 1000,
                  "P6: elapsed advanced to 1000, epoch unchanged");
        CHECK_MSG(exec(connection,
                       "UPDATE simulation_clock SET elapsed_game_us = "
                       "elapsed_game_us + 500 WHERE clock_id = 1",
                       {}, &info, error),
                  "second clock advance: " + error);
        std::vector<Row> rows2;
        CHECK_MSG(query(connection,
                        "SELECT elapsed_game_us FROM simulation_clock WHERE "
                        "clock_id = 1",
                        {}, rows2, error) &&
                      rows2.size() == 1,
                  "clock reload 2: " + error);
        std::int64_t elapsed2 = 0;
        CHECK_MSG(rows2.size() == 1 && cell_i64(rows2[0][0], elapsed2) &&
                      elapsed2 == 1500,
                  "P6: elapsed monotonic (1500 after second advance)");
    }

    // P7: optimistic-concurrency conflict → 0 affected rows.
    {
        ExecutionInfo info;
        CHECK_MSG(exec(connection,
                       "UPDATE simulation_clock SET elapsed_game_us = 9999 "
                       "WHERE clock_id = 1 AND elapsed_game_us = 1000",
                       {}, &info, error) &&
                      info.affected_rows == 0,
                  "P7: stale expected elapsed → 0 affected rows: " + error);
        std::vector<Row> rows;
        CHECK_MSG(query(connection,
                        "SELECT elapsed_game_us FROM simulation_clock WHERE "
                        "clock_id = 1",
                        {}, rows, error) &&
                      rows.size() == 1,
                  "clock reload after conflict: " + error);
        std::int64_t elapsed = 0;
        CHECK_MSG(rows.size() == 1 && cell_i64(rows[0][0], elapsed) &&
                      elapsed == 1500,
                  "P7: conflicting write did not apply (still 1500)");
    }

    // N17: second clock row rejected (PK and/or singleton CHECK).
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO simulation_clock (clock_id, contract_version, "
        "epoch_game_us, elapsed_game_us) VALUES (2, 1, 0, 0)",
        {}, {"23000", "4025"}, "N17: second clock row");

    // N18: negative elapsed rejected.
    expect_rejected_with_sqlstate(
        connection,
        "UPDATE simulation_clock SET elapsed_game_us = -5 WHERE clock_id = 1",
        {}, {"4025"}, "N18: negative elapsed");
    return true;
}

// ── Section: observations (P8, P16, N7, N24) ───────────────────────────────

bool section_observations(IConnection& connection, const FixtureIds& ids,
                          std::uint64_t source_id) {
    std::cout << "[observations] unit/uncertainty/quality and NULL states\n";
    std::string error;
    ExecutionInfo info{};

    // P8: reported observation with unit/uncertainty/quality round trip.
    std::uint64_t obs_reported = 0;
    {
        std::vector<Parameter> params;
        params.push_back(source_id);
        params.push_back(std::string("K1007-TEST-OBJ-1"));
        params.push_back(static_cast<std::int64_t>(ids.system_a));
        params.push_back(Null{});
        params.push_back(std::string("mass_kg"));
        params.push_back(std::string("reported"));
        params.push_back(static_cast<double>(1.5e30));
        params.push_back(Null{});
        params.push_back(std::string("kg"));
        params.push_back(static_cast<double>(0.1e30));
        params.push_back(std::string("sigma"));
        params.push_back(std::string("measured"));
        params.push_back(std::string("K1007-TEST-BATCH"));
        CHECK_MSG(exec(connection,
                       "INSERT INTO catalog_observations (source_id, "
                       "external_object_id, subject_system_id, "
                       "subject_body_id, property_key, value_status, "
                       "value_double, value_text, unit, uncertainty_double, "
                       "uncertainty_kind, quality, ingest_batch) "
                       "VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?)",
                       params, &info, error),
                  "P8: observation inserted: " + error);
        obs_reported = info.last_insert_id;
    }
    {
        std::vector<Row> rows;
        CHECK_MSG(query(connection,
                        "SELECT value_double, unit, uncertainty_double, "
                        "uncertainty_kind, quality FROM catalog_observations "
                        "WHERE observation_id = ?",
                        {obs_reported}, rows, error) &&
                      rows.size() == 1,
                  "P8: observation reload: " + error);
        if (rows.size() == 1) {
            double value = 0, uncertainty = 0;
            CHECK_MSG(cell_f64(rows[0][0], value) && value == 1.5e30,
                      "P8: value round-trips exactly");
            CHECK_MSG(cell_string(rows[0][1]) && *cell_string(rows[0][1]) == "kg",
                      "P8: unit round-trips");
            CHECK_MSG(cell_f64(rows[0][2], uncertainty) &&
                          uncertainty == 0.1e30,
                      "P8: uncertainty round-trips exactly");
            CHECK_MSG(cell_string(rows[0][3]) &&
                          *cell_string(rows[0][3]) == "sigma",
                      "P8: uncertainty kind round-trips");
            CHECK_MSG(cell_string(rows[0][4]) &&
                          *cell_string(rows[0][4]) == "measured",
                      "P8: quality round-trips");
        }
    }

    // P16: unknown / not_reported preserved as NULL, distinct from reported.
    {
        std::vector<Parameter> unknown_params;
        unknown_params.push_back(source_id);
        unknown_params.push_back(std::string("K1007-TEST-OBJ-1"));
        unknown_params.push_back(Null{});
        unknown_params.push_back(Null{});
        unknown_params.push_back(std::string("radius_m"));
        unknown_params.push_back(std::string("unknown"));
        unknown_params.push_back(Null{});
        unknown_params.push_back(Null{});
        unknown_params.push_back(Null{});
        unknown_params.push_back(Null{});
        unknown_params.push_back(std::string("unknown"));
        unknown_params.push_back(std::string("unknown"));
        unknown_params.push_back(std::string("K1007-TEST-BATCH"));
        CHECK_MSG(exec(connection,
                       "INSERT INTO catalog_observations (source_id, "
                       "external_object_id, subject_system_id, "
                       "subject_body_id, property_key, value_status, "
                       "value_double, value_text, unit, uncertainty_double, "
                       "uncertainty_kind, quality, ingest_batch) "
                       "VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?)",
                       unknown_params, &info, error),
                  "P16: unknown observation inserted: " + error);

        std::vector<Parameter> not_reported_params = unknown_params;
        not_reported_params[4] = std::string("temperature_k");
        not_reported_params[5] = std::string("not_reported");
        CHECK_MSG(exec(connection,
                       "INSERT INTO catalog_observations (source_id, "
                       "external_object_id, subject_system_id, "
                       "subject_body_id, property_key, value_status, "
                       "value_double, value_text, unit, uncertainty_double, "
                       "uncertainty_kind, quality, ingest_batch) "
                       "VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?)",
                       not_reported_params, &info, error),
                  "P16: not_reported observation inserted: " + error);

        std::vector<Row> rows;
        CHECK_MSG(query(connection,
                        "SELECT value_status, value_double, value_text FROM "
                        "catalog_observations WHERE source_id = ? ORDER BY "
                        "property_key",
                        {source_id}, rows, error) &&
                      rows.size() == 3,
                  "P16: three observations reload: " + error);
        if (rows.size() == 3) {
            // Ordered by property_key: mass_kg (reported), radius_m (unknown),
            // temperature_k (not_reported).
            CHECK_MSG(cell_string(rows[0][0]) && *cell_string(rows[0][0]) == "reported" &&
                          !cell_is_null(rows[0][1]),
                      "P16: reported state distinct (value present)");
            CHECK_MSG(cell_string(rows[1][0]) && *cell_string(rows[1][0]) == "unknown" &&
                          cell_is_null(rows[1][1]) && cell_is_null(rows[1][2]),
                      "P16: unknown state has NULL values (≠ 0)");
            CHECK_MSG(cell_string(rows[2][0]) &&
                          *cell_string(rows[2][0]) == "not_reported" &&
                          cell_is_null(rows[2][1]) && cell_is_null(rows[2][2]),
                      "P16: not_reported state has NULL values (≠ 0)");
        }
    }

    // N7: reported with both or neither value rejected.
    {
        std::vector<Parameter> both;
        both.push_back(source_id);
        both.push_back(std::string("K1007-TEST-OBJ-2"));
        both.push_back(Null{});
        both.push_back(Null{});
        both.push_back(std::string("mass_kg"));
        both.push_back(std::string("reported"));
        both.push_back(static_cast<double>(1.0));
        both.push_back(std::string("text"));
        both.push_back(Null{});
        both.push_back(Null{});
        both.push_back(std::string("unknown"));
        both.push_back(std::string("unknown"));
        both.push_back(std::string("K1007-TEST-BATCH"));
        expect_rejected_with_sqlstate(
            connection,
            "INSERT INTO catalog_observations (source_id, external_object_id, "
            "subject_system_id, subject_body_id, property_key, value_status, "
            "value_double, value_text, unit, uncertainty_double, "
            "uncertainty_kind, quality, ingest_batch) VALUES "
            "(?,?,?,?,?,?,?,?,?,?,?,?,?)",
            both, {"4025"}, "N7: reported with both values");

        std::vector<Parameter> neither = both;
        neither[5] = std::string("reported");
        neither[6] = Null{};
        neither[7] = Null{};
        expect_rejected_with_sqlstate(
            connection,
            "INSERT INTO catalog_observations (source_id, external_object_id, "
            "subject_system_id, subject_body_id, property_key, value_status, "
            "value_double, value_text, unit, uncertainty_double, "
            "uncertainty_kind, quality, ingest_batch) VALUES "
            "(?,?,?,?,?,?,?,?,?,?,?,?,?)",
            neither, {"4025"}, "N7: reported with neither value");
    }

    // N24: unknown/not_reported with a value populated rejected.
    {
        std::vector<Parameter> params;
        params.push_back(source_id);
        params.push_back(std::string("K1007-TEST-OBJ-3"));
        params.push_back(Null{});
        params.push_back(Null{});
        params.push_back(std::string("mass_kg"));
        params.push_back(std::string("unknown"));
        params.push_back(static_cast<double>(1.0));
        params.push_back(Null{});
        params.push_back(Null{});
        params.push_back(Null{});
        params.push_back(std::string("unknown"));
        params.push_back(std::string("unknown"));
        params.push_back(std::string("K1007-TEST-BATCH"));
        expect_rejected_with_sqlstate(
            connection,
            "INSERT INTO catalog_observations (source_id, external_object_id, "
            "subject_system_id, subject_body_id, property_key, value_status, "
            "value_double, value_text, unit, uncertainty_double, "
            "uncertainty_kind, quality, ingest_batch) VALUES "
            "(?,?,?,?,?,?,?,?,?,?,?,?,?)",
            params, {"4025"}, "N24: unknown state with a value");
    }
    return true;
}

// ── Section: provenance (P9, P10, N8) ──────────────────────────────────────

bool section_provenance(IConnection& connection, const FixtureIds& ids,
                        std::uint64_t source_id) {
    std::cout << "[provenance] generation runs and provenance shapes\n";
    std::string error;
    ExecutionInfo info;

    // Generation run.
    std::uint64_t run_id = 0;
    {
        std::vector<Parameter> params;
        params.push_back(std::string("K1007-TEST-GEN"));
        params.push_back(std::string("1"));
        params.push_back(static_cast<std::uint64_t>(42));
        CHECK_MSG(exec(connection,
                       "INSERT INTO generation_runs (generator_key, "
                       "generator_version, seed) VALUES (?,?,?)",
                       params, &info, error),
                  "generation run inserted: " + error);
        run_id = info.last_insert_id;
    }

    // P10: duplicate (generator, version, seed) rejected; no duplicate run.
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO generation_runs (generator_key, generator_version, seed)"
        " VALUES ('K1007-TEST-GEN','1',42)",
        {}, {"23000", "1062"}, "P10: duplicate generation triple");

    // P9: the three provenance shapes are queryably distinct.
    {
        // catalog shape (source set; run/seed NULL) on star S.
        std::vector<Parameter> catalog;
        catalog.push_back(ids.star_s);
        catalog.push_back(std::string("catalog"));
        catalog.push_back(source_id);
        catalog.push_back(std::string("K1007-TEST-OBJ-1"));
        catalog.push_back(Null{});
        catalog.push_back(Null{});
        CHECK_MSG(exec(connection,
                       "INSERT INTO body_provenance (body_id, origin, "
                       "source_id, external_object_id, generation_run_id, "
                       "body_seed) VALUES (?,?,?,?,?,?)",
                       catalog, nullptr, error),
                  "P9: catalog provenance inserted: " + error);

        // generated shape (run + seed set; source NULL) on planet b.
        std::vector<Parameter> generated;
        generated.push_back(ids.planet_b);
        generated.push_back(run_id);
        generated.push_back(static_cast<std::uint64_t>(7));
        CHECK_MSG(exec(connection,
                       "INSERT INTO body_provenance (body_id, origin, "
                       "source_id, generation_run_id, body_seed) "
                       "VALUES (?,'generated',NULL,?,?)",
                       generated, nullptr, error),
                  "P9: generated provenance inserted: " + error);

        // manual shape (all NULL) on moon b-I.
        CHECK_MSG(exec(connection,
                       "INSERT INTO body_provenance (body_id, origin) "
                       "VALUES (?,'manual')",
                       {ids.moon_bi}, nullptr, error),
                  "P9: manual provenance inserted: " + error);

        std::vector<Row> rows;
        CHECK_MSG(query(connection,
                        "SELECT origin, source_id IS NOT NULL, "
                        "generation_run_id IS NOT NULL, body_seed IS NOT NULL "
                        "FROM body_provenance WHERE body_id IN (?,?,?) ORDER "
                        "BY body_id",
                        {ids.star_s, ids.planet_b, ids.moon_bi}, rows, error) &&
                      rows.size() == 3,
                  "P9: provenance shapes reload: " + error);
        if (rows.size() == 3) {
            std::uint64_t flag = 0;
            CHECK_MSG(cell_string(rows[0][0]) && *cell_string(rows[0][0]) == "catalog" &&
                          cell_u64(rows[0][1], flag) && flag == 1 &&
                          cell_u64(rows[0][2], flag) && flag == 0,
                      "P9: catalog shape distinct");
            CHECK_MSG(cell_string(rows[1][0]) && *cell_string(rows[1][0]) == "generated" &&
                          cell_u64(rows[1][1], flag) && flag == 0 &&
                          cell_u64(rows[1][2], flag) && flag == 1,
                      "P9: generated shape distinct");
            CHECK_MSG(cell_string(rows[2][0]) && *cell_string(rows[2][0]) == "manual" &&
                          cell_u64(rows[2][1], flag) && flag == 0 &&
                          cell_u64(rows[2][2], flag) && flag == 0,
                      "P9: manual shape distinct");
        }
    }

    // N8: provenance shape violations rejected.
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO body_provenance (body_id, origin) VALUES (?, 'catalog')",
        {ids.field_a}, {"4025"}, "N8: catalog without source");
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO body_provenance (body_id, origin, generation_run_id) "
        "VALUES (?, 'generated', ?)",
        {ids.field_b, run_id}, {"4025"}, "N8: generated without seed");
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO body_provenance (body_id, origin, source_id) "
        "VALUES (?, 'manual', ?)",
        {ids.moon_ci, source_id}, {"4025"}, "N8: manual with source");
    return true;
}

// ── Section: SQL-level negatives (N2–N5, N9, N10, N16) ─────────────────────

bool section_sql_negatives(IConnection& connection, const FixtureIds& ids,
                           std::uint64_t source_id) {
    std::cout << "[sql-negatives] constraint and FK enforcement\n";
    std::string error;

    // N2: duplicate (source_key, catalog_version).
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO catalog_sources (source_key, display_name, "
        "catalog_version) VALUES ('K1007-TEST-SRC','Duplicate','v1')",
        {}, {"23000", "1062"}, "N2: duplicate catalog release");

    // A spare body for constraint-negative inserts (no orbit yet).
    std::uint64_t spare = insert_body_direct(
        connection, ids.system_a, "planet", "Spare-1", std::nullopt, error);
    if (spare == 0) {
        report(false, "spare body inserted: " + error);
        return false;
    }

    // N3: self-parenting orbit.
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO orbits (body_id, parent_body_id, semi_major_axis_m, "
        "eccentricity, inclination_deg, lon_asc_node_deg, arg_periapsis_deg, "
        "mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2, mu_source, "
        "orbit_provenance) VALUES (?,?,1.0e11,0.1,0,0,0,0,0,1.0e20,'generated',"
        "'generated')",
        {spare, spare}, {"4025"}, "N3: self-parenting orbit");

    // N4: element range violations, one insert per violation.
    const std::pair<const char*, std::vector<Parameter>> violations[] = {
        {"e < 0", {spare, ids.star_s, 1.0e11, -0.1, 0.0, 0.0, 0.0, 0.0, 0, 1.0e20}},
        {"e >= 1", {spare, ids.star_s, 1.0e11, 1.0, 0.0, 0.0, 0.0, 0.0, 0, 1.0e20}},
        {"a <= 0", {spare, ids.star_s, 0.0, 0.1, 0.0, 0.0, 0.0, 0.0, 0, 1.0e20}},
        {"mu <= 0", {spare, ids.star_s, 1.0e11, 0.1, 0.0, 0.0, 0.0, 0.0, 0, -1.0}},
        {"epoch < 0", {spare, ids.star_s, 1.0e11, 0.1, 0.0, 0.0, 0.0, 0.0, -1, 1.0e20}},
        {"inclination > 180", {spare, ids.star_s, 1.0e11, 0.1, 181.0, 0.0, 0.0, 0.0, 0, 1.0e20}},
        {"omega >= 360", {spare, ids.star_s, 1.0e11, 0.1, 0.0, 360.0, 0.0, 0.0, 0, 1.0e20}},
    };
    for (const auto& violation : violations) {
        std::vector<Parameter> params = violation.second;
        params.push_back(std::string("generated"));
        params.push_back(std::string("generated"));
        expect_rejected_with_sqlstate(
            connection,
            "INSERT INTO orbits (body_id, parent_body_id, "
            "semi_major_axis_m, eccentricity, inclination_deg, "
            "lon_asc_node_deg, arg_periapsis_deg, mean_anomaly_at_epoch_deg, "
            "epoch_game_us, mu_m3_s2, mu_source, orbit_provenance) "
            "VALUES (?,?,?,?,?,?,?,?,?,?,?,?)",
            params, {"4025"}, std::string("N4: ") + violation.first);
    }

    // N5: quality mismatches.
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO celestial_bodies (system_id, type_key, "
        "local_designation, mass_kg, mass_quality) VALUES (?, 'planet', "
        "'Spare-2', NULL, 'measured')",
        {ids.system_a}, {"4025"}, "N5: measured quality with NULL mass");
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO celestial_bodies (system_id, type_key, "
        "local_designation, mass_kg, mass_quality) VALUES (?, 'planet', "
        "'Spare-3', 1.0e24, 'unknown')",
        {ids.system_a}, {"4025"}, "N5: unknown quality with a mass");

    // N9: orbit for nonexistent body/parent; orphan body.
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO orbits (body_id, parent_body_id, semi_major_axis_m, "
        "eccentricity, inclination_deg, lon_asc_node_deg, arg_periapsis_deg, "
        "mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2, mu_source, "
        "orbit_provenance) VALUES (?,?,1.0e11,0.1,0,0,0,0,0,1.0e20,'generated',"
        "'generated')",
        {999999999ULL, ids.star_s}, {"23000", "1452"},
        "N9: orbit for nonexistent body");
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO celestial_bodies (system_id, type_key) VALUES "
        "(999999999, 'planet')",
        {}, {"23000", "1452"}, "N9: orphan body");

    // N10: deleting a parent with orbiting children is RESTRICTED.
    expect_rejected_with_sqlstate(
        connection, "DELETE FROM celestial_bodies WHERE body_id = ?",
        {ids.planet_b}, {"23000", "1451"}, "N10: delete parent with children");
    {
        const std::uint64_t planet_b_exists = query_count(
            connection, "SELECT COUNT(*) FROM celestial_bodies WHERE body_id = ?",
            {ids.planet_b}, error);
        CHECK_MSG(planet_b_exists == 1,
                  "N10: parent still present after restricted delete");
    }

    // N16: incomplete orbit row (NOT NULL column omitted).
    // Owner criterion (phase-a proposal): "insert attempt fails on NOT
    // NULL". Under the server's STRICT_TRANS_TABLES sql_mode, omitting the
    // NOT NULL `semi_major_axis_m` column fails with native 1364
    // (ER_NO_DEFAULT_FOR_FIELD, SQLSTATE HY000); 1048 covers explicit-NULL
    // rejection and 4025 a CHECK violation, kept for completeness.
    expect_rejected_with_sqlstate(
        connection,
        "INSERT INTO orbits (body_id, parent_body_id, eccentricity, "
        "inclination_deg, lon_asc_node_deg, arg_periapsis_deg, "
        "mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2, mu_source, "
        "orbit_provenance) VALUES (?,?,0.1,0,0,0,0,0,1.0e20,'generated',"
        "'generated')",
        {spare, ids.star_s}, {"1048", "1364", "4025"},
        "N16: orbit row missing NOT NULL element");
    return true;
}

// ── Section: app-level validation live (N11–N15, incl. N12 cycle) ──────────

bool section_app_validation_live(IConnection& connection) {
    std::cout << "[app-validation-live] N11–N15 via UniverseStore\n";
    std::string error;
    UniverseStore store(connection);

    const std::uint64_t system_x =
        insert_system(connection, "K1007-TEST-APPX", false, error);
    const std::uint64_t system_y =
        insert_system(connection, "K1007-TEST-APPY", false, error);
    if (system_x == 0 || system_y == 0) {
        report(false, "app-validation systems inserted: " + error);
        return false;
    }

    // N11: cross-system parent rejected with diagnostic.
    {
        std::vector<BodyChange> bodies = {
            {system_x, "planet", "P-X", "", std::nullopt, std::nullopt},
            {system_y, "star", "S-Y", "", std::nullopt, std::nullopt},
        };
        std::vector<OrbitChange> orbits = {
            {0, 1, false, 0, 1.0e11, 0.1, 0.0, 0.0, 0.0, 0.0, 0, 1.0e20,
             "generated", "generated"},
        };
        const auto result = store.apply(bodies, orbits);
        CHECK_MSG(!result.success, "N11: cross-system parent rejected");
        bool found = false;
        for (const auto& violation : result.violations) {
            found = found ||
                    violation.code == orbit_rules::ViolationCode::
                        CrossSystemParent;
        }
        CHECK_MSG(found, "N11: CrossSystemParent diagnostic present");
    }

    // N13: type-matrix violations, each rejected.
    {
        struct Case {
            const char* label;
            std::string body_type;
            std::string parent_type;
        };
        const Case cases[] = {
            {"moon→star", "moon", "star"},
            {"planet→moon", "planet", "moon"},
            {"star→planet", "star", "planet"},
            {"asteroid_field→planet", "asteroid_field", "planet"},
        };
        for (const Case& test_case : cases) {
            std::vector<BodyChange> bodies = {
                {system_x, test_case.body_type, "T-1", "", std::nullopt,
                 std::nullopt},
                {system_x, test_case.parent_type, "T-2", "", std::nullopt,
                 std::nullopt},
            };
            std::vector<OrbitChange> orbits = {
                {0, 1, false, 0, 1.0e11, 0.1, 0.0, 0.0, 0.0, 0.0, 0, 1.0e20,
                 "generated", "generated"},
            };
            const auto result = store.apply(bodies, orbits);
            CHECK_MSG(!result.success,
                      std::string("N13: ") + test_case.label + " rejected");
        }
        // Barycenter with an orbit.
        std::vector<BodyChange> bodies = {
            {system_x, "barycenter", "T-3", "", std::nullopt, std::nullopt},
            {system_x, "star", "T-4", "", std::nullopt, std::nullopt},
        };
        std::vector<OrbitChange> orbits = {
            {0, 1, false, 0, 1.0e11, 0.1, 0.0, 0.0, 0.0, 0.0, 0, 1.0e20,
             "generated", "generated"},
        };
        const auto result = store.apply(bodies, orbits);
        CHECK_MSG(!result.success, "N13: barycenter with orbit rejected");
    }

    // N14: planet with no orbit row → the locked-view validation rejects
    // any subsequent write to the system (root rule).
    {
        const std::uint64_t system_z =
            insert_system(connection, "K1007-TEST-APPZ", false, error);
        if (system_z == 0) {
            report(false, "N14 system inserted: " + error);
            return false;
        }
        // Direct SQL bypass inserts an orbitless planet (SQL-legal).
        const std::uint64_t rogue = insert_body_direct(
            connection, system_z, "planet", "Rogue", std::nullopt, error);
        if (rogue == 0) {
            report(false, "N14 rogue planet inserted: " + error);
            return false;
        }
        std::vector<BodyChange> bodies = {
            {system_z, "star", "Z-Star", "", std::nullopt, std::nullopt},
        };
        const auto result = store.apply(bodies, {});
        CHECK_MSG(!result.success, "N14: write rejected with orbitless planet");
        bool found = false;
        for (const auto& violation : result.violations) {
            found = found || violation.code ==
                                orbit_rules::ViolationCode::
                                    NonRootWithoutOrbit;
        }
        CHECK_MSG(found, "N14: NonRootWithoutOrbit diagnostic present");
    }

    // N12: cycle via ancestor re-entry. Direct SQL creates an SQL-legal but
    // app-illegal cyclic chain X→Y→Z→X; any subsequent validated write must
    // be rejected by the cycle detector.
    {
        const std::uint64_t system_w =
            insert_system(connection, "K1007-TEST-APPW", false, error);
        if (system_w == 0) {
            report(false, "N12 system inserted: " + error);
            return false;
        }
        const std::uint64_t body_x = insert_body_direct(
            connection, system_w, "planet", "CX", std::nullopt, error);
        const std::uint64_t body_y = insert_body_direct(
            connection, system_w, "planet", "CY", std::nullopt, error);
        const std::uint64_t body_z = insert_body_direct(
            connection, system_w, "star", "CZ", std::nullopt, error);
        if (body_x == 0 || body_y == 0 || body_z == 0) {
            report(false, "N12 bodies inserted: " + error);
            return false;
        }
        const bool chain_ok =
            insert_orbit_direct(connection, body_x, body_y, 1.0e11, 0.1, 0.0,
                                0.0, 0.0, 0.0, 0, 1.0e20, "generated", error) &&
            insert_orbit_direct(connection, body_y, body_z, 1.0e11, 0.1, 0.0,
                                0.0, 0.0, 0.0, 0, 1.0e20, "generated", error) &&
            insert_orbit_direct(connection, body_z, body_x, 1.0e11, 0.1, 0.0,
                                0.0, 0.0, 0.0, 0, 1.0e20, "generated", error);
        CHECK_MSG(chain_ok, "N12: cyclic chain inserted via direct SQL: " +
                                error);
        // Any validated write to the system must now be rejected.
        std::vector<BodyChange> bodies = {
            {system_w, "asteroid_field", "CW", "", std::nullopt, std::nullopt},
        };
        const auto result = store.apply(bodies, {});
        CHECK_MSG(!result.success, "N12: write rejected with cyclic view");
        bool found = false;
        for (const auto& violation : result.violations) {
            found = found || violation.code ==
                                orbit_rules::ViolationCode::CycleDetected;
        }
        CHECK_MSG(found, "N12: CycleDetected diagnostic present");

        // The planted corruption has served its purpose (the cycle
        // detector is proven); remove the fixture's illegal orbit rows so
        // the final integrity sweep sees only legitimately committed
        // state. Scoped to this fixture's bodies; the (harmless) bodies
        // themselves are removed by the end-of-run cleanup.
        std::vector<Parameter> corrupt_params;
        corrupt_params.push_back(body_x);
        corrupt_params.push_back(body_y);
        corrupt_params.push_back(body_z);
        CHECK_MSG(exec(connection,
                       "DELETE FROM orbits WHERE body_id IN (?,?,?)",
                       corrupt_params, nullptr, error),
                  "N12: corrupted fixture orbits removed: " + error);
    }

    // N15: count limits — 12 planets committed; the 13th is rejected.
    {
        const std::uint64_t system_v =
            insert_system(connection, "K1007-TEST-APPV", false, error);
        if (system_v == 0) {
            report(false, "N15 system inserted: " + error);
            return false;
        }
        const std::uint64_t star = insert_body_direct(
            connection, system_v, "star", "V-Star", std::nullopt, error);
        if (star == 0) {
            report(false, "N15 star inserted: " + error);
            return false;
        }
        for (std::size_t i = 0; i < 12; ++i) {
            // uq_bodies_system_designation: each planet needs a unique
            // designation within the system.
            const std::string planet_designation =
                "V-P-" + std::to_string(i);
            const std::uint64_t planet = insert_body_direct(
                connection, system_v, "planet", planet_designation,
                std::nullopt, error);
            if (planet == 0) {
                report(false, "N15 planet inserted: " + error);
                return false;
            }
            if (!insert_orbit_direct(connection, planet, star, 1.0e11, 0.1,
                                     0.0, 0.0, 0.0, 0.0, 0, 1.0e20,
                                     "generated", error)) {
                report(false, "N15 planet orbit inserted: " + error);
                return false;
            }
        }
        std::vector<BodyChange> bodies = {
            {system_v, "planet", "V-P-13", "", std::nullopt, std::nullopt},
        };
        std::vector<OrbitChange> orbits = {
            {0, 0, true, star, 1.0e11, 0.1, 0.0, 0.0, 0.0, 0.0, 0, 1.0e20,
             "generated", "generated"},
        };
        const auto result = store.apply(bodies, orbits);
        CHECK_MSG(!result.success, "N15: 13th planet rejected");
        bool found = false;
        for (const auto& violation : result.violations) {
            found = found || violation.code ==
                                orbit_rules::ViolationCode::
                                    PlanetCountExceeded;
        }
        CHECK_MSG(found, "N15: PlanetCountExceeded diagnostic present");
        // The rejected planet must not exist.
        const std::uint64_t rejected_exists = query_count(
            connection,
            "SELECT COUNT(*) FROM celestial_bodies WHERE local_designation = "
            "'V-P-13'",
            {}, error);
        CHECK_MSG(rejected_exists == 0, "N15: rejected planet not persisted");
    }
    return true;
}

// ── Section: concurrency (P17, N25 — plan §6.2) ────────────────────────────

// Provider thread-affinity contract (verified empirically 2026-12-14):
// a connection is bound to its owning thread — using it from another
// thread fails at transaction begin with "Connection is invalid, busy,
// or already has a transaction" (ErrorCode::InvalidState, no SQLSTATE).
// The SDK recipes agree: "connections are not concurrent-use objects"
// and a leased connection must not be shared across threads. Every
// worker thread below therefore creates its OWN connection inside the
// thread, uses it exclusively, and closes it before the thread exits.
// factory->connect() calls are staggered so two threads never connect
// concurrently (factory thread-safety is not a published provider
// contract).
bool section_concurrency(IConnection& connection_primary,
                         hisha::database::IConnectionFactory& factory,
                         const hisha::database::ConnectionOptions& options,
                         hisha::database::ICredentialSource& credentials) {
    std::cout << "[concurrency] N25 serialized writers + sweep + P17\n";
    std::string error;

    // Per-session lock-wait timeouts: a stuck interleave fails the test
    // rather than hanging it. Worker-thread connections set the same
    // timeout inside open_thread_connection().
    CHECK_MSG(exec(connection_primary,
                    "SET SESSION innodb_lock_wait_timeout = 10", {}, nullptr,
                    error),
              "primary lock-wait timeout set: " + error);

    UniverseStore primary_store(connection_primary);

    // Opens a dedicated connection for the CALLING thread and sets its
    // bounded lock-wait timeout. Returns nullptr with a diagnostic on
    // failure (never leaks the connection).
    auto open_thread_connection =
        [&](std::string& error_out) -> std::unique_ptr<IConnection> {
        auto result = factory.connect(options,
                                      hisha::database::DatabaseLimits{},
                                      credentials);
        if (!result) {
            error_out = error_text(result.error());
            return nullptr;
        }
        auto connection = std::move(result).value();
        std::string setup_error;
        if (!exec(*connection,
                  "SET SESSION innodb_lock_wait_timeout = 10", {}, nullptr,
                  setup_error)) {
            error_out = "lock-wait timeout setup failed: " + setup_error;
            connection->close();
            return nullptr;
        }
        return connection;
    };

    // N25 (owner-adjudicated 2026-12-14 — see assignment-progress.md):
    //
    // The plan's literal N25 — a concurrent write closing a cycle — is
    // STRUCTURALLY UNREACHABLE through the store API. The R1 parent-type
    // matrix (planet → star|barycenter, moon → planet|barycenter,
    // star → barycenter, asteroid_field → star|barycenter, barycenter →
    // no orbit allowed) admits no type-valid cycle: a barycenter can
    // never be an orbiting body, and every remaining parent type ranks
    // strictly below its child (moon > planet > star > barycenter;
    // asteroid_field > star). Cycles remain reachable ONLY through
    // direct SQL, which the separate N12 negative test covers. Per the
    // owner's decision, N25 instead demonstrates transaction
    // serialization and post-lock revalidation with VALID concurrent
    // hierarchy modifications on two independent connections:
    //
    //   phase 1: A holds the system-row lock in a raw transaction and
    //     commits a 12th planet; B's validated write of a 13th planet
    //     blocks behind A, then is REJECTED against the committed state
    //     (PlanetCountExceeded); B's rollback leaves no residue.
    //   phase 2: A holds the lock; B's valid moon insert blocks, then
    //     SUCCEEDS after A commits.
    //   finally: an integrity sweep (same-system parents, R1 type
    //     matrix, duplicate orbits, planet limit) over all test systems.
    //
    // Serialization evidence: had B not been serialized behind A, B
    // would have observed 11 committed planets and its 13th-planet
    // proposal would have SUCCEEDED (11+1 = 12 ≤ limit). The observed
    // PlanetCountExceeded proves B's locked-view load happened only
    // after A's commit.
    {
        const std::uint64_t system_n =
            insert_system(connection_primary, "K1007-TEST-CONC-N", false,
                          error);
        if (system_n == 0) {
            report(false, "N25 system inserted: " + error);
            return false;
        }
        const std::uint64_t star_n = insert_body_direct(
            connection_primary, system_n, "star", "N-Star", std::nullopt,
            error);
        if (star_n == 0) {
            report(false, "N25 star inserted: " + error);
            return false;
        }
        // 11 committed planets (the limit is 12).
        for (std::size_t i = 0; i < 11; ++i) {
            // uq_bodies_system_designation: each planet needs a unique
            // designation within the system (N-P-0 .. N-P-10; session A
            // below adds N-P-12).
            const std::string seed_designation = "N-P-" + std::to_string(i);
            const std::uint64_t planet = insert_body_direct(
                connection_primary, system_n, "planet", seed_designation,
                std::nullopt, error);
            if (planet == 0 ||
                !insert_orbit_direct(connection_primary, planet, star_n,
                                     1.0e11, 0.1, 0.0, 0.0, 0.0, 0.0, 0,
                                     1.0e20, "generated", error)) {
                report(false, "N25 seed planet inserted: " + error);
                return false;
            }
        }

        // Session A: raw transaction — lock the system row, then insert
        // the 12th planet WITHOUT committing. The uncommitted row is
        // invisible to session B until A commits.
        auto tx_n_result = connection_primary.begin(
            hisha::database::TransactionOptions{});
        if (!tx_n_result) {
            report(false, "N25: session-A begin failed: " +
                              error_text(tx_n_result.error()));
            return false;
        }
        auto session_a = std::move(tx_n_result).value();
        {
            std::vector<Parameter> lock_params;
            lock_params.push_back(system_n);
            auto lock_prepared = session_a.prepare(
                "SELECT system_id FROM systems WHERE system_id = ? "
                "FOR UPDATE");
            if (!lock_prepared) {
                report(false, "N25: session-A lock prepare failed: " +
                                  error_text(lock_prepared.error()));
                (void)session_a.rollback();
                return false;
            }
            auto lock_result = lock_prepared.value()->query(lock_params);
            if (!lock_result) {
                report(false, "N25: session-A lock failed: " +
                                  error_text(lock_result.error()));
                (void)session_a.rollback();
                return false;
            }
            // Fully consume the result set before the next prepare: an
            // unfinished result leaves the transaction backend busy and
            // further prepares are refused (same consumption pattern
            // UniverseStore uses for its lock queries).
            {
                auto& lock_rows = lock_result.value();
                for (;;) {
                    auto next = lock_rows->next();
                    if (!next) {
                        report(false,
                               "N25: session-A lock iteration failed: " +
                                   error_text(next.error()));
                        (void)session_a.rollback();
                        return false;
                    }
                    if (!next.value()) {
                        break;
                    }
                }
            }

            // Raw insert of the 12th planet inside session A's
            // transaction (same SQL the store would use).
            auto body_prepared = session_a.prepare(
                "INSERT INTO celestial_bodies (system_id, type_key, "
                "local_designation, mass_kg, mass_quality) VALUES "
                "(?,?,?,?,?)");
            if (!body_prepared) {
                report(false, "N25: session-A body prepare failed: " +
                                  error_text(body_prepared.error()));
                (void)session_a.rollback();
                return false;
            }
            std::vector<Parameter> body_params;
            body_params.push_back(system_n);
            body_params.push_back(std::string("planet"));
            body_params.push_back(std::string("N-P-12"));
            body_params.push_back(Null{});
            body_params.push_back(std::string("unknown"));
            auto body_executed = body_prepared.value()->execute(body_params);
            std::uint64_t body_12 = 0;
            if (body_executed) {
                body_12 = body_executed.value().last_insert_id;
            }
            if (body_12 == 0) {
                report(false, "N25: session-A body insert failed: " +
                                  (body_executed
                                       ? std::string("no last_insert_id")
                                       : error_text(body_executed.error())));
                (void)session_a.rollback();
                return false;
            }

            auto orbit_prepared = session_a.prepare(
                "INSERT INTO orbits (body_id, parent_body_id, "
                "semi_major_axis_m, eccentricity, inclination_deg, "
                "lon_asc_node_deg, arg_periapsis_deg, "
                "mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2, "
                "mu_source, orbit_provenance) VALUES "
                "(?,?,?,?,?,?,?,?,?,?,?,?)");
            if (!orbit_prepared) {
                report(false, "N25: session-A orbit prepare failed: " +
                                  error_text(orbit_prepared.error()));
                (void)session_a.rollback();
                return false;
            }
            std::vector<Parameter> orbit_params;
            orbit_params.push_back(body_12);
            orbit_params.push_back(star_n);
            orbit_params.push_back(1.0e11);
            orbit_params.push_back(0.1);
            orbit_params.push_back(0.0);
            orbit_params.push_back(0.0);
            orbit_params.push_back(0.0);
            orbit_params.push_back(0.0);
            orbit_params.push_back(std::int64_t{0});
            orbit_params.push_back(1.0e20);
            orbit_params.push_back(std::string("generated"));
            orbit_params.push_back(std::string("generated"));
            auto orbit_executed = orbit_prepared.value()->execute(orbit_params);
            if (!orbit_executed) {
                report(false, "N25: session-A orbit insert failed: " +
                                  error_text(orbit_executed.error()));
                (void)session_a.rollback();
                return false;
            }
        } // all session-A statements released before commit

        // Session B (independent connection, store path): a validated
        // write of the 13th planet. It must block on A's system-row lock.
        std::atomic<bool> b_done{false};
        bool b_success = false;
        bool b_rolled_back = false;
        std::string b_error;
        int b_attempts = 0;
        std::vector<orbit_rules::Violation> b_violations;
        std::thread b_thread([&] {
            std::string connect_error;
            auto b_connection = open_thread_connection(connect_error);
            if (!b_connection) {
                b_error = "B connection failed: " + connect_error;
                b_done = true;
                return;
            }
            UniverseStore b_store(*b_connection);
            const auto b_result = b_store.apply(
                {BodyChange{system_n, "planet", "N-P-13", "", std::nullopt,
                            std::nullopt}},
                {OrbitChange{0, 0, true, star_n, 1.0e11, 0.1, 0.0, 0.0, 0.0,
                             0.0, 0, 1.0e20, "generated", "generated"}});
            b_success = b_result.success;
            b_rolled_back = b_result.rolled_back;
            b_error = b_result.error;
            b_attempts = b_result.attempts;
            b_violations = b_result.violations;
            b_connection->close();
            b_done = true;
        });

        // Bounded wait: B must still be blocked while A holds the lock.
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        const bool b_blocked = !b_done.load();

        auto a_commit = session_a.commit();
        b_thread.join();

        // Diagnostic line: B's full result identity (one bounded line).
        std::cout << "[N25 phase 1] B result: success=" << b_success
                  << " rolled_back=" << b_rolled_back
                  << " attempts=" << b_attempts
                  << " violations=" << b_violations.size()
                  << " error='" << b_error << "'\n";

        CHECK_MSG(b_blocked,
                  "N25 phase 1: session B still blocked on the system-row "
                  "lock while A held it");
        const bool a_committed = static_cast<bool>(a_commit);
        CHECK_MSG(a_committed,
                  "N25 phase 1: session-A commit" +
                      (a_committed ? std::string()
                                   : ": " + error_text(a_commit.error())));
        CHECK_MSG(!b_success,
                  "N25 phase 1: session B rejected the 13th planet against "
                  "the committed state");
        bool planet_count_violation = false;
        for (const auto& violation : b_violations) {
            if (violation.code ==
                orbit_rules::ViolationCode::PlanetCountExceeded) {
                planet_count_violation = true;
            }
        }
        CHECK_MSG(planet_count_violation,
                  "N25 phase 1: B's rejection is PlanetCountExceeded "
                  "(post-lock revalidation against the committed state, "
                  "not a lock timeout)");
        CHECK_MSG(b_rolled_back,
                  "N25 phase 1: B rolled back cleanly");

        // A's 12th planet committed; B left no residue.
        const std::uint64_t planet_total = query_count(
            connection_primary,
            "SELECT COUNT(*) FROM celestial_bodies WHERE system_id = ? AND "
            "type_key = 'planet'",
            {system_n}, error);
        CHECK_MSG(planet_total == 12,
                  "N25 phase 1: exactly 12 planets committed, got " +
                      std::to_string(planet_total));
        const std::uint64_t residue = query_count(
            connection_primary,
            "SELECT COUNT(*) FROM celestial_bodies WHERE system_id = ? AND "
            "local_designation = 'N-P-13'",
            {system_n}, error);
        CHECK_MSG(residue == 0,
                  "N25 phase 1: B's rollback left no residue, got " +
                      std::to_string(residue));
    }

    // N25 phase 2: a VALID concurrent writer. A holds the system-row
    // lock; B's valid moon insert blocks, then succeeds after A commits
    // (post-lock revalidation passes against the committed state).
    {
        const std::uint64_t system_m =
            insert_system(connection_primary, "K1007-TEST-CONC-M", false,
                          error);
        if (system_m == 0) {
            report(false, "N25 phase 2 system inserted: " + error);
            return false;
        }
        const std::uint64_t star_m = insert_body_direct(
            connection_primary, system_m, "star", "M-Star", std::nullopt,
            error);
        const std::uint64_t planet_m = insert_body_direct(
            connection_primary, system_m, "planet", "M-P", std::nullopt,
            error);
        if (star_m == 0 || planet_m == 0 ||
            !insert_orbit_direct(connection_primary, planet_m, star_m, 1.0e11,
                                 0.1, 0.0, 0.0, 0.0, 0.0, 0, 1.0e20,
                                 "generated", error)) {
            report(false, "N25 phase 2 seed inserted: " + error);
            return false;
        }

        auto tx_m_result = connection_primary.begin(
            hisha::database::TransactionOptions{});
        if (!tx_m_result) {
            report(false, "N25 phase 2: session-A begin failed: " +
                              error_text(tx_m_result.error()));
            return false;
        }
        auto session_a2 = std::move(tx_m_result).value();
        {
            std::vector<Parameter> lock_params;
            lock_params.push_back(system_m);
            auto lock_prepared = session_a2.prepare(
                "SELECT system_id FROM systems WHERE system_id = ? "
                "FOR UPDATE");
            if (!lock_prepared) {
                report(false, "N25 phase 2: lock prepare failed: " +
                                  error_text(lock_prepared.error()));
                (void)session_a2.rollback();
                return false;
            }
            auto lock_result = lock_prepared.value()->query(lock_params);
            if (!lock_result) {
                report(false, "N25 phase 2: lock failed: " +
                                  error_text(lock_result.error()));
                (void)session_a2.rollback();
                return false;
            }
            // Consume the result set before commit (backend-busy contract,
            // see phase 1).
            {
                auto& lock_rows = lock_result.value();
                for (;;) {
                    auto next = lock_rows->next();
                    if (!next) {
                        report(false,
                               "N25 phase 2: lock iteration failed: " +
                                   error_text(next.error()));
                        (void)session_a2.rollback();
                        return false;
                    }
                    if (!next.value()) {
                        break;
                    }
                }
            }
        }

        // B: a VALID moon insert through the store on the secondary
        // connection. moon → planet is type-legal and within limits.
        std::atomic<bool> b2_done{false};
        bool b2_success = false;
        bool b2_rolled_back = false;
        std::string b2_error;
        std::thread b2_thread([&] {
            std::string connect_error;
            auto b2_connection = open_thread_connection(connect_error);
            if (!b2_connection) {
                b2_error = "B2 connection failed: " + connect_error;
                b2_done = true;
                return;
            }
            UniverseStore b2_store(*b2_connection);
            const auto b2_result = b2_store.apply(
                {BodyChange{system_m, "moon", "M-M-1", "", std::nullopt,
                            std::nullopt}},
                {OrbitChange{0, 0, true, planet_m, 4.2e8, 0.02, 0.0, 0.0,
                             0.0, 0.0, 0, 1.26692e17, "generated",
                             "generated"}});
            b2_success = b2_result.success;
            b2_rolled_back = b2_result.rolled_back;
            b2_error = b2_result.error;
            b2_done = true;
            b2_connection->close();
        });

        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        const bool b2_blocked = !b2_done.load();

        auto a2_commit = session_a2.commit();
        b2_thread.join();

        // Diagnostic line: B2's full result identity (one bounded line).
        std::cout << "[N25 phase 2] B result: success=" << b2_success
                  << " rolled_back=" << b2_rolled_back
                  << " error='" << b2_error << "'\n";

        CHECK_MSG(b2_blocked,
                  "N25 phase 2: session B still blocked on the system-row "
                  "lock while A held it");
        const bool a2_committed = static_cast<bool>(a2_commit);
        CHECK_MSG(a2_committed,
                  "N25 phase 2: session-A commit" +
                      (a2_committed ? std::string()
                                    : ": " + error_text(a2_commit.error())));
        CHECK_MSG(b2_success,
                  "N25 phase 2: B's valid moon insert succeeded after A "
                  "committed (post-lock revalidation passed)");

        const std::uint64_t moon_total = query_count(
            connection_primary,
            "SELECT COUNT(*) FROM celestial_bodies WHERE system_id = ? AND "
            "type_key = 'moon'",
            {system_m}, error);
        CHECK_MSG(moon_total == 1,
                  "N25 phase 2: exactly one moon committed, got " +
                      std::to_string(moon_total));
    }

    // Final integrity sweep over ALL test systems: every committed orbit
    // must stay inside its system, respect the R1 parent-type matrix, be
    // unique per body, and every system must respect the planet limit.
    {
        const std::uint64_t cross_system = query_count(
            connection_primary,
            "SELECT COUNT(*) FROM orbits o "
            "JOIN celestial_bodies b ON b.body_id = o.body_id "
            "JOIN celestial_bodies p ON p.body_id = o.parent_body_id "
            "JOIN systems s ON s.system_id = b.system_id "
            "WHERE s.internal_designation LIKE 'K1007-TEST-%' AND "
            "b.system_id != p.system_id",
            {}, error);
        CHECK_MSG(cross_system == 0,
                  "N25 integrity sweep: no cross-system parents, got " +
                      std::to_string(cross_system));

        const std::uint64_t bad_parent_type = query_count(
            connection_primary,
            "SELECT COUNT(*) FROM orbits o "
            "JOIN celestial_bodies b ON b.body_id = o.body_id "
            "JOIN celestial_bodies p ON p.body_id = o.parent_body_id "
            "JOIN systems s ON s.system_id = b.system_id "
            "WHERE s.internal_designation LIKE 'K1007-TEST-%' AND NOT ("
            "(b.type_key = 'planet' AND p.type_key IN ('star',"
            "'barycenter')) OR "
            "(b.type_key = 'moon' AND p.type_key IN ('planet',"
            "'barycenter')) OR "
            "(b.type_key = 'star' AND p.type_key = 'barycenter') OR "
            "(b.type_key = 'asteroid_field' AND p.type_key IN ('star',"
            "'barycenter')))",
            {}, error);
        CHECK_MSG(bad_parent_type == 0,
                  "N25 integrity sweep: R1 parent-type matrix holds, got " +
                      std::to_string(bad_parent_type));

        const std::uint64_t duplicate_orbits = query_count(
            connection_primary,
            "SELECT COUNT(*) FROM (SELECT o.body_id FROM orbits o "
            "JOIN celestial_bodies b ON b.body_id = o.body_id "
            "JOIN systems s ON s.system_id = b.system_id "
            "WHERE s.internal_designation LIKE 'K1007-TEST-%' "
            "GROUP BY o.body_id HAVING COUNT(*) > 1) dup",
            {}, error);
        CHECK_MSG(duplicate_orbits == 0,
                  "N25 integrity sweep: no duplicate orbits, got " +
                      std::to_string(duplicate_orbits));

        const std::uint64_t over_limit = query_count(
            connection_primary,
            "SELECT COUNT(*) FROM (SELECT b.system_id FROM "
            "celestial_bodies b JOIN systems s ON s.system_id = "
            "b.system_id WHERE s.internal_designation LIKE "
            "'K1007-TEST-%' AND b.type_key = 'planet' GROUP BY "
            "b.system_id HAVING COUNT(*) > 12) ovl",
            {}, error);
        CHECK_MSG(over_limit == 0,
                  "N25 integrity sweep: planet limit respected in every "
                  "test system, got " +
                      std::to_string(over_limit));
    }

    // P17: concurrent valid writers serialize; count limit holds.
    {
        const std::uint64_t system_t =
            insert_system(connection_primary, "K1007-TEST-CONC-T", false,
                          error);
        if (system_t == 0) {
            report(false, "P17 system inserted: " + error);
            return false;
        }
        const std::uint64_t star = insert_body_direct(
            connection_primary, system_t, "star", "T-Star", std::nullopt,
            error);
        if (star == 0) {
            report(false, "P17 star inserted: " + error);
            return false;
        }
        for (std::size_t i = 0; i < 10; ++i) {
            // uq_bodies_system_designation: each planet needs a unique
            // designation within the system.
            const std::string seed_designation = "T-P-" + std::to_string(i);
            const std::uint64_t planet = insert_body_direct(
                connection_primary, system_t, "planet", seed_designation,
                std::nullopt, error);
            if (planet == 0 ||
                !insert_orbit_direct(connection_primary, planet, star, 1.0e11,
                                     0.1, 0.0, 0.0, 0.0, 0.0, 0, 1.0e20,
                                     "generated", error)) {
                report(false, "P17 seed planet inserted: " + error);
                return false;
            }
        }

        // Two writers each add one planet (10 → 11 → 12) with controlled
        // overlap; both must commit. Each writer runs on its own thread
        // with its OWN dedicated connection (provider thread-affinity
        // contract; see the section comment above).
        std::atomic<int> start_gate{0};
        std::atomic<bool> writer_a_done{false};
        std::atomic<bool> writer_b_done{false};
        std::atomic<bool> writer_a_ok{false};
        std::atomic<bool> writer_b_ok{false};
        std::atomic<bool> writer_a_connected{false};
        std::atomic<bool> writer_a_conn_failed{false};
        auto writer = [&](std::atomic<bool>& done_flag,
                          std::atomic<bool>& ok_flag,
                          std::atomic<bool>* connected_flag,
                          std::atomic<bool>* conn_failed_flag,
                          const char* tag) {
            std::string connect_error;
            auto connection = open_thread_connection(connect_error);
            if (!connection) {
                std::cout << "[P17 " << tag
                          << "] dedicated connection failed: "
                          << connect_error << "\n";
                if (conn_failed_flag != nullptr) {
                    conn_failed_flag->store(true);
                }
                done_flag = true;
                return;
            }
            if (connected_flag != nullptr) {
                connected_flag->store(true);
            }
            UniverseStore local_store(*connection);
            while (start_gate.load() < 2) {
                std::this_thread::yield();
            }
            std::vector<BodyChange> bodies = {
                {system_t, "planet", "", "", std::nullopt, std::nullopt},
            };
            std::vector<OrbitChange> orbits = {
                {0, 0, true, star, 1.0e11, 0.1, 0.0, 0.0, 0.0, 0.0, 0, 1.0e20,
                 "generated", "generated"},
            };
            const auto result = local_store.apply(bodies, orbits);
            std::cout << "[P17 " << tag << "] apply: success="
                      << result.success
                      << (result.error.empty()
                              ? std::string()
                              : ": " + result.error)
                      << "\n";
            ok_flag = result.success;
            connection->close();
            done_flag = true;
        };
        std::thread writer_a([&] {
            writer(writer_a_done, writer_a_ok, &writer_a_connected,
                   &writer_a_conn_failed, "A");
        });

        // Stagger: writer B must not call factory->connect() while writer
        // A is still connecting (factory thread-safety is not a published
        // provider contract). Bounded wait; connect_timeout is 5 s.
        {
            const auto deadline = std::chrono::steady_clock::now() +
                                  std::chrono::seconds(15);
            while (!writer_a_connected.load() &&
                   !writer_a_conn_failed.load() &&
                   std::chrono::steady_clock::now() < deadline) {
                std::this_thread::yield();
            }
        }
        CHECK_MSG(writer_a_connected.load(),
                  "P17: writer A dedicated connection established");
        if (!writer_a_connected.load()) {
            writer_a.join();
            return false;
        }

        std::thread writer_b([&] {
            writer(writer_b_done, writer_b_ok, nullptr, nullptr, "B");
        });
        start_gate = 2;
        writer_a.join();
        writer_b.join();
        CHECK_MSG(writer_a_ok.load() && writer_b_ok.load(),
                  "P17: both concurrent valid writers committed");

        std::vector<Row> rows;
        CHECK_MSG(query(connection_primary,
                        "SELECT COUNT(*) FROM celestial_bodies b JOIN orbits "
                        "o ON o.body_id = b.body_id WHERE b.system_id = ? AND "
                        "b.type_key = 'planet'",
                        {system_t}, rows, error) &&
                      rows.size() == 1,
                  "P17: planet count query: " + error);
        if (rows.size() == 1) {
            std::uint64_t planet_count = 0;
            CHECK_MSG(cell_u64(rows[0][0], planet_count) && planet_count == 12,
                      "P17: exactly 12 planets after both writers, got " +
                          std::to_string(planet_count));
        }

        // A third writer attempting the 13th planet is rejected; the limit
        // state is never exceeded.
        std::vector<BodyChange> bodies = {
            {system_t, "planet", "T-P-13", "", std::nullopt, std::nullopt},
        };
        std::vector<OrbitChange> orbits = {
            {0, 0, true, star, 1.0e11, 0.1, 0.0, 0.0, 0.0, 0.0, 0, 1.0e20,
             "generated", "generated"},
        };
        const auto third = primary_store.apply(bodies, orbits);
        CHECK_MSG(!third.success, "P17: 13th planet rejected");
        const std::uint64_t final_count = query_count(
            connection_primary,
            "SELECT COUNT(*) FROM celestial_bodies b JOIN orbits o ON "
            "o.body_id = b.body_id WHERE b.system_id = ? AND b.type_key = "
            "'planet'",
            {system_t}, error);
        CHECK_MSG(final_count == 12,
                  "P17: over-limit state never queryable (count stays 12), "
                  "got " +
                      std::to_string(final_count));
    }
    return true;
}

// ── Section: cleanup and residue verification (N23 scope) ──────────────────

bool section_cleanup(IConnection& connection) {
    std::cout << "[cleanup] removing test residue\n";
    std::string error;

    // Child tables before parents (FK order). Every statement is scoped to
    // K1007-TEST fixtures only; seeds, migration history and any preexisting
    // data are never touched.
    const char* cleanup_statements[] = {
        "DELETE FROM asteroid_field_properties WHERE body_id IN "
        "(SELECT body_id FROM celestial_bodies WHERE system_id IN "
        "(SELECT system_id FROM systems WHERE internal_designation LIKE "
        "'K1007-TEST-%'))",
        "DELETE FROM body_provenance WHERE body_id IN "
        "(SELECT body_id FROM celestial_bodies WHERE system_id IN "
        "(SELECT system_id FROM systems WHERE internal_designation LIKE "
        "'K1007-TEST-%'))",
        "DELETE FROM orbits WHERE body_id IN "
        "(SELECT body_id FROM celestial_bodies WHERE system_id IN "
        "(SELECT system_id FROM systems WHERE internal_designation LIKE "
        "'K1007-TEST-%')) OR parent_body_id IN "
        "(SELECT body_id FROM celestial_bodies WHERE system_id IN "
        "(SELECT system_id FROM systems WHERE internal_designation LIKE "
        "'K1007-TEST-%'))",
        "DELETE FROM catalog_observations WHERE ingest_batch = "
        "'K1007-TEST-BATCH' OR source_id IN (SELECT source_id FROM "
        "catalog_sources WHERE source_key LIKE 'K1007-TEST-%') OR "
        "subject_body_id IN (SELECT body_id FROM celestial_bodies WHERE "
        "system_id IN (SELECT system_id FROM systems WHERE "
        "internal_designation LIKE 'K1007-TEST-%')) OR subject_system_id IN "
        "(SELECT system_id FROM systems WHERE internal_designation LIKE "
        "'K1007-TEST-%')",
        "DELETE FROM system_catalog_ids WHERE source_id IN "
        "(SELECT source_id FROM catalog_sources WHERE source_key LIKE "
        "'K1007-TEST-%') OR system_id IN (SELECT system_id FROM systems "
        "WHERE internal_designation LIKE 'K1007-TEST-%')",
        "DELETE FROM generation_runs WHERE generator_key LIKE 'K1007-TEST-%'",
        "DELETE FROM catalog_sources WHERE source_key LIKE 'K1007-TEST-%'",
        "DELETE FROM celestial_bodies WHERE system_id IN (SELECT system_id "
        "FROM systems WHERE internal_designation LIKE 'K1007-TEST-%')",
        "DELETE FROM systems WHERE internal_designation LIKE 'K1007-TEST-%'",
        // Scoped to the singleton test clock row (ck_clock_singleton
        // enforces clock_id = 1); cleanup removes ONLY test-generated data.
        "DELETE FROM simulation_clock WHERE clock_id = 1",
    };
    for (const char* statement : cleanup_statements) {
        CHECK_MSG(exec(connection, statement, {}, nullptr, error),
                  std::string("cleanup: ") + statement + " — " + error);
    }

    // Residue verification (K1007-004 LIVE6 update): this test creates
    // ONLY K1007-TEST fixtures, so residue must be zero WITHIN that scope.
    // The database may legitimately contain rows owned by other assignments
    // (e.g. the K1007-004 catalog import: systems, bodies, observations,
    // sources, provenance), which are never test residue. The predicates
    // mirror the cleanup scope above; every fixture survives cleanup only
    // as a failed CHECK_MSG above or a non-zero scoped count here (bodies
    // cascade-delete with their system, so no fixture can outlive its
    // anchor). Seeds and migration history are global: this test never
    // writes them.
    const std::pair<const char*, std::uint64_t> expected[] = {
        {"SELECT COUNT(*) FROM systems WHERE internal_designation LIKE "
         "'K1007-TEST-%'", 0},
        {"SELECT COUNT(*) FROM celestial_bodies WHERE system_id IN "
         "(SELECT system_id FROM systems WHERE internal_designation LIKE "
         "'K1007-TEST-%')", 0},
        {"SELECT COUNT(*) FROM orbits WHERE body_id IN "
         "(SELECT body_id FROM celestial_bodies WHERE system_id IN "
         "(SELECT system_id FROM systems WHERE internal_designation LIKE "
         "'K1007-TEST-%')) OR parent_body_id IN "
         "(SELECT body_id FROM celestial_bodies WHERE system_id IN "
         "(SELECT system_id FROM systems WHERE internal_designation LIKE "
         "'K1007-TEST-%'))", 0},
        {"SELECT COUNT(*) FROM asteroid_field_properties WHERE body_id IN "
         "(SELECT body_id FROM celestial_bodies WHERE system_id IN "
         "(SELECT system_id FROM systems WHERE internal_designation LIKE "
         "'K1007-TEST-%'))", 0},
        {"SELECT COUNT(*) FROM body_provenance WHERE body_id IN "
         "(SELECT body_id FROM celestial_bodies WHERE system_id IN "
         "(SELECT system_id FROM systems WHERE internal_designation LIKE "
         "'K1007-TEST-%'))", 0},
        {"SELECT COUNT(*) FROM catalog_observations WHERE ingest_batch = "
         "'K1007-TEST-BATCH' OR source_id IN (SELECT source_id FROM "
         "catalog_sources WHERE source_key LIKE 'K1007-TEST-%') OR "
         "subject_body_id IN (SELECT body_id FROM celestial_bodies WHERE "
         "system_id IN (SELECT system_id FROM systems WHERE "
         "internal_designation LIKE 'K1007-TEST-%')) OR subject_system_id "
         "IN (SELECT system_id FROM systems WHERE internal_designation "
         "LIKE 'K1007-TEST-%')", 0},
        {"SELECT COUNT(*) FROM system_catalog_ids WHERE source_id IN "
         "(SELECT source_id FROM catalog_sources WHERE source_key LIKE "
         "'K1007-TEST-%') OR system_id IN (SELECT system_id FROM systems "
         "WHERE internal_designation LIKE 'K1007-TEST-%')", 0},
        {"SELECT COUNT(*) FROM generation_runs WHERE generator_key LIKE "
         "'K1007-TEST-%'", 0},
        {"SELECT COUNT(*) FROM catalog_sources WHERE source_key LIKE "
         "'K1007-TEST-%'", 0},
        {"SELECT COUNT(*) FROM simulation_clock WHERE clock_id = 1", 0},
        {"SELECT COUNT(*) FROM game_constants", 14},
        {"SELECT COUNT(*) FROM body_types", 5},
        // K1007-013: V001–V009 (additive update; the
        // migration history is global and the test never writes it).
        {"SELECT COUNT(*) FROM schema_migrations", 12},
    };
    for (const auto& [sql, count] : expected) {
        const std::uint64_t actual = query_count(connection, sql, {}, error);
        CHECK_MSG(actual == count,
                  std::string("N23 residue: ") + sql + " = " +
                      std::to_string(actual) + ", expected " +
                      std::to_string(count));
    }
    return true;
}

} // namespace

int main() {
    // ── HARD GUARD 1: environment completeness (names only) ──────────────
    // Owner correction 2026-12-14: `kepler1007` IS the development database;
    // the live test consumes the same KEPLER_DB_* configuration as the
    // migration apply vehicle (former KEPLER_TEST_DB_* / decision D9 void).
    const auto names = development_env_names();
    const auto missing = missing_required_env(names);
    if (!missing.empty()) {
        std::cerr << "kepler_schema_live_integration: missing required "
                     "environment variable(s):";
        for (const std::string& name : missing) {
            std::cerr << ' ' << name;
        }
        std::cerr << "\nrefusing to run (no I/O performed)\n";
        return EXIT_FAILURE;
    }

    // ── HARD GUARD 2: the ONLY permitted target is kepler1007 ────────────
    // Any other configured database name is refused before any I/O.
    const char* configured_name_raw = std::getenv(names.name.c_str());
    const std::string configured_name =
        configured_name_raw == nullptr ? std::string()
                                       : std::string(configured_name_raw);
    if (configured_name != kDevelopmentDatabaseName) {
        std::cerr << "kepler_schema_live_integration: refusing to run "
                     "against database '"
                  << configured_name << "'; the only permitted target is '"
                  << kDevelopmentDatabaseName << "'\n";
        return EXIT_FAILURE;
    }

    std::string options_error;
    auto options = connection_options_from_env(names, options_error);
    if (!options) {
        std::cerr << "kepler_schema_live_integration: " << options_error
                  << '\n';
        return EXIT_FAILURE;
    }

    EnvironmentCredentialSource credentials(names.password);
    auto factory = hisha::database::mariadb::create_factory();
    auto connection_result = factory->connect(*options,
                                              hisha::database::DatabaseLimits{},
                                              credentials);
    if (!connection_result) {
        std::cerr << "kepler_schema_live_integration: connect failed: "
                  << error_text(connection_result.error()) << '\n';
        return EXIT_FAILURE;
    }
    auto connection = std::move(connection_result).value();

    // ── HARD GUARD 3: verify the ACTUAL connected database name ──────────
    {
        std::vector<Row> rows;
        std::string error;
        if (!query(*connection, "SELECT DATABASE()", {}, rows, error) ||
            rows.empty() || cell_string(rows[0][0]) == nullptr) {
            std::cerr << "kepler_schema_live_integration: cannot verify "
                         "connected database: "
                      << error << '\n';
            connection->close();
            return EXIT_FAILURE;
        }
        const std::string connected = *cell_string(rows[0][0]);
        if (connected != options->database) {
            std::cerr << "kepler_schema_live_integration: connected database "
                         "'"
                      << connected
                      << "' does not match configured name; refusing\n";
            connection->close();
            return EXIT_FAILURE;
        }
        if (connected != kDevelopmentDatabaseName) {
            std::cerr
                << "kepler_schema_live_integration: connected database is "
                   "not '"
                << kDevelopmentDatabaseName << "'; refusing\n";
            connection->close();
            return EXIT_FAILURE;
        }
        std::cout << "connected to development database '" << connected
                  << "'\n";
    }

    FixtureIds ids;
    const bool migrations_ok = section_migrations(*connection);
    (void)migrations_ok;
    section_systems(*connection);
    const bool fixtures_ok = section_fixtures(*connection, ids);
    if (fixtures_ok) {
        section_binary(*connection, ids);
    }
    section_clock(*connection);

    // Observations need the test source; provenance needs its id.
    std::uint64_t source_id = 0;
    {
        ExecutionInfo info;
        std::string error;
        std::vector<Parameter> params;
        params.push_back(std::string("K1007-TEST-SRC"));
        params.push_back(std::string("Kepler test source"));
        params.push_back(std::string("v1"));
        if (exec(*connection,
                 "INSERT INTO catalog_sources (source_key, display_name, "
                 "catalog_version) VALUES (?,?,?)",
                 params, &info, error)) {
            source_id = info.last_insert_id;
        } else {
            report(false, "test catalog source inserted: " + error);
        }
    }
    // Observations, provenance and SQL negatives all require the test
    // catalog source; a failed insert is reported above and the dependent
    // sections must not run (FK on source_id would produce noise).
    if (source_id != 0) {
        section_observations(*connection, ids, source_id);
        section_provenance(*connection, ids, source_id);
        section_sql_negatives(*connection, ids, source_id);
    } else {
        report(false, "observations/provenance/sql-negative sections "
                      "skipped: no test catalog source");
    }
    section_app_validation_live(*connection);

    // Concurrency section: worker threads create their own SDK
    // connections inside their threads (provider thread-affinity
    // contract; see section_concurrency), so only the factory and
    // options are passed through here.
    section_concurrency(*connection, *factory, *options, credentials);

    section_cleanup(*connection);
    connection->close();

    std::cout << "kepler_schema_live_integration: " << g_checks << " checks, "
              << g_failures << " failures\n";
    if (g_failures != 0) {
        std::cout << "KEPLER-1007: live schema integration FAILED\n";
        return EXIT_FAILURE;
    }
    std::cout << "KEPLER-1007: live schema integration verified\n";
    return EXIT_SUCCESS;
}
