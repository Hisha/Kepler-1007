// kepler1007-orbit-apply (K1007-010: gated persistence apply vehicle).
//
// TWO strictly separated modes:
//
//   PREVIEW (default; the only default path): pure offline validation. It
//   reads the pinned K1007-004 snapshot (+ its evidence metadata), runs the
//   catalog/generation core (parse -> select -> adapter -> eligibility ->
//   completion), maps the result onto the V004-V008 row shapes and prints
//   the deterministic manifest/batch identities for owner review. ZERO
//   database access, ZERO writes — no connection is ever opened here.
//
//   APPLY (opt-in; owner-gated): requires BOTH the explicit operator flag
//   `--apply` AND `--approved-batch <batch_hash>` (the identity the preview
//   printed). The authorization gate is enforced BEFORE any connection is
//   opened (the engine re-checks it independently). The apply itself runs
//   through the transactional OrbitApplyEngine over a SdkCatalogConnection;
//   configuration comes ONLY from KEPLER_DB_* environment variables (names
//   reported, values never printed — K1007-002/003 pattern). The connected
//   database name is verified before any statement. DDL never occurs here.
//
// Usage:
//   kepler1007-orbit-apply --snapshot <path> --metadata <path>
//   kepler1007-orbit-apply --snapshot <path> --metadata <path> --apply \
//       --approved-batch <batch_hash>
//
// Exit codes: 0 success; 2 usage; 3 input/pin violation; 4 pipeline hard
// failure; 6 apply refused / conflict / failure (nothing partially applied).

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "catalog/csv_parser.hpp"
#include "catalog/importer.hpp"
#include "catalog/sdk_connection.hpp"
#include "catalog/selection.hpp"
#include "catalog/sha256.hpp"
#include "catalog/tap_query.hpp"
#include "db/db_config.hpp"
#include "generation/completion.hpp"
#include "generation/config.hpp"
#include "generation/eligibility.hpp"
#include "generation/observations.hpp"
#include "persistence/apply_engine.hpp"
#include "persistence/persistence.hpp"
#include "preview/preview.hpp"

#include <hisha/database/mariadb/MariaDbProvider.hpp>

namespace {

using namespace kepler;

// Solution-key namespace for the pinned snapshot release (persistence-
// contracts §12.4: "pscomppars:k1007-004:<pl_name>").
constexpr std::string_view kSolutionNamespace = "pscomppars:k1007-004";

// Exit codes (see header).
constexpr int kExitUsage = 2;
constexpr int kExitInput = 3;
constexpr int kExitPipeline = 4;
constexpr int kExitApply = 6;

// Offline copies of migrations/V001__foundation.sql game_constants seed
// values (same pattern as preview.cpp / test_snapshot_generation.cpp);
// never loaded from a database here.
catalog::UnitConstants seeded_unit_constants() {
    catalog::UnitConstants constants;
    constants.solar_mass_kg = 1.98847e30;
    constants.earth_mass_kg = 5.9722e24;
    constants.earth_radius_m = 6.371e6;
    constants.solar_radius_m = 6.957e8;
    constants.solar_luminosity_w = 3.828e26;
    return constants;
}

generation::GenerationConstants seeded_generation_constants() {
    generation::GenerationConstants constants;
    constants.gravitational_constant_m3_kg1_s2 = 6.67430e-11;
    constants.astronomical_unit_m = 1.495978707e11;
    constants.units = seeded_unit_constants();
    return constants;
}

// Reads the whole file; false on any I/O failure.
bool read_file(const std::string& path, std::string& out,
               std::string& error_out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error_out = "cannot open '" + path + "'";
        return false;
    }
    std::stringstream buffer;
    buffer << in.rdbuf();
    if (in.bad()) {
        error_out = "cannot read '" + path + "'";
        return false;
    }
    out = buffer.str();
    return true;
}

// Parses `key=value` lines (the K1007-004 evidence metadata format).
// Returns false when `key` is absent; the value is never logged.
bool metadata_value(const std::string& text, std::string_view key,
                    std::string& out) {
    std::string line_prefix(std::string(key) + "=");
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.compare(0, line_prefix.size(), line_prefix) == 0) {
            out = line.substr(line_prefix.size());
            return true;
        }
    }
    return false;
}

