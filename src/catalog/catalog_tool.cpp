// kepler1007-catalog (K1007-004 Phase B): acquisition/verification/plan/
// import CLI over the pinned NASA Exoplanet Archive pscomppars snapshot.
//
// Commands:
//   acquire   Cache-first snapshot download. At most TWO serial requests
//             per run (pre-count + snapshot); a valid cache hit performs
//             NO network requests. Bounded retries with jitter, Retry-After
//             handling, immediate stop on HTTP 403 (no evasion).
//   verify    Offline validation: cached snapshot checksum re-verification,
//             strict CSV parse, deterministic selection. No network, no DB,
//             no writes.
//   plan      verify + writes the selection manifest and rejection ledger
//             (assignments/K1007-004/). No network, no DB.
//   import    ONE-TIME initialization of the development database
//             `kepler1007` from the validated snapshot (owner decision
//             2026-12-14: no catalog updating, no revision reconciliation,
//             no ongoing sync — a future update system is a separate
//             future assignment). WITHOUT --import: read-only dry run
//             (preflight + plan; zero writes, no transaction). WITH
//             --import: the explicit write authorization; preflight
//             verifies DB identity, schema, migration validity (checksums
//             vs the repo migration files), seeds and an EMPTY catalog
//             BEFORE any transaction opens — a populated database is
//             refused with "already initialized" and zero changes. Writes
//             happen only inside one all-or-nothing transaction.
//
// Database configuration comes ONLY from KEPLER_DB_* environment variables
// (K1007-002/003 pattern): variable NAMES are reported, values are never
// printed, logged, or copied. The password flows through the SDK
// ICredentialSource/SecretValue contract only.
//
// Fault injection (LIVE4/LIVE5 interruption evidence only):
//   KEPLER_CATALOG_IMPORT_FAULT_AFTER=N  aborts the import transaction
//   after N write statements (rollback; deterministic, fires once).
//
// Exit codes: 0 success, 1 any failure (all failures are explicit).

#include "db/db_config.hpp"
#include "db/migration_runner.hpp"
#include "catalog/csv_parser.hpp"
#include "catalog/http_fetch.hpp"
#include "catalog/importer.hpp"
#include "catalog/manifest.hpp"
#include "catalog/normalize.hpp"
#include "catalog/sdk_connection.hpp"
#include "catalog/selection.hpp"
#include "catalog/sha256.hpp"
#include "catalog/snapshot.hpp"
#include "catalog/tap_query.hpp"

#include <hisha/database/mariadb/MariaDbProvider.hpp>

#include <charconv>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace kepler::catalog;
using kepler::db::connection_options_from_env;
using kepler::db::development_env_names;
using kepler::db::missing_required_env;
using kepler::db::EnvironmentCredentialSource;
using hisha::database::Error;

// ── Pinned pipeline constants ─────────────────────────────────────────────

constexpr const char* kSnapshotName = "pscomppars-k1007-004";
constexpr const char* kDefaultCacheDir = "build/catalog-cache";
constexpr const char* kDefaultManifestPath =
    "assignments/K1007-004/selection-manifest.csv";
constexpr const char* kDefaultRejectionsPath =
    "assignments/K1007-004/evidence/selection-rejections.csv";
constexpr std::string_view kAlgorithmVersion =
    "catalog-mapping-and-selection.md section 4 (K1007-004 Phase B)";
constexpr std::size_t kTargetSystemCount = 101;
constexpr std::size_t kMaxReportedRejections = 20;

// Repo migration directory (the tool runs from the repository root; the
// migration validity check is fail-closed when the directory or files are
// missing).
constexpr const char* kMigrationsDir = "migrations";

