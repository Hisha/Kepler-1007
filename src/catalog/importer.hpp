#pragma once

// K1007-004: catalog import engine — ONE-TIME SERVER INITIALIZATION tool
// (catalog-mapping-and-selection.md §7 write order; decision register
// D-TX/D-ORBITS/D-POSITION; owner decision 2026-12-14 voids D-REVISION).
//
// Architecture:
//   - `ICatalogConnection` is a narrow database interface (execute/query/
//     begin/commit/rollback) so the whole import engine is testable with a
//     fake connection and no database (TST5/TST6/TST7);
//   - `SdkCatalogConnection` (sdk_connection.hpp) adapts the installed
//     HishaFramework IConnection/Transaction to that interface — the only
//     database path in production;
//   - `CatalogImporter::run` implements §7: preflight (identity, schema,
//     migration validity, seeds, EMPTY catalog, snapshot/manifest already
//     validated by the caller) → source insert → per-system insert inside
//     ONE all-or-nothing transaction → commit.
//
// Initialization-only policy (owner decision 2026-12-14; supersedes
// D-REVISION):
//   - the importer initializes an EMPTY catalog and nothing else: there is
//     NO catalog updating, NO revision reconciliation, NO ongoing sync,
//     NO scheduled or incremental import;
//   - preflight refuses (fail closed, zero writes, no transaction opened)
//     when any catalog table is non-empty — a second init reports
//     "already initialized" and changes nothing;
//   - the engine emits INSERT statements only: existing rows are never
//     modified, never deleted, never overwritten;
//   - cleanup of an initialized catalog is an explicit owner-authorized
//     maintenance operation OUTSIDE this importer (Phases 3–4 pattern);
//   - a future catalog update system is a separate future assignment.
//
// D-ORBITS: no `orbits` rows are written, ever. D-POSITION: positions stay
// NULL + 'unknown'. Writes require the caller to have verified DB identity
// (the CLI enforces `--import` + `SELECT DATABASE()`; preflight re-verifies
// inside the connection before any write statement).

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "catalog/csv_parser.hpp"
#include "catalog/normalize.hpp"
#include "catalog/selection.hpp"
#include "catalog/snapshot.hpp"

namespace kepler::catalog {

// ── Database value/parameter types ────────────────────────────────────────

struct DbValue {
    enum class Kind { Null, Integer, Double, Text };
    Kind kind{Kind::Null};
    std::int64_t integer{0};
    double number{0};
    std::string text;
};

struct DbParam {
    // Kind mirrors the hisha::database::Parameter alternatives (K1007-013):
    // UInt64 binds values above the int64 range into BIGINT UNSIGNED
    // columns (e.g. derived moon seeds). Binding those through Integer
    // wraps them negative and MariaDB rejects them (error 1264).
    enum class Kind { Null, Integer, UInt64, Double, Text };
    Kind kind{Kind::Null};
    std::int64_t integer{0};
    std::uint64_t uint64{0};
    double number{0};
    std::string text;

