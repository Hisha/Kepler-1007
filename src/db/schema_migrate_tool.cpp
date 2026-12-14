// kepler1007-schema-migrate (K1007-003 Phase B, approved plan §3.6).
//
// Standalone migration apply vehicle over the installed HishaFramework
// MariaDB provider (recipe standalone-explicit-connection.md). It:
//   - reads configuration ONLY from KEPLER_DB_* environment variables
//     (names reported, values never printed — K1007-002 pattern);
//   - injects the password through the SDK ICredentialSource/SecretValue
//     contract;
//   - verifies the actual connected database name via SELECT DATABASE()
//     before applying anything;
//   - runs the versioned migration runner (checksum verification,
//     fail-closed semantics) over the migrations directory;
//   - exits non-zero on ANY failure and never applies destructive SQL.
//
// Usage: kepler1007-schema-migrate [migrations_dir]
// Default migrations_dir: "migrations" (relative to the working directory).
//
// NOTE: kepler1007 is the development database (owner correction
// 2026-12-14; there is no separate production/test database). The approved
// schema (V001–V003) has been applied and verified; re-runs are idempotent
// no-ops (checksum-verified skips). This binary is the apply vehicle; no DB
// user/permission/database provisioning happens here.

#include "db/db_cell.hpp"
#include "db/db_config.hpp"
#include "db/migration_runner.hpp"

#include <hisha/database/mariadb/MariaDbProvider.hpp>

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace {

using namespace kepler::db;
using hisha::database::Error;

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

// Adapter over a live HishaFramework IConnection for the migration runner.
class ConnectionAdapter final : public IMigrationConnection {
public:
    explicit ConnectionAdapter(hisha::database::IConnection& connection)
        : connection_(&connection) {}

    bool execute(const std::string& sql, std::string& failure_out) override {
        auto prepared = connection_->prepare(sql);
        if (!prepared) {
            failure_out = "prepare failed: " + error_text(prepared.error());
            return false;
        }
        std::vector<hisha::database::Parameter> no_params;
        auto executed = prepared.value()->execute(no_params);
        if (!executed) {
            failure_out = "execute failed: " + error_text(executed.error());
            return false;
        }
        return true;
    }

    bool load_history(std::vector<MigrationHistoryRow>& out_rows,
                      std::string& error_out) override {
        out_rows.clear();
        auto prepared = connection_->prepare(
            "SELECT version, name, checksum_hex FROM schema_migrations "
            "ORDER BY version");
        if (!prepared) {
            error_out = "prepare history query failed: " +
                        error_text(prepared.error());
            return false;
        }
        std::vector<hisha::database::Parameter> no_params;
        auto result = prepared.value()->query(no_params);
        if (!result) {
            error_out = "history query failed: " + error_text(result.error());
            return false;
        }
        auto& rows = result.value();
        for (;;) {
            auto next = rows->next();
            if (!next) {
                error_out = "history iteration failed: " +
                            error_text(next.error());
                return false;
            }
            if (!next.value()) {
                break;
            }
            MigrationHistoryRow row;
            auto version_cell = rows->cell(0);
            if (!version_cell) {
                error_out = "history version cell read failed: " +
                            error_text(version_cell.error());
                return false;
            }
            const auto& version_value = version_cell.value();
            if (const auto* value =
                    std::get_if<std::int64_t>(&version_value)) {
                row.version = static_cast<std::uint32_t>(*value);
            } else if (const auto* value =
                           std::get_if<std::uint64_t>(&version_value)) {
                row.version = static_cast<std::uint32_t>(*value);
            } else {
                error_out = "history version cell has an unexpected type";
                return false;
            }
            // name/checksum_hex are ascii_bin columns: the provider returns
            // them as Bytes cells, so extract via cell_to_text (accepts
            // std::string and Bytes) and fail closed on anything else.
            auto name_cell = rows->cell(1);
            if (!name_cell) {
                error_out = "history name cell read failed: " +
                            error_text(name_cell.error());
                return false;
            }
            if (!cell_to_text(name_cell.value(), row.name)) {
                error_out = "history name cell has an unexpected type";
                return false;
            }
            auto checksum_cell = rows->cell(2);
            if (!checksum_cell) {
                error_out = "history checksum cell read failed: " +
                            error_text(checksum_cell.error());
                return false;
            }
            if (!cell_to_text(checksum_cell.value(), row.checksum_hex)) {
                error_out = "history checksum cell has an unexpected type";
                return false;
            }
            out_rows.push_back(std::move(row));
        }
        return true;
    }

    bool record_applied(std::uint32_t version, std::string_view name,
                        std::string_view checksum_hex,
                        std::string& error_out) override {
        auto prepared = connection_->prepare(
            "INSERT INTO schema_migrations (version, name, checksum_hex, "
            "tool_id) VALUES (?,?,?,?)");
        if (!prepared) {
            error_out = "prepare history insert failed: " +
                        error_text(prepared.error());
            return false;
        }
        std::vector<hisha::database::Parameter> params;
        params.push_back(static_cast<std::int64_t>(version));
        params.push_back(std::string(name));
        params.push_back(std::string(checksum_hex));
        params.push_back(std::string(kToolId));
        auto executed = prepared.value()->execute(params);
        if (!executed) {
            error_out = "history insert failed: " + error_text(executed.error());
            return false;
        }
        return true;
    }

    bool connected_database_name(std::string& out_name,
                                 std::string& error_out) override {
        auto prepared = connection_->prepare("SELECT DATABASE()");
        if (!prepared) {
            error_out = "prepare DATABASE() query failed: " +
                        error_text(prepared.error());
            return false;
        }
        std::vector<hisha::database::Parameter> no_params;
        auto result = prepared.value()->query(no_params);
        if (!result) {
            error_out = "DATABASE() query failed: " +
                        error_text(result.error());
            return false;
        }
        auto& rows = result.value();
        auto next = rows->next();
        if (!next) {
            error_out = "DATABASE() iteration failed: " +
                        error_text(next.error());
            return false;
        }
        if (!next.value()) {
            error_out = "DATABASE() returned no row";
            return false;
        }
        auto name_cell = rows->cell(0);
        if (!name_cell) {
            error_out = "DATABASE() cell read failed: " +
                        error_text(name_cell.error());
            return false;
        }
        if (const auto* value =
                std::get_if<std::string>(&name_cell.value())) {
            out_name = *value;
            return true;
        }
        error_out = "DATABASE() returned a non-text cell";
        return false;
    }

private:
    static constexpr const char* kToolId = "kepler1007-schema-migrate";
    hisha::database::IConnection* connection_;
};

} // namespace