// Builds the expected schema_migrations history from the repo migration
// files: discovery (fail-closed on a missing directory, an unparsable
// filename or a duplicate version) plus the SHA-256 checksum of each
// file's exact bytes (same contract as the migration runner). The
// importer's preflight compares the connected database's history against
// this set and refuses on any deviation.
bool build_expected_migrations(std::vector<ExpectedMigration>& out,
                               std::string& error_out) {
    std::vector<kepler::db::MigrationFile> files;
    if (!kepler::db::discover_migration_files(kMigrationsDir, files,
                                              error_out)) {
        return false;
    }
    if (files.empty()) {
        error_out = std::string("no migration files found in '") +
                    kMigrationsDir + "'";
        return false;
    }
    out.clear();
    out.reserve(files.size());
    for (const kepler::db::MigrationFile& file : files) {
        ExpectedMigration expected;
        expected.version = file.version;
        expected.name = file.name;
        std::string hex;
        if (!kepler::db::sha256_file_hex(file.path, hex, error_out)) {
            error_out = "cannot checksum migration file '" + file.path +
                        "': " + error_out;
            return false;
        }
        expected.checksum_hex = std::move(hex);
        out.push_back(std::move(expected));
    }
    return true;
}

// Provider-compliance request policy (provider-access-and-scaling.md §4:
// conservative project defaults; one in-flight request, bounded retries).
FetchPolicy fetch_policy() {
    FetchPolicy policy;
    policy.max_attempts = 3;
    policy.base_delay = std::chrono::milliseconds(2000);
    policy.max_delay = std::chrono::milliseconds(30000);
    policy.max_response_bytes = 64U * 1024U * 1024U;
    policy.max_retry_after_seconds = 300;
    return policy;
}

// ── Production sleeper/jitter (deterministic sources live in tests) ──────

class SystemSleeper final : public ISleeper {
public:
    void sleep_milliseconds(long long milliseconds) override {
        if (milliseconds > 0) {
            std::this_thread::sleep_for(
                std::chrono::milliseconds(milliseconds));
        }
    }
    std::time_t now() const override { return std::time(nullptr); }
};

class RandomJitter final : public JitterSource {
public:
    RandomJitter() : rng_(seed()) {}
    double uniform() override {
        std::uniform_real_distribution<double> distribution(0.0, 1.0);
        return distribution(rng_);
    }

private:
    static std::uint64_t seed() {
        std::random_device device;
        std::uint64_t value = 0;
        for (int i = 0; i < 8; ++i) {
            value = (value << 8) | device();
        }
        return value;
    }
    std::mt19937_64 rng_;
};

// ── Safe SDK error text (names/values of credentials never appear) ───────

