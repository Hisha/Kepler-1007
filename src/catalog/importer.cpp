// K1007-004: catalog import engine implementation (see importer.hpp).
// ONE-TIME server initialization: preflight (identity, schema, migration
// validity, seeds, EMPTY catalog) → source insert → per-system INSERT-only
// writes inside ONE all-or-nothing transaction → commit. A second run
// against an initialized catalog is refused before any transaction opens.

#include "catalog/importer.hpp"

#include <cmath>
#include <map>

#include "catalog/tap_query.hpp" // kSourceKey/kSourceDisplayName/kSourceDescription

namespace kepler::catalog {
namespace {

// The development database identity verified by preflight (owner correction
// 2026-12-14: `kepler1007` IS the development database; kepler::db holds the
// canonical constant but lives behind SDK headers this module avoids).
constexpr std::string_view kExpectedDatabaseName = "kepler1007";

// The 13 tables the schema must provide (V001–V003 + schema_migrations).
constexpr const char* kRequiredTables[] = {
    "game_constants",     "catalog_sources",      "generation_runs",
    "body_types",         "systems",              "system_catalog_ids",
    "celestial_bodies",   "asteroid_field_properties", "catalog_observations",
    "orbits",             "body_provenance",      "simulation_clock",
    "schema_migrations",
};

// The catalog tables that MUST be empty before initialization writes
// (owner decision 2026-12-14: the importer is a one-time initialization
// tool; any pre-existing catalog row means the database is already
// initialized and the run is refused with "already initialized").
// asteroid_field_properties, generation_runs and simulation_clock are
// deliberately NOT part of this contract: the import pipeline never reads
// or writes them.
constexpr const char* kCatalogTables[] = {
    "catalog_sources", "systems",           "system_catalog_ids",
    "celestial_bodies", "catalog_observations", "body_provenance",
    "orbits",
};

constexpr std::string_view kProvenanceNotes =
    "pscomppars composite; K1007-004";

bool text_equals(const DbValue& value, std::string_view expected) {
    return value.kind == DbValue::Kind::Text && value.text == expected;
}

DbParam double_or_null(const std::optional<double>& value) {
    return value.has_value() ? DbParam::make_number(*value) : DbParam::null();
}

DbParam text_or_null(const std::optional<std::string>& value) {
    return value.has_value() ? DbParam::make_text(*value) : DbParam::null();
}

} // namespace

// ── Pure helpers ──────────────────────────────────────────────────────────

std::optional<std::int64_t> db_value_as_int64(const DbValue& value) {
    if (value.kind == DbValue::Kind::Integer) {
        return value.integer;
    }
    if (value.kind == DbValue::Kind::Double) {
        if (std::isfinite(value.number) &&
            value.number == std::floor(value.number) &&
            value.number >= -9.0e18 && value.number <= 9.0e18) {
            return static_cast<std::int64_t>(value.number);
        }
    }
    return std::nullopt;
}

std::string derived_body_quality(const std::optional<double>& value) {
    return value.has_value() ? "measured" : "unknown";
}

std::string planned_uncertainty_kind(const ObservationRecord& record) {
    return record.uncertainty.has_value() ? "sigma" : "none";
}

// ── Unit constants / timestamp helpers ────────────────────────────────────

bool load_unit_constants(ICatalogConnection& connection,
                         UnitConstants& constants_out,
                         std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!connection.query(
            "SELECT constant_key, value FROM game_constants "
            "WHERE constant_key IN ('solar_mass_kg', 'earth_mass_kg', "
            "'earth_radius_m', 'solar_radius_m', 'solar_luminosity_w') "
            "ORDER BY constant_key",
            {}, rows, error_out)) {
        return false;
    }
    std::map<std::string, double> values;
    for (const auto& row : rows) {
        if (row.size() < 2 || row[0].kind != DbValue::Kind::Text) {
            error_out = "game_constants row unreadable during preflight";
            return false;
        }
        double value = 0;
        if (row[1].kind == DbValue::Kind::Double) {
            value = row[1].number;
        } else if (row[1].kind == DbValue::Kind::Integer) {
            value = static_cast<double>(row[1].integer);
        } else {
            error_out = "game_constants." + row[0].text +
                        " has a non-numeric value";
            return false;
        }
        values[row[0].text] = value;
    }
    const auto require = [&values, &error_out](
                             const char* key, double& target) -> bool {
        const auto it = values.find(key);
        if (it == values.end()) {
            error_out = std::string("required game_constants row missing: ") +
                        key;
            return false;
        }
        if (!std::isfinite(it->second) || it->second <= 0) {
            error_out = std::string("required game_constants value invalid: ") +
                        key;
            return false;
        }
        target = it->second;
        return true;
    };
    if (!require("solar_mass_kg", constants_out.solar_mass_kg) ||
        !require("earth_mass_kg", constants_out.earth_mass_kg) ||
        !require("earth_radius_m", constants_out.earth_radius_m) ||
        !require("solar_radius_m", constants_out.solar_radius_m) ||
        !require("solar_luminosity_w", constants_out.solar_luminosity_w)) {
        return false;
    }
    return true;
}