struct Args {
    std::string snapshot_path;
    std::string metadata_path;
    bool apply{false};
    std::string approved_batch;
};

// Returns 0 when parsed; kExitUsage on any violation.
int parse_args(int argc, char** argv, Args& out) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg(argv[i]);
        auto next_value = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "kepler1007-orbit-apply: " << name
                          << " requires a value\n";
                std::exit(kExitUsage);
            }
            return argv[++i];
        };
        if (arg == "--snapshot") {
            out.snapshot_path = next_value("--snapshot");
        } else if (arg == "--metadata") {
            out.metadata_path = next_value("--metadata");
        } else if (arg == "--apply") {
            out.apply = true;
        } else if (arg == "--approved-batch") {
            out.approved_batch = next_value("--approved-batch");
        } else {
            std::cerr << "kepler1007-orbit-apply: unknown option '" << arg
                      << "'\nusage: kepler1007-orbit-apply --snapshot <path> "
                         "--metadata <path> [--apply --approved-batch "
                         "<batch_hash>]\n";
            return kExitUsage;
        }
    }
    if (out.snapshot_path.empty() || out.metadata_path.empty()) {
        std::cerr << "kepler1007-orbit-apply: --snapshot and --metadata are "
                     "both required\n";
        return kExitUsage;
    }
    if (out.apply && out.approved_batch.empty()) {
        std::cerr << "kepler1007-orbit-apply: APPLY REFUSED before any "
                     "database access — --apply requires the explicit "
                     "owner-approved batch identity "
                     "(--approved-batch <batch_hash> from the preview)\n";
        return kExitApply;
    }
    if (!out.apply && !out.approved_batch.empty()) {
        std::cerr << "kepler1007-orbit-apply: --approved-batch only applies "
                     "together with --apply; running preview only\n";
    }
    return 0;
}

