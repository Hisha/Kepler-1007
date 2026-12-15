// K1007-005 Phase 2: startup database validation implementation.
// See db_startup.hpp for the checks and their error contracts.

#include "server/db_startup.hpp"

#include <algorithm>

namespace kepler::server {
namespace {

bool count_query(IQuerySource& source, const char* table,
                 std::uint64_t& count_out, std::string& error_out) {
    std::vector<QueryRow> rows;
    if (!source.query(std::string("SELECT COUNT(*) FROM ") + table, rows,
                      error_out)) {
        return false;
    }
    if (rows.size() != 1 || rows[0].size() != 1) {
        error_out = std::string("validation: COUNT(*) from '") + table +
                    "' returned an unexpected shape";
        return false;
    }
    std::int64_t value = 0;
    if (!query_value_as_int64(rows[0][0], value) || value < 0) {
        error_out = std::string("validation: COUNT(*) from '") + table +
                    "' is not a readable non-negative integer";
        return false;
    }
    count_out = static_cast<std::uint64_t>(value);
    return true;
}

} // namespace

StartupValidationReport verify_startup_state(
    IQuerySource& source, const std::string& expected_database_name) noexcept {
    StartupValidationReport report;

    // 1. Database identity (re-verified inside the connection).
    {
        std::vector<QueryRow> rows;
        if (!source.query("SELECT DATABASE()", rows, report.error)) {
            report.error = "validation: database identity query failed: " +
                           report.error;
            return report;
        }
        if (rows.size() != 1 || rows[0].size() != 1) {
            report.error = "validation: SELECT DATABASE() returned an unexpected shape";
            return report;
        }
        std::string connected;
        if (!query_value_as_text(rows[0][0], connected)) {
            report.error = "validation: SELECT DATABASE() is not readable text";
            return report;
        }
        report.connected_database = connected;
        if (connected != expected_database_name) {
            report.error = "validation: connected database '" + connected +
                           "' does not match the configured database '" +
                           expected_database_name + "'";
            return report;
        }
    }

    // 2. Migration history: exact expected versions and names.
    {
        std::vector<QueryRow> rows;
        if (!source.query(
                "SELECT version, name FROM schema_migrations ORDER BY version",
                rows, report.error)) {
            report.error = "validation: schema_migrations query failed: " +
                           report.error;
            return report;
        }
        std::vector<std::int64_t> found_versions;
        std::vector<std::string> found_names;
        for (const QueryRow& row : rows) {
            if (row.size() != 2) {
                report.error =
                    "validation: schema_migrations row has an unexpected shape";
                return report;
            }
            std::int64_t version = 0;
            std::string name;
            if (!query_value_as_int64(row[0], version) ||
                !query_value_as_text(row[1], name)) {
                report.error =
                    "validation: schema_migrations row is not readable";
                return report;
            }
            found_versions.push_back(version);
            found_names.push_back(std::move(name));
        }
        for (std::size_t i = 0;
             i < std::size(kExpectedMigrations); ++i) {
            const ExpectedMigration& expected = kExpectedMigrations[i];
            const auto it = std::find(found_versions.begin(),
                                      found_versions.end(), expected.version);
            if (it == found_versions.end()) {
                report.error = std::string("validation: schema migration V") +
                               std::to_string(expected.version) + " (" +
                               expected.name +
                               ") is not recorded as applied; run "
                               "kepler1007-schema-migrate before starting the "
                               "server";
                return report;
            }
            if (found_names[static_cast<std::size_t>(it - found_versions.begin())] !=
                expected.name) {
                report.error = std::string("validation: schema migration V") +
                               std::to_string(expected.version) + " has name '" +
                               found_names[static_cast<std::size_t>(
                                   it - found_versions.begin())] +
                               "', expected '" + expected.name +
                               "'; the migration history is inconsistent";
                return report;
            }
        }
    }

    // 3. Catalog initialization (dataset contract; see header).
    {
        if (!count_query(source, "systems", report.systems, report.error)) {
            report.error = "validation: " + report.error;
            return report;
        }
        if (!count_query(source, "catalog_sources", report.catalog_sources,
                         report.error)) {
            report.error = "validation: " + report.error;
            return report;
        }
        {
            std::vector<QueryRow> rows;
            if (!source.query("SELECT COUNT(*) FROM systems WHERE is_origin = 1",
                              rows, report.error)) {
                report.error = "validation: origin-system query failed: " +
                               report.error;
                return report;
            }
            if (rows.size() != 1 || rows[0].size() != 1) {
                report.error =
                    "validation: origin-system count returned an unexpected shape";
                return report;
            }
            std::int64_t origins = 0;
            if (!query_value_as_int64(rows[0][0], origins)) {
                report.error = "validation: origin-system count is not readable";
                return report;
            }
            // Reported, not required: the K1007-004 importer designates no
            // origin system (is_origin = 0 for every imported system);
            // origin designation is a future assignment concern. More than
            // one would contradict the schema's origin_unique constraint,
            // so it fails closed as an inconsistent state.
            if (origins > 1) {
                report.error = "validation: found " + std::to_string(origins) +
                               " origin systems; the schema allows at most one "
                               "(origin_unique constraint); the catalog state "
                               "is inconsistent";
                return report;
            }
            report.origin_systems = static_cast<std::uint64_t>(origins);
        }
        {
            std::vector<QueryRow> rows;
            if (!source.query(
                    "SELECT COUNT(*) FROM celestial_bodies WHERE type_key = 'star'",
                    rows, report.error)) {
                report.error = "validation: star-count query failed: " +
                               report.error;
                return report;
            }
            if (rows.size() != 1 || rows[0].size() != 1) {
                report.error =
                    "validation: star count returned an unexpected shape";
                return report;
            }
            std::int64_t stars = 0;
            if (!query_value_as_int64(rows[0][0], stars)) {
                report.error = "validation: star count is not readable";
                return report;
            }
            report.stars = static_cast<std::uint64_t>(stars);
        }
        if (report.systems == 0 || report.catalog_sources == 0 ||
            report.stars == 0) {
            report.error =
                "validation: catalog is not initialized (systems=" +
                std::to_string(report.systems) + ", catalog_sources=" +
                std::to_string(report.catalog_sources) + ", stars=" +
                std::to_string(report.stars) +
                "); run kepler1007-catalog import under owner authorization";
            return report;
        }
    }

    report.success = true;
    return report;
}

} // namespace kepler::server