bool utc_timestamp_to_datetime(std::string_view timestamp,
                               std::string& datetime_out) {
    // Strict YYYYMMDDTHHMMSSZ (16 characters).
    if (timestamp.size() != 16 || timestamp[8] != 'T' ||
        timestamp[15] != 'Z') {
        return false;
    }
    const auto digits = [&timestamp](std::size_t from, std::size_t to) {
        for (std::size_t i = from; i < to; ++i) {
            if (timestamp[i] < '0' || timestamp[i] > '9') {
                return false;
            }
        }
        return true;
    };
    if (!digits(0, 8) || !digits(9, 15)) {
        return false;
    }
    const auto num = [&timestamp](std::size_t from, std::size_t to) {
        int value = 0;
        for (std::size_t i = from; i < to; ++i) {
            value = value * 10 + (timestamp[i] - '0');
        }
        return value;
    };
    const int year = num(0, 4);
    const int month = num(4, 6);
    const int day = num(6, 8);
    const int hour = num(9, 11);
    const int minute = num(11, 13);
    const int second = num(13, 15);
    if (year < 1970 || year > 9999 || month < 1 || month > 12 || day > 31 ||
        hour > 23 || minute > 59 || second > 59) {
        return false;
    }
    // Digits validated above; assemble directly from the timestamp
    // characters (no int re-parsing, no format-truncation concerns).
    std::string datetime;
    datetime.reserve(19);
    datetime.append(timestamp, 0, 4); // YYYY
    datetime += '-';
    datetime.append(timestamp, 4, 2); // MM
    datetime += '-';
    datetime.append(timestamp, 6, 2); // DD
    datetime += ' ';
    datetime.append(timestamp, 9, 2); // HH
    datetime += ':';
    datetime.append(timestamp, 11, 2); // MM
    datetime += ':';
    datetime.append(timestamp, 13, 2); // SS
    datetime_out = std::move(datetime);
    return true;
}

// ── CatalogImporter ───────────────────────────────────────────────────────

bool CatalogImporter::maybe_fault(std::string& error_out) {
    if (fault_after_ > 0 && write_statements_ >= fault_after_) {
        error_out = "fault injection: import aborted after " +
                    std::to_string(fault_after_) + " write statement(s)";
        return false;
    }
    return true;
}

bool CatalogImporter::insert(std::string_view sql,
                             const std::vector<DbParam>& params,
                             std::int64_t& last_insert_id_out,
                             std::string& error_out) {
    if (!connection_->execute(sql, params, last_insert_id_out, error_out)) {
        return false;
    }
    ++write_statements_;
    return maybe_fault(error_out);
}

bool CatalogImporter::query_rows(std::string_view sql,
                                 const std::vector<DbParam>& params,
                                 std::vector<std::vector<DbValue>>& rows_out,
                                 std::string& error_out) {
    return connection_->query(sql, params, rows_out, error_out);
}

