// kepler1007-moon-apply (K1007-013 Phase 2: gated moon-population apply
// vehicle; REQ-013-005).
//
// TWO strictly separated modes:
//
//   VERIFY (default; the only default path): read-only real-DB validation.
//   It connects to the authorized local development database, verifies the
//   target guard (connected database == `kepler1007`, configured host ==
//   the authorized local host, V009 applied, seeded physical constants at
//   their pinned values), extracts the current planet-input state, runs
//   the production pure moon core, and prints the deterministic run
//   identity, per-decision counts and the batch hash for owner review.
//   ZERO writes: no INSERT/UPDATE/DELETE statement is ever issued here.
//
//   APPLY (opt-in; owner-gated): requires BOTH the explicit operator flag
//   `--apply` AND `--approved-batch <batch_hash>` (the identity the verify
//   mode printed). The authorization gate is re-checked inside the
//   transactional MoonApplyEngine BEFORE any statement (K1007-010/012
//   pattern). The apply runs through HishaFramework-backed persistence
//   (catalog::SdkCatalogConnection over the installed MariaDB provider);
//   configuration comes ONLY from KEPLER_DB_* environment variables (names
//   reported, values never printed — K1007-002/003 pattern). The engine is
//   INSERT-only against the moon write surface, runs in ONE transaction,
//   refuses conflicts (never overwrites existing rows), and rolls back to
//   zero partial state on any failure.
//
// The offline, database-free preview remains kepler1007-moon-preview
// (Phase 1); this tool is the database vehicle.
//
// Exit codes (observed, documented):
//   0  verify completed, or apply committed
//   2  usage error (bad/missing arguments; --apply without --approved-batch)
//   3  environment/connection/target-guard failure (names reported, never
//      values)
//   4  pipeline failure (extraction/generation), authorization refusal,
//      conflict, or apply failure (no commit)

#include <hisha/database/mariadb/MariaDbProvider.hpp>

#include <cstdint>
#include <cstdlib>
#include <format>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "catalog/sdk_connection.hpp"
#include "db/db_config.hpp"
#include "moons/moon_apply_engine.hpp"
#include "moons/moon_plan.hpp"

using namespace kepler; // catalog::/db::/moons:: shorthand (apply_tool.cpp pattern)

namespace {

constexpr int kExitUsage = 2;
constexpr int kExitEnvironment = 3;
constexpr int kExitPipeline = 4;

// V009 must be applied before this tool can run (schema-and-identity-
// contract.md §5); the migration runner verifies the pinned checksum.
constexpr std::uint32_t kRequiredMigrationVersion = 9;

// The authorized local database host (REQ-013-005 target guard). Compared,
// never printed.
constexpr std::string_view kAuthorizedHost = "127.0.0.1";

struct Args {
    bool apply = false;
    std::string approved_batch;
};

int parse_args(int argc, char** argv, Args& out) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto next_value = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "kepler1007-moon-apply: " << name
                          << " requires a value\n";
                std::exit(kExitUsage);
            }
            return argv[++i];
        };
        if (arg == "--apply") {
            out.apply = true;
        } else if (arg == "--approved-batch") {
            out.approved_batch = next_value("--approved-batch");
        } else {
            std::cerr << "kepler1007-moon-apply: unknown argument '" << arg
                      << "'\n";
            std::exit(kExitUsage);
        }
    }
    if (out.apply && out.approved_batch.empty()) {
        std::cerr << "kepler1007-moon-apply: --apply requires "
                     "--approved-batch <batch_hash>\n";
        return kExitUsage;
    }
    return 0;
}

// Safe SDK error text (no credentials, no request bodies — K1007-010
// apply_tool.cpp pattern).
std::string sdk_error_text(const hisha::database::Error& error) {
    std::string text;
    text += "code=";
    text += std::to_string(static_cast<int>(error.code));
    text += " operation=";
    text += error.operation;
    if (!error.safe_message.empty()) {
        text += " message=";
        text += error.safe_message;
    }
    return text;
}

std::optional<std::int64_t> cell_int(const catalog::DbValue& value) {
    if (value.kind == catalog::DbValue::Kind::Integer) {
        return value.integer;
    }
    return std::nullopt;
}

std::optional<std::string> cell_text(const catalog::DbValue& value) {
    if (value.kind == catalog::DbValue::Kind::Text) {
        return value.text;
    }
    return std::nullopt;
}

} // namespace

