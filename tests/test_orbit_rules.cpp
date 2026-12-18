// Kepler-1007 deterministic validation test: orbital hierarchy rules and
// migration runner semantics (K1007-003 Phase B, plan §3.2/§8).
//
// CTest name: kepler_validation_orbit_rules. ALWAYS registered; never
// touches a database, the network, or any environment beyond reading the
// repository's own migration files (paths supplied at compile time).
//
// Coverage:
//   - SHA-256 against known test vectors (FIPS 180-4);
//   - SQL statement splitting (quotes, comments, trailing fragment);
//   - migration file discovery (V###__name.sql, ordering, duplicates);
//   - run_migrations semantics with an in-memory fake connection:
//     fresh apply, idempotent re-run (skip), checksum tamper (hard fail),
//     statement failure (version + statement index), missing directory;
//   - orbit_rules: element ranges, canonicalization, type matrix (R1),
//     root rule (R2), same-system (R3), cycles (R4), count limits (R5),
//     duplicate orbits;
//   - no-destructive-SQL scan (plan §5): migration files contain no
//     statement beginning with DROP/DELETE/TRUNCATE, and the runner/store/
//     tool sources contain no such SQL keyword outside comments.
//
// All checks are explicit result inspections (no assert) and remain active
// in Release.

#include "db/db_cell.hpp"
#include "db/migration_runner.hpp"
#include "db/orbit_rules.hpp"

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

using kepler::db::MigrationFile;
using kepler::db::MigrationHistoryRow;
using kepler::db::MigrationRunStatus;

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
#define CHECK_MSG(cond, msg) report(static_cast<bool>(cond), msg)

std::string read_file_text(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
}

std::string to_upper(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(
            std::toupper(static_cast<unsigned char>(c)));
    }
    return text;
}