bool CatalogImporter::preflight(const ImportOptions& options,
                                UnitConstants& constants_out,
                                std::string& error_out) {
    // 1. Connected database identity (IMP6: verified before any write).
    {
        std::vector<std::vector<DbValue>> rows;
        if (!query_rows("SELECT DATABASE()", {}, rows, error_out)) {
            return false;
        }
        if (rows.size() != 1 || rows[0].size() != 1 ||
            rows[0][0].kind != DbValue::Kind::Text ||
            rows[0][0].text != kExpectedDatabaseName) {
            error_out = "preflight: connected database is not '" +
                        std::string(kExpectedDatabaseName) +
                        "'; refusing to write";
            return false;
        }
    }
    // 2. Required tables present.
    {
        std::string in_list;
        for (std::size_t i = 0; i < std::size(kRequiredTables); ++i) {
            if (i > 0) {
                in_list += ", ";
            }
            in_list += '\'';
            in_list += kRequiredTables[i];
            in_list += '\'';
        }
        std::vector<std::vector<DbValue>> rows;
        if (!query_rows("SELECT COUNT(*) FROM information_schema.tables "
                        "WHERE table_schema = DATABASE() AND table_name IN (" +
                            in_list + ")",
                        {}, rows, error_out)) {
            return false;
        }
        const auto count =
            rows.size() == 1 && rows[0].size() == 1
                ? db_value_as_int64(rows[0][0])
                : std::nullopt;
        if (!count.has_value() || *count != 13) {
            error_out = "preflight: expected 13 schema tables, found " +
                        (count.has_value() ? std::to_string(*count)
                                           : std::string("an unknown count"));
            return false;
        }
    }
    // 3. Migrations installed AND valid: the history rows must match the
    // expected migration set (version + name + SHA-256 of the migration
    // file's exact bytes) exactly — fail closed on a missing row, a name
    // mismatch, a checksum mismatch or extra rows (tampered or diverged
    // migration). The expected set is populated by the tool layer from the
    // repo migration files BEFORE any connection exists.
    {
        if (options.expected_migrations.empty()) {
            error_out =
                "preflight: no expected migrations provided; refusing";
            return false;
        }
        std::vector<std::vector<DbValue>> rows;
        if (!query_rows("SELECT version, name, checksum_hex "
                        "FROM schema_migrations ORDER BY version",
                        {}, rows, error_out)) {
            return false;
        }
        if (rows.size() != options.expected_migrations.size()) {
            error_out = "preflight: schema_migrations has " +
                        std::to_string(rows.size()) + " row(s), expected " +
                        std::to_string(options.expected_migrations.size()) +
                        " (migrations not installed or unexpected history)";
            return false;
        }
        for (const ExpectedMigration& expected :
             options.expected_migrations) {
            const std::vector<DbValue>* found = nullptr;
            for (const auto& row : rows) {
                if (row.size() < 3) {
                    error_out = "schema_migrations row too narrow";
                    return false;
                }
                const auto version = db_value_as_int64(row[0]);
                if (version.has_value() &&
                    *version == static_cast<std::int64_t>(expected.version)) {
                    found = &row;
                    break;
                }
            }
            if (found == nullptr) {
                error_out = "preflight: schema_migrations is missing version " +
                            std::to_string(expected.version) + " (" +
                            expected.name + ")";
                return false;
            }
            if ((*found)[1].kind != DbValue::Kind::Text ||
                (*found)[1].text != expected.name) {
                error_out = "preflight: schema_migrations version " +
                            std::to_string(expected.version) +
                            " has a different name than the migration file";
                return false;
            }
            if ((*found)[2].kind != DbValue::Kind::Text ||
                (*found)[2].text != expected.checksum_hex) {
                error_out = "preflight: schema_migrations version " +
                            std::to_string(expected.version) + " (" +
                            expected.name +
                            ") checksum does not match the migration file "
                            "(tampered or diverged migration; refusing)";
                return false;
            }
        }
    }
    // 4. Required body types seeded.
    {
        std::vector<std::vector<DbValue>> rows;
        if (!query_rows("SELECT type_key FROM body_types WHERE type_key IN "
                        "('star', 'planet') ORDER BY type_key",
                        {}, rows, error_out)) {
            return false;
        }
        if (rows.size() != 2 ||
            !text_equals(rows[0][0], "planet") ||
            !text_equals(rows[1][0], "star")) {
            error_out = "preflight: required body_types 'star'/'planet' missing";
            return false;
        }
    }
    // 5. Conversion constants seeded (D-CONSTRAINTS: fail closed).
    if (!load_unit_constants(*connection_, constants_out, error_out)) {
        return false;
    }
    // 6. Initialization contract: every catalog table must be EMPTY. The
    // importer is a one-time initialization tool (owner decision
    // 2026-12-14); any pre-existing catalog row means the database is
    // already initialized. This check runs BEFORE any transaction opens,
    // so a refused second init writes nothing at all.
    {
        std::vector<std::string> populated;
        for (const char* table : kCatalogTables) {
            std::vector<std::vector<DbValue>> rows;
            if (!query_rows(std::string("SELECT COUNT(*) FROM ") + table,
                            {}, rows, error_out)) {
                return false;
            }
            const auto count =
                rows.size() == 1 && rows[0].size() == 1
                    ? db_value_as_int64(rows[0][0])
                    : std::nullopt;
            if (!count.has_value()) {
                error_out = std::string("preflight: catalog table '") + table +
                            "' row count unreadable";
                return false;
            }
            if (*count > 0) {
                populated.emplace_back(std::string(table) + " (" +
                                       std::to_string(*count) + " row(s))");
            }
        }
        if (!populated.empty()) {
            std::string detail;
            for (std::size_t i = 0; i < populated.size(); ++i) {
                if (i > 0) {
                    detail += "; ";
                }
                detail += populated[i];
            }
            error_out = "preflight: database '" +
                        std::string(kExpectedDatabaseName) +
                        "' is already initialized (" + detail +
                        "); this importer is a one-time initialization tool "
                        "and never modifies an initialized database";
            return false;
        }
    }
    return true;
}