std::string error_text(const Error& error) {
    std::string text;
    text += "code=";
    text += std::to_string(static_cast<int>(error.code));
    text += " sqlstate=";
    text += std::string(error.sqlstate.data(),
                        strnlen(error.sqlstate.data(), error.sqlstate.size()));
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

// ── Shared snapshot loading ───────────────────────────────────────────────

struct LoadedSnapshot {
    std::string body;
    CacheMetadata meta;
    Snapshot snapshot;
    SelectionResult selection;
};

// Loads the cached snapshot, re-verifies its checksum, parses and validates
// it against the pinned column list and the recorded pre-count, then runs
// the deterministic selection. Fails closed at every step. No network.
bool load_and_validate(const std::string& cache_dir,
                       const std::string& snapshot_name,
                       LoadedSnapshot& out, std::string& error_out) {
    if (!load_snapshot(cache_dir, snapshot_name, out.body, out.meta,
                       error_out)) {
        return false;
    }
    if (!parse_snapshot_csv(out.body, kSnapshotColumns(),
                            static_cast<long long>(out.meta.precount),
                            out.snapshot, error_out)) {
        return false;
    }
    out.selection = select_systems(out.snapshot, kTargetSystemCount);
    if (!out.selection.ok) {
        error_out = "selection failed: " + out.selection.error;
        return false;
    }
    return true;
}

void print_snapshot_summary(const LoadedSnapshot& loaded) {
    std::cout << "snapshot: retrieved=" << loaded.meta.retrieved_utc
              << " rows=" << loaded.meta.row_count
              << " precount=" << loaded.meta.precount << " bytes="
              << loaded.meta.byte_count << '\n';
    std::cout << "sha256: " << loaded.meta.sha256 << '\n';
    std::cout << "selection: systems=" << loaded.selection.systems.size()
              << " rejections=" << loaded.selection.rejections.size() << '\n';
    if (!loaded.selection.systems.empty()) {
        std::cout << "slot 0 (reserved): "
                  << loaded.selection.systems[0].hostname << '\n';
    }
}

// ── acquire ───────────────────────────────────────────────────────────────

int cmd_acquire(const std::string& cache_dir, const std::string& snapshot_name,
                std::string& error_out) {
    // Cache-first: a valid cached snapshot means ZERO network requests.
    if (has_snapshot(cache_dir, snapshot_name)) {
        std::string body;
        CacheMetadata meta;
        if (!load_snapshot(cache_dir, snapshot_name, body, meta, error_out)) {
            return EXIT_FAILURE;
        }
        Snapshot snapshot;
        if (!parse_snapshot_csv(body, kSnapshotColumns(),
                                static_cast<long long>(meta.precount),
                                snapshot, error_out)) {
            error_out = "cached snapshot failed validation: " + error_out;
            return EXIT_FAILURE;
        }
        std::cout << "kepler1007-catalog acquire: cache hit (no network "
                     "requests)\n";
        std::cout << "snapshot: " << cache_dir << '/' << snapshot_name
                  << ".csv retrieved=" << meta.retrieved_utc << " rows="
                  << meta.row_count << " precount=" << meta.precount
                  << " bytes=" << meta.byte_count << '\n';
        std::cout << "sha256: " << meta.sha256 << '\n';
        return EXIT_SUCCESS;
    }

    // Fresh acquisition: exactly two serial requests (pre-count, snapshot).
    const FetchPolicy policy = fetch_policy();
    CurlTransport transport(policy.max_response_bytes,
                            std::chrono::seconds(40));
    SystemSleeper sleeper;
    RandomJitter jitter;

    // Request 1: drift-detection pre-count.
    const std::string precount_query = build_precount_query();
    const std::string precount_url =
        build_tap_url(kTapSyncEndpoint, precount_query);
    std::cout << "kepler1007-catalog acquire: request 1/2 (pre-count)\n";
    const FetchResult precount_result =
        fetch_with_retries(transport, policy, precount_url, sleeper, jitter);
    if (precount_result.status != FetchStatus::Success) {
        error_out = std::string("pre-count fetch ") +
                    fetch_status_text(precount_result.status) + ": " +
                    precount_result.error;
        return EXIT_FAILURE;
    }
    long long precount = 0;
    {
        const CsvParseResult parsed =
            parse_csv_rfc4180(precount_result.body);
        if (!parsed.ok || parsed.records.size() != 2 ||
            parsed.records[1].size() != 1) {
            error_out = "pre-count response is not a single count row";
            return EXIT_FAILURE;
        }
        const std::string& cell = parsed.records[1][0];
        const auto conversion = std::from_chars(cell.data(),
                                                cell.data() + cell.size(),
                                                precount);
        if (conversion.ec != std::errc() || conversion.ptr !=
                                                   cell.data() + cell.size() ||
            precount <= 0) {
            error_out = "pre-count value is not a positive integer";
            return EXIT_FAILURE;
        }
    }
    std::cout << "pre-count: " << precount << " rows\n";

    // Request 2: the pinned snapshot (explicit columns, stable order).
    const std::string snapshot_query = build_snapshot_query();
    const std::string snapshot_url =
        build_tap_url(kTapSyncEndpoint, snapshot_query);
    std::cout << "kepler1007-catalog acquire: request 2/2 (snapshot)\n";
    const FetchResult snapshot_result =
        fetch_with_retries(transport, policy, snapshot_url, sleeper, jitter);
    if (snapshot_result.status != FetchStatus::Success) {
        error_out = std::string("snapshot fetch ") +
                    fetch_status_text(snapshot_result.status) + ": " +
                    snapshot_result.error;
        return EXIT_FAILURE;
    }

    // Validate BEFORE anything is cached: a malformed response must never
    // become a snapshot.
    Snapshot snapshot;
    std::string parse_error;
    if (!parse_snapshot_csv(snapshot_result.body, kSnapshotColumns(), precount,
                            snapshot, parse_error)) {
        error_out = "snapshot response failed validation: " + parse_error;
        return EXIT_FAILURE;
    }

    CacheMetadata meta;
    meta.endpoint = std::string(kTapSyncEndpoint);
    meta.url = snapshot_url;
    meta.query = snapshot_query;
    meta.retrieved_utc = utc_timestamp_now();
    meta.sha256 = Sha256::hex_of(snapshot_result.body);
    meta.byte_count = snapshot_result.body.size();
    meta.row_count = snapshot.rows.size();
    meta.precount = static_cast<std::size_t>(precount);

    std::string remove_error;
    if (!remove_partial_snapshot(cache_dir, snapshot_name, remove_error)) {
        error_out = remove_error;
        return EXIT_FAILURE;
    }
    if (!save_snapshot(cache_dir, snapshot_name, snapshot_result.body, meta,
                       error_out)) {
        return EXIT_FAILURE;
    }
    std::cout << "kepler1007-catalog acquire: snapshot cached at "
              << cache_dir << '/' << snapshot_name << ".csv\n";
    std::cout << "retrieved=" << meta.retrieved_utc << " rows="
              << meta.row_count << " bytes=" << meta.byte_count << '\n';
    std::cout << "sha256: " << meta.sha256 << '\n';
    return EXIT_SUCCESS;
}

// ── verify ────────────────────────────────────────────────────────────────

int cmd_verify(const std::string& cache_dir, const std::string& snapshot_name,
               std::string& error_out) {
    LoadedSnapshot loaded;
    if (!load_and_validate(cache_dir, snapshot_name, loaded, error_out)) {
        return EXIT_FAILURE;
    }
    std::cout << "kepler1007-catalog verify: snapshot checksum, CSV "
              << "contract and selection verified (offline)\n";
    print_snapshot_summary(loaded);
    return EXIT_SUCCESS;
}

// ── plan ──────────────────────────────────────────────────────────────────

int cmd_plan(const std::string& cache_dir, const std::string& snapshot_name,
             const std::string& manifest_path,
             const std::string& rejections_path, std::string& error_out) {
    LoadedSnapshot loaded;
    if (!load_and_validate(cache_dir, snapshot_name, loaded, error_out)) {
        return EXIT_FAILURE;
    }
    const std::string manifest = build_selection_manifest(
        loaded.selection, loaded.meta, loaded.meta.retrieved_utc,
        kAlgorithmVersion);
    const std::string rejections =
        build_selection_rejections(loaded.selection);
    if (!write_text_file_atomic(manifest_path, manifest, error_out)) {
        return EXIT_FAILURE;
    }
    if (!write_text_file_atomic(rejections_path, rejections, error_out)) {
        return EXIT_FAILURE;
    }
    std::cout << "kepler1007-catalog plan: manifest written to "
              << manifest_path << " (" << loaded.selection.systems.size()
              << " systems)\n";
    std::cout << "rejection ledger written to " << rejections_path << " ("
              << loaded.selection.rejections.size() << " rejections)\n";
    print_snapshot_summary(loaded);
    return EXIT_SUCCESS;
}

// ── import ────────────────────────────────────────────────────────────────

int cmd_import(const std::string& cache_dir, const std::string& snapshot_name,
               bool write_authorized, std::string& error_out) {
    LoadedSnapshot loaded;
    if (!load_and_validate(cache_dir, snapshot_name, loaded, error_out)) {
        return EXIT_FAILURE;
    }

    // Migration validity contract (fail-closed BEFORE any connection):
    // the database's schema_migrations history must match this repo's
    // migration files exactly (version + name + SHA-256 of file bytes).
    std::vector<ExpectedMigration> expected_migrations;
    if (!build_expected_migrations(expected_migrations, error_out)) {
        return EXIT_FAILURE;
    }

    // Database environment (NAMES only are ever reported).
    const auto names = development_env_names();
    const auto missing = missing_required_env(names);
    if (!missing.empty()) {
        error_out = "missing required environment variable(s):";
        for (const std::string& name : missing) {
            error_out += ' ';
            error_out += name;
        }
        return EXIT_FAILURE;
    }
    std::string options_error;
    auto options = connection_options_from_env(names, options_error);
    if (!options) {
        error_out = options_error;
        return EXIT_FAILURE;
    }
    // The development database identity is a hard guard (owner correction
    // 2026-12-14): never connect for import under any other configured name.
    if (options->database != kepler::db::kDevelopmentDatabaseName) {
        error_out = "configured database '" + options->database +
                    "' is not '" +
                    std::string(kepler::db::kDevelopmentDatabaseName) +
                    "'; refusing";
        return EXIT_FAILURE;
    }

    auto factory = hisha::database::mariadb::create_factory();
    EnvironmentCredentialSource credentials(names.password);
    auto connection_result =
        factory->connect(*options, hisha::database::DatabaseLimits{},
                         credentials);
    if (!connection_result) {
        error_out = "connect failed: " + error_text(connection_result.error());
        return EXIT_FAILURE;
    }
    auto connection = std::move(connection_result).value();

    // Fault injection hook (LIVE4/LIVE5 evidence only; deterministic).
    std::size_t fault_after = 0;
    if (const char* fault_env =
            std::getenv("KEPLER_CATALOG_IMPORT_FAULT_AFTER")) {
        const std::string text(fault_env);
        std::size_t value = 0;
        const auto conversion = std::from_chars(text.data(),
                                                text.data() + text.size(),
                                                value);
        if (conversion.ec != std::errc() ||
            conversion.ptr != text.data() + text.size()) {
            connection->close();
            error_out = "KEPLER_CATALOG_IMPORT_FAULT_AFTER is not a "
                        "non-negative integer; refusing";
            return EXIT_FAILURE;
        }
        fault_after = value;
    }

    ImportOptions import_options;
    import_options.ingest_batch =
        "k1007-004-" + loaded.meta.retrieved_utc;
    import_options.dry_run = !write_authorized;
    import_options.fault_after = fault_after;
    import_options.expected_migrations = std::move(expected_migrations);

    std::cout << "kepler1007-catalog import: "
              << (write_authorized ? "LIVE WRITE MODE (--import)"
                                   : "dry run (no --import; zero writes)")
              << " (one-time initialization)\n";
    print_snapshot_summary(loaded);
    std::cout << "ingest_batch: " << import_options.ingest_batch << '\n';
    std::cout << "expected migrations: "
              << import_options.expected_migrations.size() << '\n';
    if (fault_after > 0) {
        std::cout << "fault injection: abort after " << fault_after
                  << " write statement(s)\n";
    }

    SdkCatalogConnection db_connection(*connection);
    CatalogImporter importer(db_connection);
    ImportReport report;
    const bool ok = importer.run(loaded.snapshot, loaded.selection,
                                 loaded.meta, import_options, report,
                                 error_out);
    connection->close();
    if (!ok) {
        error_out = "import failed: " + error_out;
        return EXIT_FAILURE;
    }

    const ImportCounts& counts = report.counts;
    std::cout << "source_id: " << report.source_id << '\n';
    std::cout << "systems: created=" << counts.systems_created << '\n';
    std::cout << "catalog_ids: created=" << counts.catalog_ids_created
              << '\n';
    std::cout << "bodies: created=" << counts.bodies_created << '\n';
    std::cout << "provenance: created=" << counts.provenance_created
              << '\n';
    std::cout << "observations: created=" << counts.observations_created
              << '\n';
    std::cout << "property rejections: " << report.rejections.size() << '\n';
    for (std::size_t i = 0;
         i < report.rejections.size() && i < kMaxReportedRejections; ++i) {
        const PropertyRejection& rejection = report.rejections[i];
        std::cout << "  rejected: host=" << rejection.hostname
                  << " planet=" << rejection.pl_name
                  << " column=" << rejection.property
                  << " reason=" << rejection.reason << '\n';
    }
    std::cout << "committed: " << (report.committed ? "yes" : "no")
              << " dry_run: " << (report.dry_run ? "yes" : "no") << '\n';
    return EXIT_SUCCESS;
}

// ── usage / dispatch ──────────────────────────────────────────────────────

void print_usage() {
    std::cout <<
        "usage: kepler1007-catalog <command> [options]\n"
        "\n"
        "commands:\n"
        "  acquire   download the pinned pscomppars snapshot (cache-first;\n"
        "            at most two serial requests per run)\n"
        "  verify    offline checksum/CSV/selection validation (no writes)\n"
        "  plan      verify + write the selection manifest and rejection\n"
        "            ledger (no DB)\n"
        "  import    one-time initialization of kepler1007 (NO catalog\n"
        "            updating/reconciliation; refuses an initialized\n"
        "            database); WITHOUT --import: read-only dry run;\n"
        "            WITH --import: explicit authorized write\n"
        "            (transactional, identity-verified)\n"
        "\n"
        "options:\n"
        "  --cache-dir DIR     snapshot cache (default: " +
        std::string(kDefaultCacheDir) + ")\n"
        "  --snapshot NAME     snapshot name (default: " +
        std::string(kSnapshotName) + ")\n"
        "  --manifest PATH     plan output (default: " +
        std::string(kDefaultManifestPath) + ")\n"
        "  --rejections PATH   plan output (default: " +
        std::string(kDefaultRejectionsPath) + ")\n"
        "  --import            explicit DB write authorization (import)\n"
        "  --help              this text\n"
        "\n"
        "environment (import): KEPLER_DB_HOST, KEPLER_DB_PORT, KEPLER_DB_NAME,\n"
        "KEPLER_DB_USER, KEPLER_DB_PASSWORD, KEPLER_DB_CA_FILE\n"
        "(names only are reported; values never are)\n"
        "fault injection (evidence runs only):\n"
        "KEPLER_CATALOG_IMPORT_FAULT_AFTER=N\n";
}

} // namespace