    static DbParam null() { return DbParam{}; }
    // Factories are `make_*` because the payload members share the plain
    // names (integer/number/text, mirroring DbValue); C++ forbids a member
    // function and a data member with the same name in one class.
    static DbParam make_integer(std::int64_t value) {
        DbParam param;
        param.kind = Kind::Integer;
        param.integer = value;
        return param;
    }
    static DbParam make_uint64(std::uint64_t value) {
        DbParam param;
        param.kind = Kind::UInt64;
        param.uint64 = value;
        return param;
    }
    static DbParam make_number(double value) {
        DbParam param;
        param.kind = Kind::Double;
        param.number = value;
        return param;
    }
    static DbParam make_text(std::string value) {
        DbParam param;
        param.kind = Kind::Text;
        param.text = std::move(value);
        return param;
    }
};

// Extracts an integral value from an Integer/Double cell (NULL-safe via
// nullopt). Used for COUNT(*) results and migration versions.
std::optional<std::int64_t> db_value_as_int64(const DbValue& value);

// ── Connection interface ──────────────────────────────────────────────────

// Narrow database interface. `execute` reports the statement's
// last_insert_id through the out parameter (0 when not applicable);
// `query` fully consumes the result set and converts every cell to a
// DbValue. Implementations must never log or expose credentials.
class ICatalogConnection {
public:
    virtual ~ICatalogConnection() = default;
    virtual bool execute(std::string_view sql,
                         const std::vector<DbParam>& params,
                         std::int64_t& last_insert_id_out,
                         std::string& error_out) = 0;
    virtual bool query(std::string_view sql, const std::vector<DbParam>& params,
                       std::vector<std::vector<DbValue>>& rows_out,
                       std::string& error_out) = 0;
    virtual bool begin(std::string& error_out) = 0;
    virtual bool commit(std::string& error_out) = 0;
    virtual bool rollback(std::string& error_out) = 0;
};

// ── Unit constants (seeded game_constants; §8) ────────────────────────────

// Loads the five conversion factors from `game_constants` and validates
// them (present, finite, strictly positive). Fails closed otherwise.
bool load_unit_constants(ICatalogConnection& connection,
                         UnitConstants& constants_out,
                         std::string& error_out);

// Converts a snapshot retrieval timestamp `YYYYMMDDTHHMMSSZ` to the
// DATETIME literal `YYYY-MM-DD HH:MM:SS` used for
// body_provenance.ingested_at (stable across re-imports). Fails closed on
// any format deviation.
bool utc_timestamp_to_datetime(std::string_view timestamp,
                               std::string& datetime_out);

// ── Expected migration history (initialization contract) ─────────────────

// One schema_migrations row the database must carry before the importer
// writes: the version, name and SHA-256 checksum (lowercase hex of the
// file's exact bytes) of an applied repo migration. The tool layer
// populates this from the migrations directory (fail-closed discovery +
// hashing BEFORE any connection); the importer verifies the connected
// database's history against it and refuses on any deviation (missing
// row, name mismatch, checksum mismatch, extra rows).
struct ExpectedMigration {
    std::uint32_t version{0};
    std::string name;
    std::string checksum_hex;
};

// ── Import report ─────────────────────────────────────────────────────────

// Initialization counts: every row written by a successful run is newly
// created (the catalog was empty by preflight contract; there are no
// "unchanged" or "conflict" outcomes any more).
struct ImportCounts {
    std::size_t systems_created{0};
    std::size_t catalog_ids_created{0};
    std::size_t bodies_created{0};
    std::size_t provenance_created{0};
    std::size_t observations_created{0};
};

struct ImportOptions {
    std::string ingest_batch;   // e.g. "k1007-004-20261214T101530Z"
    bool dry_run{false};        // true ⇒ no writes, no transaction
    std::size_t fault_after{0}; // LIVE5 hook: abort after N write statements
                                // (0 = disabled; fires exactly once)
    // The schema_migrations history the database must carry (fail closed
    // when empty or mismatched). Populated by the tool layer from the repo
    // migration files; unit tests provide deterministic placeholders.
    std::vector<ExpectedMigration> expected_migrations;
};

struct ImportReport {
    ImportCounts counts;
    bool dry_run{false};
    bool committed{false};
    // Property-level rejections from normalization (malformed values).
    std::vector<PropertyRejection> rejections;
    std::int64_t source_id{0}; // created catalog_sources row (-1 in dry run)
};

// ── Importer ──────────────────────────────────────────────────────────────

class CatalogImporter {
public:
    explicit CatalogImporter(ICatalogConnection& connection)
        : connection_(&connection) {}

    // Runs the initialization pipeline over a validated snapshot +
    // selection. Returns false (with `error_out`) on any fail-closed
    // condition; when a failure happens after the transaction opened, the
    // transaction is rolled back so no partial record survives. Preflight
    // failures (including "already initialized") happen BEFORE any
    // transaction is opened and write nothing.
    bool run(const Snapshot& snapshot, const SelectionResult& selection,
             const CacheMetadata& meta, const ImportOptions& options,
             ImportReport& report_out, std::string& error_out);

private:
    ICatalogConnection* connection_;
    std::size_t write_statements_{0};
    std::size_t fault_after_{0}; // LIVE5 hook (0 = disabled)

    bool maybe_fault(std::string& error_out);
    bool insert(std::string_view sql, const std::vector<DbParam>& params,
                std::int64_t& last_insert_id_out, std::string& error_out);
    bool query_rows(std::string_view sql, const std::vector<DbParam>& params,
                    std::vector<std::vector<DbValue>>& rows_out,
                    std::string& error_out);
    bool preflight(const ImportOptions& options, UnitConstants& constants_out,
                   std::string& error_out);
    // Inserts the catalog_sources row for `meta` (the empty-catalog
    // preflight guarantees no row exists; a duplicate-key rejection from
    // the UNIQUE(source_key, catalog_version) constraint fails closed).
    // dry_run yields source_id_out = -1 (no writes).
    bool insert_source(const CacheMetadata& meta, bool dry_run,
                       std::int64_t& source_id_out, std::string& error_out);
    // Inserts one system: systems row, catalog id, star + planets,
    // provenance per body, observations. INSERT-only; any failure fails
    // the whole run (the transaction rollback erases the partial system).
    bool import_system(const SystemNormalization& normalized,
                       std::int64_t source_id, const std::string& ingest_at,
                       const std::string& ingest_batch,
                       const ImportOptions& options, ImportReport& report,
                       std::string& error_out);
};

// ── Pure helpers (unit-tested without any connection) ────────────────────

// The derived quality for a body field: value present ⇒ 'measured',
// absent ⇒ 'unknown' (mapping §5.4).
std::string derived_body_quality(const std::optional<double>& value);

// The uncertainty kind for a planned observation: sigma when an
// uncertainty is present, none otherwise (§5.6).
std::string planned_uncertainty_kind(const ObservationRecord& record);

} // namespace kepler::catalog
