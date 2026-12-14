#pragma once

// K1007-003 Phase B: versioned schema migration runner (approved plan §5).
//
// Semantics (proposal §10):
//   - schema_migrations is bootstrapped with CREATE TABLE IF NOT EXISTS;
//   - migration files are parsed as V(\d{3})__name.sql and applied in
//     ascending version order;
//   - each file's SHA-256 checksum is recorded in history on first apply;
//   - same checksum on a later run → skipped (idempotent);
//   - different checksum for an already-applied version → HARD FAIL
//     (tampered migration; fail closed, no destructive recovery). All
//     history checksums are pre-validated before any skip/apply action, so
//     a tampered run reports nothing as applied or skipped;
//   - statements are split on ';' (no procedural SQL in migration files)
//     and executed one at a time;
//   - on failure: stop immediately, report version + statement index +
//     SQLSTATE, and leave the database in its partial state — no automatic
//     rollback (MariaDB DDL implicitly commits).
//
// This file contains no destructive SQL: no DROP, DELETE, or TRUNCATE
// appears in the migration runner or the shipped migration files (verified
// by the deterministic test suite scanning these files).

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace kepler::db {

struct MigrationFile {
    std::uint32_t version{0};
    std::string name;
    std::string path;
};

struct MigrationHistoryRow {
    std::uint32_t version{0};
    std::string name;
    std::string checksum_hex;
};

struct StatementFailure {
    std::uint32_t version{0};
    std::size_t statement_index{0};
    std::string sql;
    std::string sqlstate;
    std::string message;
};

// Computes the lowercase hex SHA-256 of the file's exact bytes.
// Returns false and an error text (no secrets) on failure.
bool sha256_file_hex(const std::string& path, std::string& out_hex,
                     std::string& error_out);

// Splits SQL text into individual statements on ';' boundaries, ignoring
// semicolons inside '...', "...", `...`, -- line comments, /* */ block
// comments. Trailing empty fragments are dropped. Migration files must not
// contain procedural SQL (enforced by review + the no-destructive-SQL scan).
std::vector<std::string> split_sql_statements(std::string_view text);

// Discovers and parses migration files from a directory. Filenames not
// matching V(\d{3})__name.sql cause failure. Duplicate versions cause
// failure. Returns ascending version order.
bool discover_migration_files(const std::string& directory,
                              std::vector<MigrationFile>& out_files,
                              std::string& error_out);

// Minimal execution surface used by MigrationRunner. Implemented over a
// HishaFramework IConnection by the schema_migrate_tool. execute() returns
// false on statement failure with SQLSTATE/message populated; rows are not
// needed here (queries are handled by the dedicated history loader).
class IMigrationConnection {
public:
    virtual ~IMigrationConnection() = default;

    // Executes one statement; on failure fills failure_out.
    virtual bool execute(const std::string& sql, std::string& failure_out) = 0;

    // Loads applied migration history (version, name, checksum) ordered by
    // version. On failure returns false with error_out.
    virtual bool load_history(std::vector<MigrationHistoryRow>& out_rows,
                              std::string& error_out) = 0;

    // Records one applied migration row (version, name, checksum, applied
    // timestamp, tool id). On failure returns false with error_out.
    virtual bool record_applied(std::uint32_t version,
                                std::string_view name,
                                std::string_view checksum_hex,
                                std::string& error_out) = 0;

    // Verifies the currently connected database name (SELECT DATABASE()).
    // On success sets out_name; returns false with error_out on failure.
    virtual bool connected_database_name(std::string& out_name,
                                         std::string& error_out) = 0;
};

enum class MigrationRunStatus {
    Success,
    // A history row for an applied version has a different checksum.
    ChecksumMismatch,
    // A migration statement failed.
    StatementFailure,
    // Discovery/bootstrap failure.
    SetupFailure,
};

struct MigrationRunReport {
    MigrationRunStatus status{MigrationRunStatus::Success};
    std::vector<std::uint32_t> applied_versions;
    std::vector<std::uint32_t> skipped_versions;
    StatementFailure failure;
    std::string error;
};

// Applies pending migrations from `directory` through the connection.
// Fail-closed: any problem stops the run and reports the failure.
MigrationRunReport run_migrations(IMigrationConnection& connection,
                                  const std::string& directory,
                                  std::string_view tool_id);

} // namespace kepler::db