std::string trim(const std::string& text) {
    std::size_t begin = 0;
    while (begin < text.size() &&
           std::isspace(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }
    std::size_t end = text.size();
    while (end > begin &&
           std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return text.substr(begin, end - begin);
}

// ── SHA-256 known vectors ──────────────────────────────────────────────────

void test_sha256_known_vectors() {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path();
    const std::filesystem::path abc = dir / "kepler_orbit_rules_abc.txt";
    const std::filesystem::path empty = dir / "kepler_orbit_rules_empty.txt";

    {
        std::ofstream out(abc, std::ios::binary);
        out << "abc";
    }
    {
        std::ofstream out(empty, std::ios::binary);
    }

    std::string hex;
    std::string error;
    CHECK_MSG(kepler::db::sha256_file_hex(abc.string(), hex, error),
              "sha256 of 'abc' file succeeds");
    CHECK_MSG(hex ==
                  "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
              "sha256('abc') matches the FIPS 180-4 vector, got '" + hex + "'");
    CHECK_MSG(kepler::db::sha256_file_hex(empty.string(), hex, error),
              "sha256 of empty file succeeds");
    CHECK_MSG(hex ==
                  "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
              "sha256('') matches the FIPS 180-4 vector, got '" + hex + "'");
    CHECK_MSG(!kepler::db::sha256_file_hex((dir / "kepler_missing_file.txt").string(),
                                           hex, error),
              "sha256 of a missing file fails");

    std::error_code ec;
    std::filesystem::remove(abc, ec);
    std::filesystem::remove(empty, ec);
}

// ── Statement splitting ────────────────────────────────────────────────────

void test_split_sql_statements() {
    using kepler::db::split_sql_statements;

    {
        const auto parts = split_sql_statements("SELECT 1; SELECT 2;");
        CHECK_MSG(parts.size() == 2, "two statements split on ';'");
        CHECK_MSG(parts.size() == 2 && trim(parts[0]) == "SELECT 1",
                  "first statement preserved");
        CHECK_MSG(parts.size() == 2 && trim(parts[1]) == "SELECT 2",
                  "second statement preserved");
    }
    {
        // Semicolon inside a string literal must not split.
        const auto parts = split_sql_statements("INSERT INTO t VALUES ('a;b');");
        CHECK_MSG(parts.size() == 1, "semicolon inside '...' does not split");
        CHECK_MSG(parts.size() == 1 && parts[0].find("a;b") != std::string::npos,
                  "string content preserved");
    }
    {
        const auto parts =
            split_sql_statements("INSERT INTO t VALUES (\"x;y\"); SELECT 1;");
        CHECK_MSG(parts.size() == 2, "semicolon inside \"...\" does not split");
    }
    {
        const auto parts = split_sql_statements("SELECT 1; -- trailing comment;\nSELECT 2;");
        CHECK_MSG(parts.size() == 2, "semicolon in -- comment does not split");
    }
    {
        const auto parts =
            split_sql_statements("SELECT 1 /* inline ; comment */ , 2; SELECT 3;");
        CHECK_MSG(parts.size() == 2, "semicolon in /* */ comment does not split");
    }
    {
        // Fragment without a trailing semicolon is still a statement.
        const auto parts = split_sql_statements("SELECT 1; SELECT 2");
        CHECK_MSG(parts.size() == 2, "trailing fragment becomes a statement");
    }
    {
        const auto parts = split_sql_statements("   ;  ;;  ");
        CHECK_MSG(parts.empty(), "empty fragments are dropped");
    }
}

// ── Migration discovery ────────────────────────────────────────────────────

void test_discover_migration_files() {
    std::vector<MigrationFile> files;
    std::string error;
    const std::string migrations_dir = KEPLER_MIGRATIONS_DIR;
    CHECK_MSG(kepler::db::discover_migration_files(migrations_dir, files, error),
              "discovery succeeds for the shipped migrations: " + error);
    // K1007-013 added moon persistence and K1007-014A added universe
    // expansion; K1007-014B adds the separate synthetic population schema.
    CHECK_MSG(files.size() == 12, "exactly twelve migration files found");
    if (files.size() == 11) {
        CHECK_MSG(files[0].version == 1 && files[0].name == "foundation",
                  "V001 parsed as foundation");
        CHECK_MSG(files[1].version == 2 &&
                      files[1].name == "bodies_and_orbits_core",
                  "V002 parsed as bodies_and_orbits_core");
        CHECK_MSG(files[2].version == 3 &&
                      files[2].name == "provenance_and_clock",
                  "V003 parsed as provenance_and_clock");
        CHECK_MSG(files[3].version == 4 && files[3].name == "orbit_solutions",
                  "V004 parsed as orbit_solutions");
        CHECK_MSG(files[4].version == 5 &&
                      files[4].name == "orbit_element_provenance",
                  "V005 parsed as orbit_element_provenance");
        CHECK_MSG(files[5].version == 6 &&
                      files[5].name == "orbit_scientific_warnings",
                  "V006 parsed as orbit_scientific_warnings");
        CHECK_MSG(files[6].version == 7 &&
                      files[6].name == "catalog_eligibility",
                  "V007 parsed as catalog_eligibility");
        CHECK_MSG(files[7].version == 8 &&
                      files[7].name == "orbit_apply_ledger",
                  "V008 parsed as orbit_apply_ledger");
        CHECK_MSG(files[8].version == 9 &&
                      files[8].name == "moon_population",
                  "V009 parsed as moon_population");
        CHECK_MSG(files[9].version == 10 &&
                      files[9].name == "universe_expansion",
                  "V010 parsed as universe_expansion");
        CHECK_MSG(files[10].version == 11 &&
                      files[10].name == "synthetic_population",
                  "V011 parsed as synthetic_population");
        CHECK_MSG(files.size() == 12 && files[11].version == 12 &&
                      files[11].name == "asteroid_fields",
                  "V012 parsed as asteroid_fields");
        CHECK_MSG(files[0].version < files[1].version &&
                      files[1].version < files[2].version &&
                      files[2].version < files[3].version &&
                      files[3].version < files[4].version &&
                      files[4].version < files[5].version &&
                      files[5].version < files[6].version &&
                      files[6].version < files[7].version &&
                      files[7].version < files[8].version &&
                       files[8].version < files[9].version &&
                        files[9].version < files[10].version &&
                        files[10].version < files[11].version,
                  "files returned in ascending version order");
    }

    // Malformed filename must fail discovery.
    const std::filesystem::path bad_dir =
        std::filesystem::temp_directory_path() / "kepler_bad_migrations";
    std::error_code ec;
    std::filesystem::remove_all(bad_dir, ec);
    std::filesystem::create_directories(bad_dir);
    {
        std::ofstream out(bad_dir / "V1__oops.sql");
        out << "SELECT 1;";
    }
    CHECK_MSG(!kepler::db::discover_migration_files(bad_dir.string(), files,
                                                    error),
              "filename V1__oops.sql (not V###__name.sql) is rejected");
    std::filesystem::remove_all(bad_dir, ec);

    CHECK_MSG(!kepler::db::discover_migration_files(
                  "/nonexistent/kepler/migrations/dir", files, error),
              "missing directory fails discovery");
}

// ── run_migrations with an in-memory fake connection ───────────────────────

class FakeConnection final : public kepler::db::IMigrationConnection {
public:
    bool execute(const std::string& sql, std::string& failure_out) override {
        executed.push_back(sql);
        if (fail_at_statement != 0 &&
            executed.size() == fail_at_statement) {
            failure_out = "injected failure sqlstate=42000 native=0";
            return false;
        }
        return true;
    }

    bool load_history(std::vector<MigrationHistoryRow>& out_rows,
                      std::string& /*error_out*/) override {
        out_rows = history;
        return true;
    }

    bool record_applied(std::uint32_t version, std::string_view name,
                        std::string_view checksum_hex,
                        std::string& /*error_out*/) override {
        MigrationHistoryRow row;
        row.version = version;
        row.name = std::string(name);
        row.checksum_hex = std::string(checksum_hex);
        history.push_back(std::move(row));
        return true;
    }

    bool connected_database_name(std::string& out_name,
                                 std::string& /*error_out*/) override {
        out_name = "fake_database";
        return true;
    }

    std::vector<MigrationHistoryRow> history;
    std::vector<std::string> executed;
    std::size_t fail_at_statement{0}; // 0 = never fail
};

void test_run_migrations_fake() {
    const std::string migrations_dir = KEPLER_MIGRATIONS_DIR;

    // Fresh apply records the real checksums for every shipped version.
    {
        static const std::vector<std::pair<int, std::string>> kMigrationNames = {
            {1, "foundation"},              {2, "bodies_and_orbits_core"},
            {3, "provenance_and_clock"},    {4, "orbit_solutions"},
            {5, "orbit_element_provenance"}, {6, "orbit_scientific_warnings"},
            {7, "catalog_eligibility"},     {8, "orbit_apply_ledger"},
            {9, "moon_population"},        {10, "universe_expansion"},
            {11, "synthetic_population"},
            {12, "asteroid_fields"},
        };
        FakeConnection fake;
        const auto run_report =
            kepler::db::run_migrations(fake, migrations_dir, "test-tool");
        CHECK_MSG(run_report.status == MigrationRunStatus::Success,
                  "fresh run succeeds: " + run_report.error);
        CHECK_MSG(run_report.applied_versions.size() == 12 &&
                      run_report.applied_versions[0] == 1 &&
                      run_report.applied_versions[1] == 2 &&
                      run_report.applied_versions[2] == 3 &&
                      run_report.applied_versions[7] == 8 &&
                      run_report.applied_versions[8] == 9 &&
                      run_report.applied_versions[9] == 10 &&
                      run_report.applied_versions[10] == 11 &&
                      run_report.applied_versions[11] == 12,
                  "fresh run applies V001–V012");
        CHECK_MSG(run_report.skipped_versions.empty(),
                  "fresh run skips nothing");
        CHECK_MSG(fake.history.size() == 12, "twelve history rows recorded");
        bool checksums_ok = fake.history.size() == 12;
        for (std::size_t i = 0; checksums_ok && i < fake.history.size(); ++i) {
            std::string expected;
            std::string error;
            if (!kepler::db::sha256_file_hex(
                    std::filesystem::path(migrations_dir) /
                        ((kMigrationNames[i].first < 10 ? "V00" : "V0") +
                         std::to_string(kMigrationNames[i].first) +
                         "__" + kMigrationNames[i].second + ".sql"),
                    expected, error)) {
                checksums_ok = false;
                break;
            }
            checksums_ok = fake.history[i].checksum_hex == expected;
        }
        CHECK_MSG(checksums_ok, "recorded checksums equal the file checksums");
    }

    // Idempotent re-run: everything skipped, only the bootstrap statement
    // executes (no migration statements).
    {
        FakeConnection fake;
        const auto first =
            kepler::db::run_migrations(fake, migrations_dir, "test-tool");
        CHECK_MSG(first.status == MigrationRunStatus::Success,
                  "first run succeeds before re-run check");
        FakeConnection second;
        second.history = fake.history;
        const auto rerun =
            kepler::db::run_migrations(second, migrations_dir, "test-tool");
        CHECK_MSG(rerun.status == MigrationRunStatus::Success,
                  "re-run succeeds: " + rerun.error);
        CHECK_MSG(rerun.applied_versions.empty(), "re-run applies nothing");
        CHECK_MSG(rerun.skipped_versions.size() == 12, "re-run skips all twelve");
        CHECK_MSG(second.executed.size() == 1,
                  "re-run executes only the bootstrap statement, got " +
                      std::to_string(second.executed.size()));
    }

    // Tampered checksum: hard fail (fail closed).
    {
        FakeConnection fake;
        const auto first =
            kepler::db::run_migrations(fake, migrations_dir, "test-tool");
        CHECK_MSG(first.status == MigrationRunStatus::Success,
                  "first run succeeds before tamper check");
        fake.history[1].checksum_hex = std::string(64, 'a');
        FakeConnection tampered;
        tampered.history = fake.history;
        const auto run_report =
            kepler::db::run_migrations(tampered, migrations_dir, "test-tool");
        CHECK_MSG(run_report.status == MigrationRunStatus::ChecksumMismatch,
                  "tampered checksum hard-fails");
        CHECK_MSG(run_report.applied_versions.empty() &&
                      run_report.skipped_versions.empty(),
                  "tampered run applies/skips nothing");
    }

    // Statement failure inside V002: version and statement index reported.
    {
        // Count V001 statements to locate the first V002 statement.
        const std::string v001 = read_file_text(
            (std::filesystem::path(migrations_dir) / "V001__foundation.sql")
                .string());
        const std::size_t v001_statements =
            kepler::db::split_sql_statements(v001).size();
        FakeConnection fake;
        // Bootstrap is executed.first; then V001 statements; fail on the
        // first V002 statement.
        fake.fail_at_statement = 1 + v001_statements + 1;
        const auto run_report =
            kepler::db::run_migrations(fake, migrations_dir, "test-tool");
        CHECK_MSG(run_report.status == MigrationRunStatus::StatementFailure,
                  "injected statement failure is reported");
        CHECK_MSG(run_report.failure.version == 2,
                  "failure reports the failing version (2), got " +
                      std::to_string(run_report.failure.version));
        CHECK_MSG(run_report.failure.statement_index == 0,
                  "failure reports statement index 0, got " +
                      std::to_string(run_report.failure.statement_index));
        CHECK_MSG(run_report.applied_versions.size() == 1 &&
                      run_report.applied_versions[0] == 1,
                  "V001 applied before the failure; V002+ not applied");
    }
}

// ── result-cell text extraction ─────────────────────────────────────────────
// Regression guard for the 2026-12-14 dev-DB incident: the MariaDB provider
// returns binary-collated text columns (the schema's ascii_bin identifiers,
// e.g. schema_migrations.name/checksum_hex) as `Bytes` cells, not
// `std::string`. Readers that only accepted `std::string` silently produced
// empty values, which surfaced as a bogus "checksum mismatch" on the
// idempotent re-run.

void test_cell_to_text() {
    using hisha::database::Bytes;
    using hisha::database::Cell;
    using hisha::database::Null;
    using kepler::db::cell_to_text;
    using kepler::db::normalize_binary_text_cell;

    // Builds a Bytes value from text, the way the provider delivers
    // binary-collated column content.
    auto make_bytes = [](std::string_view text) {
        Bytes bytes;
        bytes.reserve(text.size());
        for (char c : text) {
            bytes.push_back(static_cast<std::byte>(c));
        }
        return bytes;
    };

    // Text columns arrive as std::string and pass through unchanged.
    {
        Cell cell{std::string("foundation")};
        std::string out = "untouched";
        CHECK(cell_to_text(cell, out) && out == "foundation");
    }
    // Binary-collated columns arrive as Bytes and convert losslessly.
    {
        Cell cell{make_bytes("foundation")};
        std::string out;
        CHECK(cell_to_text(cell, out) && out == "foundation");
    }
    // The incident shape: a 64-hex-digit checksum in a Bytes cell.
    {
        const std::string hex64 =
            "1fd74db2dac48eac7bf61143e37dcf2d2b73b1af54321c907848416ef4b2af2f";
        Cell cell{make_bytes(hex64)};
        std::string out;
        CHECK(cell_to_text(cell, out) && out == hex64);
    }
    // Empty Bytes cell yields an empty string, not a failure.
    {
        Cell cell{make_bytes("")};
        std::string out = "untouched";
        CHECK(cell_to_text(cell, out) && out.empty());
    }
    // Non-text variants are rejected so callers fail closed (the old code
    // silently left the value empty instead).
    {
        Cell null_cell{Null{}};
        Cell int_cell{std::int64_t{1}};
        Cell uint_cell{std::uint64_t{1}};
        Cell real_cell{1.5};
        std::string out = "untouched";
        CHECK(!cell_to_text(null_cell, out) && out == "untouched");
        CHECK(!cell_to_text(int_cell, out) && out == "untouched");
        CHECK(!cell_to_text(uint_cell, out) && out == "untouched");
        CHECK(!cell_to_text(real_cell, out) && out == "untouched");
    }
    // In-place normalization: Bytes become std::string; other variants
    // (including Null) pass through untouched.
    {
        Cell bytes_cell{make_bytes("kg")};
        normalize_binary_text_cell(bytes_cell);
        CHECK(std::holds_alternative<std::string>(bytes_cell) &&
              std::get<std::string>(bytes_cell) == "kg");
        Cell text_cell{std::string("measured")};
        normalize_binary_text_cell(text_cell);
        CHECK(std::holds_alternative<std::string>(text_cell) &&
              std::get<std::string>(text_cell) == "measured");
        Cell null_cell{Null{}};
        normalize_binary_text_cell(null_cell);
        CHECK(std::holds_alternative<Null>(null_cell));
        Cell int_cell{std::int64_t{7}};
        normalize_binary_text_cell(int_cell);
        CHECK(std::holds_alternative<std::int64_t>(int_cell) &&
              std::get<std::int64_t>(int_cell) == 7);
    }
}

// ── orbit_rules ────────────────────────────────────────────────────────────

using kepler::db::orbit_rules::BodyView;
using kepler::db::orbit_rules::OrbitView;
using kepler::db::orbit_rules::Limits;
using kepler::db::orbit_rules::ViolationCode;

BodyView make_body(std::uint64_t id, std::string type, std::uint64_t system) {
    BodyView body;
    body.body_id = id;
    body.type_key = std::move(type);
    body.system_id = system;
    return body;
}

OrbitView make_orbit(std::uint64_t body, std::uint64_t parent) {
    OrbitView orbit;
    orbit.body_id = body;
    orbit.parent_body_id = parent;
    orbit.semi_major_axis_m = 1.495978707e11;
    orbit.eccentricity = 0.0167;
    orbit.inclination_deg = 0.1;
    orbit.lon_asc_node_deg = 10.0;
    orbit.arg_periapsis_deg = 80.0;
    orbit.mean_anomaly_at_epoch_deg = 270.0;
    orbit.epoch_game_us = 0;
    orbit.mu_m3_s2 = 1.32712e20;
    return orbit;
}

// Valid single-star fixture: S(star, root) ← {b(planet), Field(asteroid_field)};
// b ← b-I(moon).
std::unordered_map<std::uint64_t, BodyView> valid_bodies() {
    return {
        {1, make_body(1, "star", 1)},
        {2, make_body(2, "planet", 1)},
        {3, make_body(3, "moon", 1)},
        {4, make_body(4, "asteroid_field", 1)},
    };
}

std::vector<OrbitView> valid_orbits() {
    return {make_orbit(2, 1), make_orbit(3, 2), make_orbit(4, 1)};
}

bool has_code(const std::vector<kepler::db::orbit_rules::Violation>&
                  violations,
              ViolationCode code) {
    for (const auto& violation : violations) {
        if (violation.code == code) {
            return true;
        }
    }
    return false;
}

void test_orbit_elements() {
    using kepler::db::orbit_rules::validate_orbit_elements;

    {
        OrbitView orbit = make_orbit(1, 2);
        std::vector<kepler::db::orbit_rules::Violation> violations;
        CHECK_MSG(validate_orbit_elements(orbit, violations) &&
                      violations.empty(),
                  "valid orbit elements produce no violations");
    }

    const auto expect_reject = [&](const char* label,
                                   std::function<void(OrbitView&)> mutate) {
        OrbitView orbit = make_orbit(1, 2);
        mutate(orbit);
        std::vector<kepler::db::orbit_rules::Violation> violations;
        validate_orbit_elements(orbit, violations);
        CHECK_MSG(has_code(violations, ViolationCode::InvalidElementRange),
                  std::string("element violation detected: ") + label);
    };

    expect_reject("semi-major axis zero",
                  [](OrbitView& o) { o.semi_major_axis_m = 0.0; });
    expect_reject("negative semi-major axis",
                  [](OrbitView& o) { o.semi_major_axis_m = -1.0; });
    expect_reject("eccentricity negative",
                  [](OrbitView& o) { o.eccentricity = -0.1; });
    expect_reject("eccentricity one",
                  [](OrbitView& o) { o.eccentricity = 1.0; });
    expect_reject("inclination 181",
                  [](OrbitView& o) { o.inclination_deg = 181.0; });
    expect_reject("inclination negative",
                  [](OrbitView& o) { o.inclination_deg = -0.1; });
    expect_reject("omega 360",
                  [](OrbitView& o) { o.lon_asc_node_deg = 360.0; });
    expect_reject("omega negative",
                  [](OrbitView& o) { o.lon_asc_node_deg = -1.0; });
    expect_reject("periapsis 720",
                  [](OrbitView& o) { o.arg_periapsis_deg = 720.0; });
    expect_reject("mean anomaly 359.999999999 is valid; 360 rejected",
                  [](OrbitView& o) { o.mean_anomaly_at_epoch_deg = 360.0; });
    expect_reject("negative epoch",
                  [](OrbitView& o) { o.epoch_game_us = -1; });
    expect_reject("mu zero", [](OrbitView& o) { o.mu_m3_s2 = 0.0; });
    expect_reject("mu negative", [](OrbitView& o) { o.mu_m3_s2 = -1.0; });

    // Boundary acceptance: inclination exactly 180 and 0 are legal;
    // angles just below 360 are legal; eccentricity 0 is legal.
    {
        OrbitView orbit = make_orbit(1, 2);
        orbit.inclination_deg = 180.0;
        orbit.lon_asc_node_deg = 359.9999999;
        orbit.arg_periapsis_deg = 0.0;
        orbit.mean_anomaly_at_epoch_deg = 0.0;
        orbit.eccentricity = 0.0;
        std::vector<kepler::db::orbit_rules::Violation> violations;
        CHECK_MSG(validate_orbit_elements(orbit, violations) &&
                      violations.empty(),
                  "boundary-legal elements accepted (i=180, angles<360, e=0)");
    }
}

void test_canonicalize_angle() {
    using kepler::db::orbit_rules::canonicalize_angle_deg;
    CHECK_MSG(canonicalize_angle_deg(-90.0) == 270.0, "-90 canonicalizes to 270");
    CHECK_MSG(canonicalize_angle_deg(370.0) == 10.0, "370 canonicalizes to 10");
    CHECK_MSG(canonicalize_angle_deg(360.0) == 0.0, "360 canonicalizes to 0");
    CHECK_MSG(canonicalize_angle_deg(0.0) == 0.0, "0 stays 0");
    CHECK_MSG(canonicalize_angle_deg(1000.0) == 280.0, "1000 canonicalizes to 280");
    CHECK_MSG(canonicalize_angle_deg(-360.0) == 0.0, "-360 canonicalizes to 0");
}

void test_hierarchy_rules() {
    using kepler::db::orbit_rules::validate_hierarchy;

    {
        const auto violations = validate_hierarchy(valid_bodies(),
                                                   valid_orbits());
        CHECK_MSG(violations.empty(),
                  "valid single-star fixture has no violations");
    }

    {
        // Valid binary fixture: BC(barycenter, root) ← {A, B, c, Field};
        // c ← c-I.
        std::unordered_map<std::uint64_t, BodyView> bodies = {
            {1, make_body(1, "barycenter", 1)},
            {2, make_body(2, "star", 1)},
            {3, make_body(3, "star", 1)},
            {4, make_body(4, "planet", 1)},
            {5, make_body(5, "moon", 1)},
            {6, make_body(6, "asteroid_field", 1)},
        };
        std::vector<OrbitView> orbits = {make_orbit(2, 1), make_orbit(3, 1),
                                         make_orbit(4, 1), make_orbit(5, 4),
                                         make_orbit(6, 1)};
        const auto violations = validate_hierarchy(bodies, orbits);
        CHECK_MSG(violations.empty(),
                  "valid binary fixture has no violations");
    }

    {
        // R1: planet may not orbit a moon.
        auto bodies = valid_bodies();
        auto orbits = valid_orbits();
        orbits[0] = make_orbit(2, 3); // planet b → moon b-I
        const auto violations = validate_hierarchy(bodies, orbits);
        CHECK_MSG(has_code(violations, ViolationCode::DisallowedParentType),
                  "planet→moon parent type rejected");
    }
    {
        // R1: moon may not orbit a star.
        auto bodies = valid_bodies();
        auto orbits = valid_orbits();
        orbits[1] = make_orbit(3, 1); // moon b-I → star S
        const auto violations = validate_hierarchy(bodies, orbits);
        CHECK_MSG(has_code(violations, ViolationCode::DisallowedParentType),
                  "moon→star parent type rejected");
    }
    {
        // R1: star may not orbit a planet.
        auto bodies = valid_bodies();
        auto orbits = valid_orbits();
        orbits.push_back(make_orbit(1, 2)); // star S → planet b
        const auto violations = validate_hierarchy(bodies, orbits);
        CHECK_MSG(has_code(violations, ViolationCode::DisallowedParentType),
                  "star→planet parent type rejected");
    }
    {
        // R1: asteroid field may not orbit a planet.
        auto bodies = valid_bodies();
        auto orbits = valid_orbits();
        orbits[2] = make_orbit(4, 2); // Field → planet b
        const auto violations = validate_hierarchy(bodies, orbits);
        CHECK_MSG(has_code(violations, ViolationCode::DisallowedParentType),
                  "asteroid_field→planet parent type rejected");
    }
    {
        // R1: barycenter must not have an orbit.
        auto bodies = valid_bodies();
        bodies[5] = make_body(5, "barycenter", 1);
        auto orbits = valid_orbits();
        orbits.push_back(make_orbit(5, 1));
        const auto violations = validate_hierarchy(bodies, orbits);
        CHECK_MSG(has_code(violations, ViolationCode::OrbitOnBarycenter),
                  "orbit on a barycenter rejected");
    }
    {
        // R2: planet without an orbit is not a root.
        auto bodies = valid_bodies();
        auto orbits = valid_orbits();
        orbits.erase(orbits.begin()); // remove planet b's orbit
        const auto violations = validate_hierarchy(bodies, orbits);
        CHECK_MSG(has_code(violations, ViolationCode::NonRootWithoutOrbit),
                  "orbitless planet rejected (root rule)");
    }
    {
        // Unknown body type.
        auto bodies = valid_bodies();
        bodies[2].type_key = "comet";
        const auto violations = validate_hierarchy(bodies, valid_orbits());
        CHECK_MSG(has_code(violations, ViolationCode::UnknownBodyType),
                  "unknown body type rejected");
    }
    {
        // R3: cross-system parent.
        auto bodies = valid_bodies();
        bodies[2].system_id = 2; // planet b in another system
        const auto violations = validate_hierarchy(bodies, valid_orbits());
        CHECK_MSG(has_code(violations, ViolationCode::CrossSystemParent),
                  "cross-system parent rejected");
    }
    {
        // R4: cycle (X→Y→X), independent of type-matrix noise.
        std::unordered_map<std::uint64_t, BodyView> bodies = {
            {1, make_body(1, "planet", 1)},
            {2, make_body(2, "planet", 1)},
        };
        std::vector<OrbitView> orbits = {make_orbit(1, 2), make_orbit(2, 1)};
        const auto violations = validate_hierarchy(bodies, orbits);
        CHECK_MSG(has_code(violations, ViolationCode::CycleDetected),
                  "two-body cycle detected");
    }
    {
        // R4: longer cycle through a third body.
        std::unordered_map<std::uint64_t, BodyView> bodies = {
            {1, make_body(1, "planet", 1)},
            {2, make_body(2, "planet", 1)},
            {3, make_body(3, "planet", 1)},
        };
        std::vector<OrbitView> orbits = {make_orbit(1, 2), make_orbit(2, 3),
                                         make_orbit(3, 1)};
        const auto violations = validate_hierarchy(bodies, orbits);
        CHECK_MSG(has_code(violations, ViolationCode::CycleDetected),
                  "three-body cycle detected");
    }
    {
        // Duplicate orbit rows for one body.
        auto bodies = valid_bodies();
        auto orbits = valid_orbits();
        orbits.push_back(make_orbit(2, 1)); // second orbit for body 2
        const auto violations = validate_hierarchy(bodies, orbits);
        CHECK_MSG(has_code(violations, ViolationCode::DuplicateOrbit),
                  "duplicate orbit rejected");
    }
}

void test_count_limits() {
    using kepler::db::orbit_rules::validate_hierarchy;

    // Boundary acceptance: 12 planets / 20 moons / 15 fields OK.
    {
        std::unordered_map<std::uint64_t, BodyView> bodies;
        std::vector<OrbitView> orbits;
        bodies[1] = make_body(1, "star", 1);
        std::uint64_t next = 2;
        for (std::size_t i = 0; i < 12; ++i) {
            bodies[next] = make_body(next, "planet", 1);
            orbits.push_back(make_orbit(next, 1));
            ++next;
        }
        for (std::size_t i = 0; i < 20; ++i) {
            bodies[next] = make_body(next, "moon", 1);
            orbits.push_back(make_orbit(next, 12)); // moons orbit planets
            ++next;
        }
        for (std::size_t i = 0; i < 15; ++i) {
            bodies[next] = make_body(next, "asteroid_field", 1);
            orbits.push_back(make_orbit(next, 1));
            ++next;
        }
        const auto violations = validate_hierarchy(bodies, orbits);
        CHECK_MSG(violations.empty(),
                  "boundary counts 12 planets / 20 moons / 15 fields accepted");
    }

    // 13th planet, 21st moon, 16th field each rejected.
    {
        std::unordered_map<std::uint64_t, BodyView> bodies;
        std::vector<OrbitView> orbits;
        bodies[1] = make_body(1, "star", 1);
        std::uint64_t next = 2;
        for (std::size_t i = 0; i < 13; ++i) {
            bodies[next] = make_body(next, "planet", 1);
            orbits.push_back(make_orbit(next, 1));
            ++next;
        }
        const auto violations = validate_hierarchy(bodies, orbits);
        CHECK_MSG(has_code(violations, ViolationCode::PlanetCountExceeded),
                  "13 planets rejected");
    }
    {
        std::unordered_map<std::uint64_t, BodyView> bodies;
        std::vector<OrbitView> orbits;
        bodies[1] = make_body(1, "star", 1);
        bodies[2] = make_body(2, "planet", 1);
        orbits.push_back(make_orbit(2, 1));
        std::uint64_t next = 3;
        for (std::size_t i = 0; i < 21; ++i) {
            bodies[next] = make_body(next, "moon", 1);
            orbits.push_back(make_orbit(next, 2));
            ++next;
        }
        const auto violations = validate_hierarchy(bodies, orbits);
        CHECK_MSG(has_code(violations, ViolationCode::MoonCountExceeded),
                  "21 moons rejected");
    }
    {
        std::unordered_map<std::uint64_t, BodyView> bodies;
        std::vector<OrbitView> orbits;
        bodies[1] = make_body(1, "star", 1);
        std::uint64_t next = 2;
        for (std::size_t i = 0; i < 16; ++i) {
            bodies[next] = make_body(next, "asteroid_field", 1);
            orbits.push_back(make_orbit(next, 1));
            ++next;
        }
        const auto violations = validate_hierarchy(bodies, orbits);
        CHECK_MSG(has_code(violations, ViolationCode::AsteroidFieldCountExceeded),
                  "16 asteroid fields rejected");
    }
    {
        // Limits are explicit parameters.
        std::unordered_map<std::uint64_t, BodyView> bodies;
        std::vector<OrbitView> orbits;
        bodies[1] = make_body(1, "star", 1);
        bodies[2] = make_body(2, "planet", 1);
        orbits.push_back(make_orbit(2, 1));
        bodies[3] = make_body(3, "planet", 1);
        orbits.push_back(make_orbit(3, 1));
        Limits tight;
        tight.max_planets = 1;
        const auto violations = validate_hierarchy(bodies, orbits, tight);
        CHECK_MSG(has_code(violations, ViolationCode::PlanetCountExceeded),
                  "custom limit (max 1 planet) enforced");
    }
}

// ── No-destructive-SQL scan (plan §5) ──────────────────────────────────────

std::string strip_c_comments(std::string source) {
    std::string out;
    out.reserve(source.size());
    enum class State { Normal, LineComment, BlockComment, Str, Chr } state =
        State::Normal;
    for (std::size_t i = 0; i < source.size(); ++i) {
        const char c = source[i];
        const char next = i + 1 < source.size() ? source[i + 1] : '\0';
        switch (state) {
        case State::Normal:
            if (c == '/' && next == '/') {
                state = State::LineComment;
                ++i;
            } else if (c == '/' && next == '*') {
                state = State::BlockComment;
                ++i;
            } else if (c == '"') {
                state = State::Str;
                out.push_back(c);
            } else if (c == '\'') {
                state = State::Chr;
                out.push_back(c);
            } else {
                out.push_back(c);
            }
            break;
        case State::LineComment:
            if (c == '\n') {
                state = State::Normal;
                out.push_back(c);
            }
            break;
        case State::BlockComment:
            if (c == '*' && next == '/') {
                state = State::Normal;
                ++i;
            }
            break;
        case State::Str:
        case State::Chr:
            out.push_back(c);
            if (c == '\\') {
                if (next != '\0') {
                    out.push_back(next);
                    ++i;
                }
            } else if ((state == State::Str && c == '"') ||
                       (state == State::Chr && c == '\'')) {
                state = State::Normal;
            }
            break;
        }
    }
    return out;
}

void test_no_destructive_sql() {
    const std::regex keyword(
        R"(\b(DROP|DELETE|TRUNCATE)\b)", std::regex::icase);

    // Migration files: no statement may BEGIN with a destructive keyword.
    std::vector<MigrationFile> files;
    std::string error;
    CHECK_MSG(kepler::db::discover_migration_files(KEPLER_MIGRATIONS_DIR,
                                                   files, error),
              "migration discovery for the scan: " + error);
    for (const MigrationFile& file : files) {
        const std::string statements_text = read_file_text(file.path);
        const auto statements = kepler::db::split_sql_statements(statements_text);
        for (std::size_t i = 0; i < statements.size(); ++i) {
            const std::string first_word =
                to_upper(trim(statements[i].substr(
                    0, statements[i].find_first_of(" \t\r\n;"))));
            CHECK_MSG(first_word != "DROP" && first_word != "DELETE" &&
                          first_word != "TRUNCATE",
                      "migration " + file.name + " statement " +
                          std::to_string(i) + " does not begin with a "
                          "destructive keyword");
        }
    }

    // Runner/store/tool sources: no destructive SQL keyword outside
    // comments and string literals.
    const std::filesystem::path db_dir =
        std::filesystem::path(KEPLER_SRC_DIR) / "db";
    const char* sources[] = {"migration_runner.hpp", "migration_runner.cpp",
                             "universe_store.hpp", "universe_store.cpp",
                             "schema_migrate_tool.cpp", "db_config.hpp"};
    for (const char* name : sources) {
        const std::string path = (db_dir / name).string();
        const std::string stripped =
            strip_c_comments(read_file_text(path));
        const bool found = std::regex_search(stripped, keyword);
        CHECK_MSG(!found,
                  std::string(name) + " contains no DROP/DELETE/TRUNCATE "
                                     "SQL outside comments");
    }
}

} // namespace

int main() {
    test_sha256_known_vectors();
    test_split_sql_statements();
    test_discover_migration_files();
    test_run_migrations_fake();
    test_cell_to_text();
    test_orbit_elements();
    test_canonicalize_angle();
    test_hierarchy_rules();
    test_count_limits();
    test_no_destructive_sql();

    std::cout << "kepler_validation_orbit_rules: " << g_checks << " checks, "
              << g_failures << " failures\n";
    if (g_failures != 0) {
        std::cout << "KEPLER-1007: orbit rules validation FAILED\n";
        return EXIT_FAILURE;
    }
    std::cout << "KEPLER-1007: orbit rules validation verified\n";
    return EXIT_SUCCESS;
}