int main(int argc, char** argv) {
    Args args;
    if (const int usage = parse_args(argc, argv, args); usage != 0) {
        return usage;
    }

    // ── Environment FIRST (names only, never values) ────────────────────
    const auto names = db::development_env_names();
    const auto missing = db::missing_required_env(names);
    if (!missing.empty()) {
        std::cerr << "kepler1007-moon-apply: missing required environment "
                     "variable(s):";
        for (const std::string& name : missing) {
            std::cerr << ' ' << name;
        }
        std::cerr << '\n';
        return kExitEnvironment;
    }
    // Target guard (part 1): the configured host must be the authorized
    // local host (schema-and-identity-contract.md §4). The value is
    // compared, never printed.
    const std::string configured_host = db::env_value_or_empty(names, names.host);
    if (configured_host != kAuthorizedHost) {
        std::cerr << "kepler1007-moon-apply: the configured database host "
                  << "(" << names.host
                  << ") is not the authorized local host; refusing\n";
        return kExitEnvironment;
    }
    std::string options_error;
    auto options = db::connection_options_from_env(names, options_error);
    if (!options) {
        std::cerr << "kepler1007-moon-apply: " << options_error << '\n';
        return kExitEnvironment;
    }

    // ── Standalone connection through the installed MariaDB provider ────
    db::EnvironmentCredentialSource credentials(names.password);
    auto factory = hisha::database::mariadb::create_factory();
    auto connection_result =
        factory->connect(*options, hisha::database::DatabaseLimits{},
                         credentials);
    if (!connection_result) {
        std::cerr << "kepler1007-moon-apply: connect failed: "
                  << sdk_error_text(connection_result.error()) << '\n';
        return kExitEnvironment;
    }
    auto connection = std::move(connection_result).value();
    catalog::SdkCatalogConnection adapter(*connection);

    std::vector<std::vector<catalog::DbValue>> rows;
    std::string error;

    // ── Target guard (part 2): connected database identity ──────────────
    rows.clear();
    if (!adapter.query("SELECT DATABASE()", {}, rows, error) ||
        rows.empty() || rows[0].empty() ||
        rows[0][0].kind != catalog::DbValue::Kind::Text) {
        std::cerr << "kepler1007-moon-apply: cannot verify connected "
                     "database: "
                  << error << '\n';
        connection->close();
        return kExitEnvironment;
    }
    const std::string connected_name = rows[0][0].text;
    if (connected_name != options->database ||
        connected_name != db::kDevelopmentDatabaseName) {
        std::cerr << "kepler1007-moon-apply: connected database '"
                  << connected_name << "' is not the configured development "
                     "database '"
                  << db::kDevelopmentDatabaseName << "'; refusing\n";
        connection->close();
        return kExitEnvironment;
    }

    // ── Schema guard: V009 must be applied ──────────────────────────────
    rows.clear();
    if (!adapter.query("SELECT version FROM schema_migrations WHERE version "
                       "= ?",
                       {catalog::DbParam::make_integer(
                           static_cast<std::int64_t>(
                               kRequiredMigrationVersion))},
                       rows, error) ||
        rows.empty()) {
        std::cerr << "kepler1007-moon-apply: migration V"
                  << kRequiredMigrationVersion
                  << " (moon_population) is not applied to '" << connected_name
                  << "'; run kepler1007-schema-migrate first\n";
        connection->close();
        return kExitEnvironment;
    }

    // ── Physical constants: the DB values must equal the pinned V001-seeded
    //    values (identical to the offline preview's constants; any drift
    //    changes the run identity and is refused). ───────────────────────
    constexpr double kSeededGravitationalConstant = 6.67430e-11;
    constexpr double kSeededEarthMassKg = 5.9722e24;
    rows.clear();
    if (!adapter.query(
            "SELECT constant_key, value FROM game_constants WHERE "
            "constant_key IN ('gravitational_constant', 'earth_mass_kg')",
            {}, rows, error)) {
        std::cerr << "kepler1007-moon-apply: constant lookup failed: "
                  << error << '\n';
        connection->close();
        return kExitPipeline;
    }
    std::map<std::string, double> constants;
    for (const auto& row : rows) {
        const auto key = row.size() >= 2 ? cell_text(row[0]) : std::nullopt;
        if (key && row.size() >= 2 &&
            row[1].kind == catalog::DbValue::Kind::Double) {
            constants[*key] = row[1].number;
        }
    }
    const auto gravity_it = constants.find("gravitational_constant");
    const auto earth_mass_it = constants.find("earth_mass_kg");
    if (gravity_it == constants.end() || earth_mass_it == constants.end()) {
        std::cerr << "kepler1007-moon-apply: required physical constants are "
                     "missing from game_constants\n";
        connection->close();
        return kExitPipeline;
    }
    if (gravity_it->second != kSeededGravitationalConstant ||
        earth_mass_it->second != kSeededEarthMassKg) {
        std::cerr << "kepler1007-moon-apply: game_constants values differ "
                     "from the pinned V001-seeded constants; refusing (run "
                     "identity would diverge from the offline preview)\n";
        connection->close();
        return kExitPipeline;
    }

    // ── Planet-input extraction (SELECT-only; the retained Phase 1 query) ─
    rows.clear();
    if (!adapter.query(
            "SELECT s.internal_designation, p.local_designation, "
            "IF(o.body_id IS NOT NULL, 1, 0), IF(p.mass_kg IS NOT NULL, 1, "
            "0), p.mass_kg, IF(p.radius_m IS NOT NULL, 1, 0), p.radius_m, "
            "IF(par.mass_kg IS NOT NULL, 1, 0), par.mass_kg, "
            "IF(par.type_key = 'star', 1, 0), o.semi_major_axis_m, "
            "o.eccentricity, o.mu_m3_s2, o.epoch_game_us FROM celestial_"
            "bodies p JOIN systems s ON s.system_id = p.system_id LEFT JOIN "
            "orbits o ON o.body_id = p.body_id LEFT JOIN celestial_bodies "
            "par ON par.body_id = o.parent_body_id WHERE p.type_key = "
            "'planet' ORDER BY s.internal_designation, p.local_designation",
            {}, rows, error)) {
        std::cerr << "kepler1007-moon-apply: planet extraction failed: "
                  << error << '\n';
        connection->close();
        return kExitPipeline;
    }
    std::vector<moons::MoonPlanetInput> planets;
    planets.reserve(rows.size());
    for (std::size_t r = 0; r < rows.size(); ++r) {
        const auto& row = rows[r];
        if (row.size() != 14) {
            std::cerr << "kepler1007-moon-apply: extraction row " << r
                      << " has " << row.size() << " cells (expected 14)\n";
            connection->close();
            return kExitPipeline;
        }
        moons::MoonPlanetInput in;
        const auto system = cell_text(row[0]);
        const auto planet = cell_text(row[1]);
        const auto has_orbit = cell_int(row[2]);
        const auto has_mass = cell_int(row[3]);
        const auto has_radius = cell_int(row[5]);
        const auto has_host = cell_int(row[7]);
        const auto is_star = cell_int(row[9]);
        if (!system || !planet || !has_orbit || !has_mass || !has_radius ||
            !has_host || !is_star) {
            std::cerr << "kepler1007-moon-apply: extraction row " << r
                      << " contains unusable cells\n";
            connection->close();
            return kExitPipeline;
        }
        in.system_designation = *system;
        in.planet_designation = *planet;
        in.has_active_orbit = *has_orbit != 0;
        in.has_planet_mass = *has_mass != 0;
        in.has_planet_radius = *has_radius != 0;
        in.has_host_mass = *has_host != 0;
        in.parent_is_single_star = *is_star != 0;
        const auto take_double = [&](std::size_t index, double& field) {
            if (row[index].kind == catalog::DbValue::Kind::Double) {
                field = row[index].number;
            }
        };
        const auto take_int = [&](std::size_t index, std::int64_t& field) {
            if (const auto value = cell_int(row[index])) {
                field = *value;
            }
        };
        take_double(4, in.planet_mass_kg);
        take_double(6, in.planet_radius_m);
        take_double(8, in.host_mass_kg);
        take_double(10, in.semi_major_axis_m);
        take_double(11, in.eccentricity);
        take_double(12, in.mu_m3_s2);
        take_int(13, in.epoch_game_us);
        planets.push_back(std::move(in));
    }
    if (planets.empty()) {
        std::cerr << "kepler1007-moon-apply: no planets found in '"
                  << connected_name << "'\n";
        connection->close();
        return kExitPipeline;
    }

    // ── Run the production pure core (pinned default config) ────────────
    moons::MoonConfig config; // the pinned K1007-013 default config
    if (!config.validate(error)) {
        std::cerr << "kepler1007-moon-apply: pinned moon config invalid "
                     "(defect): "
                  << error << '\n';
        connection->close();
        return kExitPipeline;
    }
    moons::MoonConstants moon_constants;
    moon_constants.gravitational_constant_m3_kg1_s2 =
        kSeededGravitationalConstant;
    moon_constants.earth_mass_kg = kSeededEarthMassKg;
    moons::MoonPopulationResult result;
    if (!moons::generate_moon_population(planets, config, moon_constants,
                                         result, error)) {
        std::cerr << "kepler1007-moon-apply: generation failed: " << error
                  << '\n';
        connection->close();
        return kExitPipeline;
    }

    // ── Baseline state (read-only counts for the review report) ─────────
    std::size_t moon_bodies = 0;
    std::size_t entry_count = 0;
    std::size_t outcome_count = 0;
    rows.clear();
    if (adapter.query("SELECT COUNT(*) FROM celestial_bodies WHERE type_key "
                      "= 'moon'",
                      {}, rows, error)) {
        if (!rows.empty() && !rows[0].empty()) {
            if (const auto count = cell_int(rows[0][0])) {
                moon_bodies = static_cast<std::size_t>(*count);
            }
        }
    }
    rows.clear();
    if (adapter.query("SELECT COUNT(*) FROM moon_population_entries", {},
                      rows, error) &&
        !rows.empty() && !rows[0].empty()) {
        if (const auto count = cell_int(rows[0][0])) {
            entry_count = static_cast<std::size_t>(*count);
        }
    }
    rows.clear();
    if (adapter.query("SELECT COUNT(*) FROM moon_population_outcomes", {},
                      rows, error) &&
        !rows.empty() && !rows[0].empty()) {
        if (const auto count = cell_int(rows[0][0])) {
            outcome_count = static_cast<std::size_t>(*count);
        }
    }

    // ── Verify report ────────────────────────────────────────────────────
    std::size_t generated = 0;
    std::size_t zero = 0;
    std::size_t skipped = 0;
    std::size_t total_moons = 0;
    std::map<std::string, std::size_t> skip_reasons;
    for (const auto& outcome : result.outcomes) {
        switch (outcome.decision) {
        case moons::MoonOutcomeDecision::MoonsGenerated:
            ++generated;
            break;
        case moons::MoonOutcomeDecision::ZeroMoons:
            ++zero;
            break;
        case moons::MoonOutcomeDecision::Skipped:
            ++skipped;
            ++skip_reasons[outcome.reason_code];
            break;
        }
        total_moons += outcome.moons.size();
    }
    std::cout << "kepler1007-moon-apply: "
              << (args.apply ? "APPLY mode (gated)" : "VERIFY mode (read-only)")
              << " on '" << connected_name << "'\n";
    std::cout << "  generator_key=" << config.generator_key
              << " algorithm_version=" << config.algorithm_version
              << " policy_version=" << config.policy_version << '\n';
    std::cout << "  seed=" << result.seed << " config_identity="
              << result.config_identity << '\n';
    std::cout << "  planets=" << planets.size()
              << " outcomes=" << result.outcomes.size() << '\n';
    std::cout << "  decisions: moons_generated=" << generated
              << " zero_moons=" << zero << " skipped=" << skipped << '\n';
    std::cout << "  total_moons=" << total_moons << '\n';
    for (const auto& [reason, count] : skip_reasons) {
        std::cout << "    skip " << reason << ": " << count << '\n';
    }
    std::cout << "  database baseline: moon bodies=" << moon_bodies
              << " entries=" << entry_count << " outcomes=" << outcome_count
              << '\n';
    std::cout << "  batch_hash=" << result.batch_hash << '\n';

    if (!args.apply) {
        // Default path: non-mutating by construction — zero write
        // statements were issued.
        std::cout << "verify complete; NO WRITES performed\n";
        connection->close();
        return 0;
    }

    // ── Apply gate (the engine re-checks this independently) ────────────
    if (args.approved_batch != result.batch_hash) {
        std::cerr << "kepler1007-moon-apply: --approved-batch does not match "
                     "the batch computed from the current database state "
                     "(approved="
                  << args.approved_batch << ", computed=" << result.batch_hash
                  << "); refusing\n";
        connection->close();
        return kExitPipeline;
    }

    moons::MoonApplyRequest request;
    request.config = config;
    request.result = std::move(result);
    request.approved_batch_hash = args.approved_batch;
    moons::MoonApplyEngine engine(adapter);
    const moons::MoonApplyReport report = engine.apply(request);
    connection->close();

    std::cout << "kepler1007-moon-apply: apply status: "
              << moons::to_string(report.status) << '\n';
    std::cout << "  run_id=" << report.run_id << '\n';
    std::cout << "  bodies written=" << report.bodies_written
              << " orbits=" << report.orbits_written
              << " provenance=" << report.provenance_written << '\n';
    std::cout << "  entries written=" << report.entries_written
              << " outcomes written=" << report.outcomes_written
              << " warnings written=" << report.warnings_written << '\n';
    std::cout << "  idempotent skips: moons=" << report.moons_skipped
              << " outcomes=" << report.outcomes_skipped << '\n';
    for (const std::string& conflict : report.conflicts) {
        std::cerr << "conflict: " << conflict << '\n';
    }
    if (!report.error.empty()) {
        std::cerr << "kepler1007-moon-apply: " << report.error << '\n';
        return kExitPipeline;
    }
    if (report.status != moons::MoonApplyReport::Status::Committed) {
        return kExitPipeline;
    }
    std::cout << "batch committed to '" << connected_name << "'\n";
    return 0;
}