// The full offline pipeline: pinned snapshot -> manifest. Every failure is
// reported with its category; nothing touches a database.
int build_preview_manifest(const Args& args,
                           persistence::ApplyManifest& manifest_out) {
    // 1) Snapshot bytes + pinned identity (contract §2.1 pattern).
    std::string text;
    std::string error;
    if (!read_file(args.snapshot_path, text, error)) {
        std::cerr << "kepler1007-orbit-apply: input: " << error << '\n';
        return kExitInput;
    }
    const std::string input_sha256 = catalog::Sha256::hex_of(text);
    if (text.size() != preview::kPinnedSnapshotBytes) {
        std::cerr << "kepler1007-orbit-apply: input: snapshot identity "
                     "mismatch: expected "
                  << preview::kPinnedSnapshotBytes << " bytes, got "
                  << text.size() << " (the pinned K1007-004 artifact is "
                     "required)\n";
        return kExitInput;
    }
    if (input_sha256 != preview::kPinnedSnapshotSha256) {
        std::cerr << "kepler1007-orbit-apply: input: snapshot identity "
                     "mismatch: expected sha256 "
                  << preview::kPinnedSnapshotSha256 << ", got "
                  << input_sha256 << '\n';
        return kExitInput;
    }

    // 2) Evidence metadata: catalog_version (= retrieved_utc, the identity
    //    the K1007-004 importer recorded in catalog_sources) and a
    //    cross-check of the recorded sha256 against the actual bytes.
    std::string metadata_text;
    if (!read_file(args.metadata_path, metadata_text, error)) {
        std::cerr << "kepler1007-orbit-apply: input: " << error << '\n';
        return kExitInput;
    }
    std::string catalog_version;
    std::string metadata_sha256;
    if (!metadata_value(metadata_text, "retrieved_utc", catalog_version) ||
        !metadata_value(metadata_text, "sha256", metadata_sha256)) {
        std::cerr << "kepler1007-orbit-apply: input: metadata file is "
                     "missing retrieved_utc/sha256\n";
        return kExitInput;
    }
    if (metadata_sha256 != input_sha256) {
        std::cerr << "kepler1007-orbit-apply: input: metadata sha256 does "
                     "not match the snapshot file\n";
        return kExitInput;
    }

    // 3) Strict parse + selection (the pinned 73-column contract).
    catalog::Snapshot snapshot;
    if (!catalog::parse_snapshot_csv(text, catalog::kSnapshotColumns(), -1,
                                     snapshot, error)) {
        std::cerr << "kepler1007-orbit-apply: input: snapshot contract "
                     "violation: "
                  << error << '\n';
        return kExitInput;
    }
    const catalog::SelectionResult selection =
        catalog::select_systems(snapshot, preview::kPinnedSelectionTarget);
    if (!selection.ok) {
        std::cerr << "kepler1007-orbit-apply: input: selection failed: "
                  << selection.error << '\n';
        return kExitInput;
    }

    // 4) Offline adapter + pinned config + eligibility + completion.
    generation::GenerationInputs inputs;
    if (!generation::build_generation_inputs(snapshot, selection,
                                             seeded_unit_constants(), inputs,
                                             error)) {
        std::cerr << "kepler1007-orbit-apply: pipeline: input adapter "
                     "failed: "
                  << error << '\n';
        return kExitPipeline;
    }
    generation::GenerationConfig config;
    if (!config.validate(error)) {
        std::cerr << "kepler1007-orbit-apply: pipeline: pinned generation "
                     "config invalid (defect): "
                  << error << '\n';
        return kExitPipeline;
    }
    const generation::EligibilityResult eligibility =
        generation::evaluate_eligibility(inputs.hosts, config);
    const std::vector<generation::OrbitDraft> drafts =
        generation::complete_observed_orbits(inputs, eligibility, config,
                                             seeded_generation_constants(),
                                             preview::kDefaultSeed);

    // 5) Canonical order: subjects must be strictly ascending for the
    //    manifest (the completion core orders by hostname first; the
    //    manifest canonicalizes by subject_key — content is unchanged,
    //    only the vector order is canonicalized).
    std::vector<generation::OrbitDraft> ordered = drafts;
    std::sort(ordered.begin(), ordered.end(),
              [](const generation::OrbitDraft& a,
                 const generation::OrbitDraft& b) {
                  return a.planet < b.planet;
              });

    // 6) Run identity + manifest.
    persistence::RunIdentity run;
    run.generator_key = config.generator_key;
    run.generator_version = config.algorithm_version;
    run.seed = preview::kDefaultSeed;
    run.config_identity = config.config_identity();
    run.snapshot_sha256 = input_sha256;
    run.snapshot_bytes = text.size();
    run.catalog_version = catalog_version;
    run.source_key = std::string(catalog::kSourceKey);
    run.solution_namespace = std::string(kSolutionNamespace);

    if (!persistence::build_manifest(run, ordered, eligibility, manifest_out,
                                     error)
             .ok) {
        std::cerr << "kepler1007-orbit-apply: pipeline: manifest build "
                     "failed: "
                  << error << '\n';
        return kExitPipeline;
    }
    return 0;
}

// Prints the preview report (counts + identities). Pure stdout; no I/O
// side effects.
void print_preview(const persistence::ApplyManifest& manifest) {
    std::size_t p3 = 0;
    std::size_t provenance_rows = 0;
    std::size_t warnings = 0;
    for (const persistence::SolutionBundle& bundle : manifest.bundles) {
        if (bundle.solution.selected_rung == "P3_deferred") {
            ++p3;
        }
        provenance_rows += bundle.provenance.size();
        warnings += bundle.warnings.size();
    }
    std::size_t eligible = 0;
    std::size_t excluded = 0;
    for (const persistence::EligibilityRow& row : manifest.eligibility) {
        if (row.decision == "eligible") {
            ++eligible;
        } else {
            ++excluded;
        }
    }
    std::cout << "kepler1007-orbit-apply: preview (NO DATABASE ACCESSED)\n";
    std::cout << "solutions: " << manifest.bundles.size() << " (P3_deferred: "
              << p3 << ")\n";
    std::cout << "provenance rows: " << provenance_rows << '\n';
    std::cout << "warnings: " << warnings << '\n';
    std::cout << "eligibility rows: " << manifest.eligibility.size()
              << " (eligible: " << eligible << ", excluded: " << excluded
              << ")\n";
    std::cout << "manifest_hash: " << manifest.manifest_hash << '\n';
    std::cout << "batch_hash: " << manifest.batch_hash << '\n';
    std::cout << "apply requires: --apply --approved-batch "
              << manifest.batch_hash << '\n';
}