bool CatalogImporter::insert_source(const CacheMetadata& meta, bool dry_run,
                                    std::int64_t& source_id_out,
                                    std::string& error_out) {
    if (dry_run) {
        source_id_out = -1; // would be created; no writes in dry run
        return true;
    }
    // The empty-catalog preflight guarantees no catalog_sources row
    // exists; a duplicate-key rejection from the UNIQUE(source_key,
    // catalog_version) constraint (concurrent write) fails closed via the
    // execute error.
    std::int64_t last_insert_id = 0;
    if (!insert("INSERT INTO catalog_sources (source_key, display_name, "
                "catalog_version, description) VALUES (?, ?, ?, ?)",
                {DbParam::make_text(std::string(kSourceKey)),
                 DbParam::make_text(std::string(kSourceDisplayName)),
                 DbParam::make_text(meta.retrieved_utc),
                 DbParam::make_text(std::string(kSourceDescription))},
                last_insert_id, error_out)) {
        return false;
    }
    if (last_insert_id <= 0) {
        error_out = "catalog_sources insert produced no id";
        return false;
    }
    source_id_out = last_insert_id;
    return true;
}

bool CatalogImporter::import_system(const SystemNormalization& normalized,
                                    std::int64_t source_id,
                                    const std::string& ingest_at,
                                    const std::string& ingest_batch,
                                    const ImportOptions& options,
                                    ImportReport& report,
                                    std::string& error_out) {
    const std::string& hostname = normalized.hostname;
    const std::size_t body_count = 1 + normalized.planets.size();

    if (options.dry_run) {
        // "would" counts only: nothing is written and no transaction
        // exists (run() opens none in dry run).
        report.counts.systems_created += 1;
        report.counts.catalog_ids_created += 1;
        report.counts.bodies_created += body_count;
        report.counts.provenance_created += body_count;
        report.counts.observations_created += normalized.observations.size();
        return true;
    }

    // ── systems row (D-IDENTITY: the hostname is both internal
    // designation and display name; D-POSITION: positions NULL +
    // 'unknown'; membership 'candidate').
    std::int64_t system_id = 0;
    if (!insert("INSERT INTO systems (internal_designation, "
                "display_name, membership_status, is_origin, "
                "position_frame, position_x_m, position_y_m, "
                "position_z_m, position_quality) VALUES "
                "(?, ?, 'candidate', 0, 'kepler1007-inertial', NULL, "
                "NULL, NULL, 'unknown')",
                {DbParam::make_text(hostname), DbParam::make_text(hostname)},
                system_id, error_out)) {
        return false;
    }
    if (system_id <= 0) {
        error_out = "systems insert produced no id";
        return false;
    }

    // ── system_catalog_ids row (external identity: the hostname).
    std::int64_t unused = 0;
    if (!insert("INSERT INTO system_catalog_ids (system_id, source_id, "
                "external_catalog_id, alias) VALUES (?, ?, ?, NULL)",
                {DbParam::make_integer(system_id),
                 DbParam::make_integer(source_id),
                 DbParam::make_text(hostname)},
                unused, error_out)) {
        return false;
    }

    // ── celestial_bodies: star first, then planets (pl_name ascending —
    // deterministic write order). body_ids[0] is the star.
    std::vector<std::int64_t> body_ids;
    body_ids.reserve(body_count);
    const auto insert_body = [&](const BodyRecord& record) -> bool {
        std::vector<DbParam> params;
        params.push_back(DbParam::make_integer(system_id));
        if (!record.is_star) {
            params.push_back(DbParam::make_text(record.local_designation));
        }
        params.push_back(DbParam::make_text(record.display_name));
        params.push_back(double_or_null(record.mass_kg));
        params.push_back(
            DbParam::make_text(derived_body_quality(record.mass_kg)));
        params.push_back(double_or_null(record.radius_m));
        params.push_back(
            DbParam::make_text(derived_body_quality(record.radius_m)));
        params.push_back(double_or_null(record.luminosity_w));
        params.push_back(
            DbParam::make_text(derived_body_quality(record.luminosity_w)));
        params.push_back(double_or_null(record.temperature_k));
        params.push_back(
            DbParam::make_text(derived_body_quality(record.temperature_k)));
        params.push_back(record.spectral_class.empty()
                             ? DbParam::null()
                             : DbParam::make_text(record.spectral_class));
        const std::string sql = record.is_star
            ? "INSERT INTO celestial_bodies (system_id, type_key, "
              "local_designation, display_name, mass_kg, mass_quality, "
              "radius_m, radius_quality, luminosity_w, luminosity_quality, "
              "temperature_k, temperature_quality, spectral_class) VALUES "
              "(?, 'star', NULL, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"
            : "INSERT INTO celestial_bodies (system_id, type_key, "
              "local_designation, display_name, mass_kg, mass_quality, "
              "radius_m, radius_quality, luminosity_w, luminosity_quality, "
              "temperature_k, temperature_quality, spectral_class) VALUES "
              "(?, 'planet', ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)";
        std::int64_t new_id = 0;
        if (!insert(sql, params, new_id, error_out)) {
            return false;
        }
        if (new_id <= 0) {
            error_out = std::string("celestial_bodies insert for '") +
                        (record.is_star ? hostname : record.local_designation) +
                        "' produced no id";
            return false;
        }
        body_ids.push_back(new_id);
        return true;
    };
    if (!insert_body(normalized.star)) {
        return false;
    }
    for (const BodyRecord& planet : normalized.planets) {
        if (!insert_body(planet)) {
            return false;
        }
    }

    // ── body_provenance: exactly one row per created body (star: external
    // identity = hostname; planets: pl_name).
    const auto insert_provenance =
        [&](std::int64_t body_id, const std::string& external) -> bool {
        std::int64_t unused_id = 0;
        if (!insert("INSERT INTO body_provenance (body_id, origin, "
                    "source_id, external_object_id, generation_run_id, "
                    "body_seed, ingested_at, notes) VALUES "
                    "(?, 'catalog', ?, ?, NULL, NULL, ?, ?)",
                    {DbParam::make_integer(body_id),
                     DbParam::make_integer(source_id),
                     DbParam::make_text(external),
                     DbParam::make_text(ingest_at),
                     DbParam::make_text(std::string(kProvenanceNotes))},
                    unused_id, error_out)) {
            return false;
        }
        return true;
    };
    if (!insert_provenance(body_ids[0], hostname)) {
        return false;
    }
    for (std::size_t index = 1; index < body_ids.size(); ++index) {
        if (!insert_provenance(body_ids[index],
                               normalized.planets[index - 1]
                                   .local_designation)) {
            return false;
        }
    }

    // ── catalog_observations: subject ids resolve against the ids created
    // above; an observation for an unknown planet is a normalization
    // contract violation and fails closed.
    std::map<std::string, std::size_t> planet_slot;
    for (std::size_t index = 0; index < normalized.planets.size(); ++index) {
        planet_slot[normalized.planets[index].local_designation] = index + 1;
    }
    for (const ObservationRecord& record : normalized.observations) {
        std::int64_t subject_body_id = -1; // NULL: system scope
        if (record.scope == ObservationScope::Star) {
            subject_body_id = body_ids[0];
        } else if (record.scope == ObservationScope::Planet) {
            const auto it = planet_slot.find(record.external_object_id);
            if (it == planet_slot.end()) {
                error_out = "normalization produced an observation for "
                            "unknown planet '" +
                            record.external_object_id + "'";
                return false;
            }
            subject_body_id = body_ids[it->second];
        }
        std::int64_t unused_id = 0;
        if (!insert("INSERT INTO catalog_observations (source_id, "
                    "external_object_id, subject_system_id, "
                    "subject_body_id, property_key, value_status, "
                    "value_double, value_text, unit, uncertainty_double, "
                    "uncertainty_kind, observed_at, quality, ingest_batch) "
                    "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, NULL, "
                    "'reported', ?)",
                    {DbParam::make_integer(source_id),
                     DbParam::make_text(record.external_object_id),
                     DbParam::make_integer(system_id),
                     subject_body_id >= 0
                         ? DbParam::make_integer(subject_body_id)
                         : DbParam::null(),
                     DbParam::make_text(record.property_key),
                     DbParam::make_text(record.value_status),
                     double_or_null(record.value_double),
                     text_or_null(record.value_text),
                     text_or_null(record.unit),
                     double_or_null(record.uncertainty),
                     DbParam::make_text(planned_uncertainty_kind(record)),
                     DbParam::make_text(ingest_batch)},
                    unused_id, error_out)) {
            return false;
        }
    }

    report.counts.systems_created += 1;
    report.counts.catalog_ids_created += 1;
    report.counts.bodies_created += body_ids.size();
    report.counts.provenance_created += body_ids.size();
    report.counts.observations_created += normalized.observations.size();
    return true;
}