int main(int argc, char** argv) {
    std::string migrations_dir = "migrations";
    if (argc > 2) {
        std::cerr << "usage: kepler1007-schema-migrate [migrations_dir]\n";
        return EXIT_FAILURE;
    }
    if (argc == 2) {
        migrations_dir = argv[1];
    }

    // 1. Environment validation FIRST (names only, never values).
    const auto names = development_env_names();
    const auto missing = missing_required_env(names);
    if (!missing.empty()) {
        std::cerr << "kepler1007-schema-migrate: missing required environment "
                     "variable(s):";
        for (const std::string& name : missing) {
            std::cerr << ' ' << name;
        }
        std::cerr << '\n';
        return EXIT_FAILURE;
    }

    std::string options_error;
    auto options = connection_options_from_env(names, options_error);
    if (!options) {
        std::cerr << "kepler1007-schema-migrate: " << options_error << '\n';
        return EXIT_FAILURE;
    }

    // 2. Standalone connection through the installed MariaDB provider.
    EnvironmentCredentialSource credentials(names.password);
    auto factory = hisha::database::mariadb::create_factory();
    auto connection_result =
        factory->connect(*options, hisha::database::DatabaseLimits{},
                         credentials);
    if (!connection_result) {
        std::cerr << "kepler1007-schema-migrate: connect failed: "
                  << error_text(connection_result.error()) << '\n';
        return EXIT_FAILURE;
    }
    auto connection = std::move(connection_result).value();

    // 3. Verify the actual connected database name before any DDL.
    ConnectionAdapter adapter(*connection);
    std::string connected_name;
    std::string verify_error;
    if (!adapter.connected_database_name(connected_name, verify_error)) {
        std::cerr << "kepler1007-schema-migrate: cannot verify connected "
                     "database: "
                  << verify_error << '\n';
        connection->close();
        return EXIT_FAILURE;
    }
    if (connected_name != options->database) {
        std::cerr << "kepler1007-schema-migrate: connected database '"
                  << connected_name << "' does not match configured '"
                  << options->database << "'; refusing to migrate\n";
        connection->close();
        return EXIT_FAILURE;
    }

    // 4. Run the migrations.
    const auto report = run_migrations(adapter, migrations_dir,
                                       "kepler1007-schema-migrate");
    connection->close();

    switch (report.status) {
    case MigrationRunStatus::Success:
        std::cout << "kepler1007-schema-migrate: migrations applied to '"
                  << connected_name << "'\n";
        for (const std::uint32_t version : report.applied_versions) {
            std::cout << "applied V" << version << '\n';
        }
        for (const std::uint32_t version : report.skipped_versions) {
            std::cout << "skipped (already applied, checksum verified) V"
                      << version << '\n';
        }
        return EXIT_SUCCESS;
    case MigrationRunStatus::ChecksumMismatch:
        std::cerr << "kepler1007-schema-migrate: CHECKSUM MISMATCH — "
                  << report.error << '\n';
        return EXIT_FAILURE;
    case MigrationRunStatus::StatementFailure:
        std::cerr << "kepler1007-schema-migrate: STATEMENT FAILURE — "
                  << report.error << '\n';
        return EXIT_FAILURE;
    case MigrationRunStatus::SetupFailure:
        std::cerr << "kepler1007-schema-migrate: setup failure — "
                  << report.error << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_FAILURE;
}