int main(int argc, char** argv) {
    std::string command;
    std::string cache_dir = kDefaultCacheDir;
    std::string snapshot_name = kSnapshotName;
    std::string manifest_path = kDefaultManifestPath;
    std::string rejections_path = kDefaultRejectionsPath;
    bool write_authorized = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg(argv[i]);
        if (arg == "--help" || arg == "-h") {
            print_usage();
            return EXIT_SUCCESS;
        } else if (arg.rfind("--cache-dir=", 0) == 0) {
            cache_dir = arg.substr(std::strlen("--cache-dir="));
        } else if (arg.rfind("--snapshot=", 0) == 0) {
            snapshot_name = arg.substr(std::strlen("--snapshot="));
        } else if (arg.rfind("--manifest=", 0) == 0) {
            manifest_path = arg.substr(std::strlen("--manifest="));
        } else if (arg.rfind("--rejections=", 0) == 0) {
            rejections_path = arg.substr(std::strlen("--rejections="));
        } else if (arg == "--import") {
            write_authorized = true;
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "kepler1007-catalog: unknown option '" << arg
                      << "'\n";
            return EXIT_FAILURE;
        } else if (command.empty()) {
            command = arg;
        } else {
            std::cerr << "kepler1007-catalog: unexpected argument '" << arg
                      << "'\n";
            return EXIT_FAILURE;
        }
    }

    if (!valid_snapshot_name(snapshot_name)) {
        std::cerr << "kepler1007-catalog: invalid snapshot name\n";
        return EXIT_FAILURE;
    }

    std::string error;
    int exit_code = EXIT_FAILURE;
    if (command == "acquire") {
        exit_code = cmd_acquire(cache_dir, snapshot_name, error);
    } else if (command == "verify") {
        exit_code = cmd_verify(cache_dir, snapshot_name, error);
    } else if (command == "plan") {
        exit_code = cmd_plan(cache_dir, snapshot_name, manifest_path,
                             rejections_path, error);
    } else if (command == "import") {
        exit_code = cmd_import(cache_dir, snapshot_name, write_authorized,
                               error);
    } else {
        if (command.empty()) {
            print_usage();
        } else {
            std::cerr << "kepler1007-catalog: unknown command '" << command
                      << "'\n";
            print_usage();
        }
        return EXIT_FAILURE;
    }
    if (exit_code != EXIT_SUCCESS && !error.empty()) {
        std::cerr << "kepler1007-catalog " << command << ": " << error
                  << '\n';
    }
    return exit_code;
}