// Safe SDK error text (no credentials, no request bodies).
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

} // namespace

int main(int argc, char** argv) {
    Args args;
    if (const int usage = parse_args(argc, argv, args); usage != 0) {
        return usage;
    }

    // ── Offline pipeline (both modes; zero database access) ───────────────
    persistence::ApplyManifest manifest;
    if (const int code = build_preview_manifest(args, manifest); code != 0) {
        return code;
    }
    print_preview(manifest);
    if (!args.apply) {
        // Default path: non-mutating by construction — return here.
        return 0;
    }

    // ── Apply mode: environment FIRST (names only, never values) ──────────
    const auto names = db::development_env_names();
    const auto missing = db::missing_required_env(names);
    if (!missing.empty()) {
        std::cerr << "kepler1007-orbit-apply: missing required environment "
                     "variable(s):";
        for (const std::string& name : missing) {
            std::cerr << ' ' << name;
        }
        std::cerr << '\n';
        return kExitApply;
    }
    std::string options_error;
    auto options = db::connection_options_from_env(names, options_error);
    if (!options) {
        std::cerr << "kepler1007-orbit-apply: " << options_error << '\n';
        return kExitApply;
    }

    // ── Standalone connection through the installed MariaDB provider ──────
    db::EnvironmentCredentialSource credentials(names.password);
    auto factory = hisha::database::mariadb::create_factory();
    auto connection_result =
        factory->connect(*options, hisha::database::DatabaseLimits{},
                         credentials);
    if (!connection_result) {
        std::cerr << "kepler1007-orbit-apply: connect failed: "
                  << sdk_error_text(connection_result.error()) << '\n';
        return kExitApply;
    }
    auto connection = std::move(connection_result).value();

    // Verify the connected database identity BEFORE any statement; refuse
    // anything that is not the configured development database.
    catalog::SdkCatalogConnection adapter(*connection);
    std::vector<std::vector<catalog::DbValue>> name_rows;
    std::string verify_error;
    if (!adapter.query("SELECT DATABASE()", {}, name_rows, verify_error) ||
        name_rows.empty() || name_rows[0].empty() ||
        name_rows[0][0].kind != catalog::DbValue::Kind::Text) {
        std::cerr << "kepler1007-orbit-apply: cannot verify connected "
                     "database: "
                  << verify_error << '\n';
        connection->close();
        return kExitApply;
    }
    const std::string connected_name = name_rows[0][0].text;
    if (connected_name != options->database ||
        connected_name != db::kDevelopmentDatabaseName) {
        std::cerr << "kepler1007-orbit-apply: connected database '"
                  << connected_name << "' is not the configured development "
                     "database '"
                  << db::kDevelopmentDatabaseName << "'; refusing to apply\n";
        connection->close();
        return kExitApply;
    }

    // ── Gated transactional apply (the engine re-checks the gate) ─────────
    persistence::OrbitApplyEngine engine(adapter);
    const persistence::ApplyAuthorization authorization{
        /*apply_authorized = */ true, args.approved_batch};
    const persistence::ApplyReport report = engine.apply(manifest,
                                                         authorization);
    connection->close();

    std::cout << "kepler1007-orbit-apply: apply status: "
              << persistence::to_string(report.status) << '\n';
    std::cout << "batch_hash: " << report.batch_hash << '\n';
    std::cout << "ledger entries written: " << report.written << '\n';
    std::cout << "targets skipped (idempotent): " << report.skipped << '\n';
    for (const std::string& conflict : report.conflicts) {
        std::cerr << "conflict: " << conflict << '\n';
    }
    if (!report.error.empty()) {
        std::cerr << "kepler1007-orbit-apply: " << report.error << '\n';
        return kExitApply;
    }
    if (report.status != persistence::ApplyStatus::Committed) {
        return kExitApply;
    }
    std::cout << "batch committed to '" << connected_name << "'\n";
    return 0;
}