bool CatalogImporter::run(const Snapshot& snapshot,
                          const SelectionResult& selection,
                          const CacheMetadata& meta,
                          const ImportOptions& options,
                          ImportReport& report_out, std::string& error_out) {
    report_out = ImportReport{};
    report_out.dry_run = options.dry_run;
    write_statements_ = 0;
    fault_after_ = options.fault_after;

    if (!selection.ok) {
        error_out = "selection failed: " + selection.error;
        return false;
    }

    // Preflight runs FIRST in both modes and before any transaction opens:
    // a refused run (e.g. "already initialized") performs zero database
    // activity beyond the read-only verification queries.
    UnitConstants constants;
    if (!preflight(options, constants, error_out)) {
        return false;
    }

    bool transaction_open = false;
    if (!options.dry_run) {
        if (!connection_->begin(error_out)) {
            return false;
        }
        transaction_open = true;
    }

    const auto abort_run = [this, &error_out, &transaction_open](
                               const std::string& message) {
        error_out = message;
        if (transaction_open) {
            std::string rollback_error;
            if (!connection_->rollback(rollback_error)) {
                error_out += "; rollback failed: " + rollback_error;
            }
            transaction_open = false;
        }
        return false;
    };

    std::string ingest_at;
    if (!utc_timestamp_to_datetime(meta.retrieved_utc, ingest_at)) {
        return abort_run("invalid snapshot retrieval timestamp '" +
                         meta.retrieved_utc + "'");
    }

    std::int64_t source_id = 0;
    if (!insert_source(meta, options.dry_run, source_id, error_out)) {
        return abort_run(error_out);
    }
    report_out.source_id = source_id;

    for (const SelectedSystem& system : selection.systems) {
        SystemNormalization normalized;
        std::vector<PropertyRejection> rejections;
        std::string normalize_error;
        if (!normalize_system(system, snapshot, constants, normalized,
                              rejections, normalize_error)) {
            return abort_run("normalization failed: " + normalize_error);
        }
        report_out.rejections.insert(report_out.rejections.end(),
                                     rejections.begin(), rejections.end());
        if (!import_system(normalized, source_id, ingest_at,
                           options.ingest_batch, options, report_out,
                           error_out)) {
            return abort_run("system '" + normalized.hostname +
                             "': " + error_out);
        }
    }

    if (!options.dry_run) {
        if (!connection_->commit(error_out)) {
            // The commit decision is final: never roll back a transaction
            // whose commit has been attempted (the SDK transaction has
            // already released its backend; the connection close at exit
            // handles any server-side residue).
            transaction_open = false;
            error_out = "commit failed: " + error_out;
            return false;
        }
        transaction_open = false;
        report_out.committed = true;
    }
    return true;
}

} // namespace kepler::catalog