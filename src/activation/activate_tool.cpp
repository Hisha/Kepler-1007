// kepler1007-orbit-activate (K1007-012 Phase 2: gated orbit activation
// vehicle; activation-contract.md §6).
//
// TWO strictly separated modes (apply-tool pattern):
//
//   PREVIEW (default; the only default path): pure offline validation. It
//   reads the owner-approved decisions artifact and the Phase 1 review
//   manifest, runs the full gate cross-checks (contract §2 item 3: manifest
//   file hash pin, recomputed state_hash pin, candidate-by-candidate
//   agreement, generator-triple match) and prints the identities and the
//   approve/defer/reject plan. ZERO database access, ZERO writes — no
//   connection is ever opened here.
//
//   APPLY (opt-in; owner-gated): requires BOTH the explicit operator flag
//   `--apply` AND `--approved-decisions <sha256>` (the decisions-file
//   identity the preview printed; TOCTOU guard — a file changed in between
//   refuses). The gate is enforced BEFORE any connection is opened (the
//   engine re-checks it independently). The activation itself runs through
//   the transactional OrbitActivationEngine over a SdkCatalogConnection;
//   configuration comes ONLY from KEPLER_DB_* environment variables (names
//   reported, values never printed — K1007-002/003 pattern). The connected
//   database name is verified before any engine statement. DDL never occurs
//   here.
//
// Usage:
//   kepler1007-orbit-activate --decisions <path> --review-manifest <path>
//   kepler1007-orbit-activate --decisions <path> --review-manifest <path> \
//       --apply --approved-decisions <sha256>
//
// Exit codes (contract §6): 0 success (committed, idempotent no-op, or
// preview); 2 usage; 3 environment/identity/input failure; 4
// authorization/gate refusal; 5 conflict (rolled back); 6
// statement/transaction failure (rolled back).

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "activation/activation_engine.hpp"
#include "catalog/importer.hpp"
#include "catalog/sdk_connection.hpp"
#include "catalog/sha256.hpp"
#include "db/db_config.hpp"

#include <hisha/database/mariadb/MariaDbProvider.hpp>

namespace {

using namespace kepler;

// Exit codes (see header / contract §6).
constexpr int kExitUsage = 2;
constexpr int kExitInput = 3;
constexpr int kExitGate = 4;
constexpr int kExitConflict = 5;
constexpr int kExitTransaction = 6;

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

struct Args {
    std::string decisions_path;
    std::string review_manifest_path;
    bool apply{false};
    std::string approved_decisions;
};

// Returns 0 when parsed; the exit code otherwise.
int parse_args(int argc, char** argv, Args& out) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg(argv[i]);
        auto next_value = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "kepler1007-orbit-activate: " << name
                          << " requires a value\n";
                std::exit(kExitUsage);
            }
            return argv[++i];
        };
        if (arg == "--decisions") {
            out.decisions_path = next_value("--decisions");
        } else if (arg == "--review-manifest") {
            out.review_manifest_path = next_value("--review-manifest");
        } else if (arg == "--apply") {
            out.apply = true;
        } else if (arg == "--approved-decisions") {
            out.approved_decisions = next_value("--approved-decisions");
        } else {
            std::cerr << "kepler1007-orbit-activate: unknown option '" << arg
                      << "'\nusage: kepler1007-orbit-activate --decisions "
                         "<path> --review-manifest <path> [--apply "
                         "--approved-decisions <sha256>]\n";
            return kExitUsage;
        }
    }
    if (out.decisions_path.empty() || out.review_manifest_path.empty()) {
        std::cerr << "kepler1007-orbit-activate: --decisions and "
                     "--review-manifest are both required\n";
        return kExitUsage;
    }
    if (out.apply && out.approved_decisions.empty()) {
        std::cerr << "kepler1007-orbit-activate: AUTHORIZATION REFUSED "
                     "before any database access — --apply requires the "
                     "explicit owner-approved decisions identity "
                     "(--approved-decisions <sha256> from the preview)\n";
        return kExitGate;
    }
    if (!out.apply && !out.approved_decisions.empty()) {
        std::cerr << "kepler1007-orbit-activate: --approved-decisions only "
                     "applies together with --apply; running preview only\n";
    }
    return 0;
}

// Gate item 3 + the strict parses (contract §2). Returns 0 on success.
int load_and_cross_check(const Args& args, activation::ActivationDecisions& decisions_out,
                         activation::ReviewManifest& manifest_out,
                         std::string& decisions_text_out,
                         std::string& manifest_text_out) {
    std::string error;
    if (!read_file(args.decisions_path, decisions_text_out, error)) {
        std::cerr << "kepler1007-orbit-activate: input: " << error << '\n';
        return kExitInput;
    }
    if (!read_file(args.review_manifest_path, manifest_text_out, error)) {
        std::cerr << "kepler1007-orbit-activate: input: " << error << '\n';
        return kExitInput;
    }
    if (!activation::parse_activation_decisions(decisions_text_out,
                                                decisions_out, error)) {
        std::cerr << "kepler1007-orbit-activate: input: decisions artifact "
                  "violation: "
                  << error << '\n';
        return kExitInput;
    }
    if (!activation::parse_review_manifest(manifest_text_out, manifest_out,
                                           error)) {
        std::cerr << "kepler1007-orbit-activate: input: review manifest "
                  "violation: "
                  << error << '\n';
        return kExitInput;
    }
    // Gate item 3(a): the manifest FILE must hash to the identity pinned in
    // the decisions artifact (stale/wrong-file refusal).
    const std::string manifest_sha = catalog::Sha256::hex_of(manifest_text_out);
    if (manifest_sha != decisions_out.review_manifest_sha256) {
        std::cerr << "kepler1007-orbit-activate: gate: stale review manifest "
                  "- file sha256 "
                  << manifest_sha << " does not match the identity pinned in "
                     "the decisions artifact ("
                  << decisions_out.review_manifest_sha256 << ")\n";
        return kExitInput;
    }
    // Gate items 3(b)+(c): state-hash pins and candidate agreement (the
    // engine's cross-check covers the recomputation, both pins, the
    // generator triple and the two-way candidate agreement).
    if (!activation::cross_check_decisions_manifest(decisions_out,
                                                    manifest_out, error)) {
        std::cerr << "kepler1007-orbit-activate: gate: " << error << '\n';
        return kExitInput;
    }
    return 0;
}

// Prints the preview report (identities + plan). Pure stdout.
void print_preview(const Args& args,
                   const activation::ActivationDecisions& decisions,
                   const activation::ReviewManifest& manifest,
                   std::string_view decisions_text,
                   std::string_view manifest_text) {
    std::cout << "kepler1007-orbit-activate: preview (NO DATABASE ACCESSED)\n";
    std::cout << "decisions file: " << args.decisions_path << '\n';
    std::cout << "decisions sha256 (manifest_hash): "
              << catalog::Sha256::hex_of(std::string(decisions_text)) << '\n';
    std::cout << "decisions status: " << decisions.status << '\n';
    if (decisions.status != "APPROVED") {
        std::cout << "NOTE: decisions status is not APPROVED — activation "
                     "would be refused; review the artifact first\n";
    }
    std::cout << "review manifest: " << args.review_manifest_path << '\n';
    std::cout << "review manifest sha256: "
              << catalog::Sha256::hex_of(std::string(manifest_text))
              << " (pinned, verified)\n";
    std::cout << "review manifest state_hash pin: "
              << decisions.review_manifest_state_hash << '\n';
    std::cout << "review manifest state_hash recomputed: "
              << activation::compute_manifest_state_hash(manifest) << '\n';
    std::cout << "batch_hash (apply identity): "
              << activation::activation_batch_hash(decisions_text) << '\n';
    std::cout << "candidates: " << decisions.candidates.size()
              << " (approve: " << decisions.count_approve << ", defer: "
              << decisions.count_defer << ", reject: " << decisions.count_reject
              << ")\n";
    for (const activation::ActivationCandidate& candidate :
         decisions.candidates) {
        if (candidate.decision != "approve") {
            std::string codes;
            for (std::size_t i = 0; i < candidate.reason_codes.size(); ++i) {
                if (i != 0) {
                    codes += ',';
                }
                codes += candidate.reason_codes[i];
            }
            std::cout << "  " << candidate.decision << ": "
                      << candidate.subject_key << " [" << codes << "] "
                      << candidate.decision_note << '\n';
        }
    }
    std::cout << "activation requires: --apply --approved-decisions "
              << catalog::Sha256::hex_of(std::string(decisions_text)) << '\n';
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

    // ── Offline gate cross-checks (both modes; zero database access) ──────
    activation::ActivationDecisions decisions;
    activation::ReviewManifest manifest;
    std::string decisions_text;
    std::string manifest_text;
    if (const int code = load_and_cross_check(args, decisions, manifest,
                                              decisions_text, manifest_text);
        code != 0) {
        return code;
    }
    print_preview(args, decisions, manifest, decisions_text, manifest_text);
    if (!args.apply) {
        // Default path: non-mutating by construction — return here.
        return 0;
    }

    // Fail-fast TOCTOU guard (contract §2 item 2; the engine re-checks it
    // independently): the operator-supplied identity must match the
    // decisions bytes this process actually read.
    const std::string decisions_sha = catalog::Sha256::hex_of(decisions_text);
    if (args.approved_decisions != decisions_sha) {
        std::cerr << "kepler1007-orbit-activate: AUTHORIZATION REFUSED before "
                     "any database access — --approved-decisions "
                  << args.approved_decisions
                  << " does not match the decisions file sha256 "
                  << decisions_sha
                  << " (the file changed since the identity was recorded)\n";
        return kExitGate;
    }

    // ── Apply mode: environment FIRST (names only, never values) ──────────
    const auto names = db::development_env_names();
    const auto missing = db::missing_required_env(names);
    if (!missing.empty()) {
        std::cerr << "kepler1007-orbit-activate: missing required environment "
                     "variable(s):";
        for (const std::string& name : missing) {
            std::cerr << ' ' << name;
        }
        std::cerr << '\n';
        return kExitInput;
    }
    std::string options_error;
    auto options = db::connection_options_from_env(names, options_error);
    if (!options) {
        std::cerr << "kepler1007-orbit-activate: " << options_error << '\n';
        return kExitInput;
    }

    // ── Standalone connection through the installed MariaDB provider ──────
    db::EnvironmentCredentialSource credentials(names.password);
    auto factory = hisha::database::mariadb::create_factory();
    auto connection_result =
        factory->connect(*options, hisha::database::DatabaseLimits{},
                         credentials);
    if (!connection_result) {
        std::cerr << "kepler1007-orbit-activate: connect failed: "
                  << sdk_error_text(connection_result.error()) << '\n';
        return kExitInput;
    }
    auto connection = std::move(connection_result).value();

    // Gate item 4: verify the connected database identity BEFORE any engine
    // statement; refuse anything that is not the configured development
    // database.
    catalog::SdkCatalogConnection adapter(*connection);
    std::vector<std::vector<catalog::DbValue>> name_rows;
    std::string verify_error;
    if (!adapter.query("SELECT DATABASE()", {}, name_rows, verify_error) ||
        name_rows.empty() || name_rows[0].empty() ||
        name_rows[0][0].kind != catalog::DbValue::Kind::Text) {
        std::cerr << "kepler1007-orbit-activate: cannot verify connected "
                     "database: "
                  << verify_error << '\n';
        connection->close();
        return kExitInput;
    }
    const std::string connected_name = name_rows[0][0].text;
    if (connected_name != options->database ||
        connected_name != db::kDevelopmentDatabaseName) {
        std::cerr << "kepler1007-orbit-activate: connected database '"
                  << connected_name << "' is not the configured development "
                     "database '"
                  << db::kDevelopmentDatabaseName << "'; refusing to activate\n";
        connection->close();
        return kExitInput;
    }

    // ── Gated transactional activation (the engine re-checks the gate) ────
    activation::OrbitActivationEngine engine(adapter);
    const activation::ActivationAuthorization authorization{
        /*apply_authorized = */ true, args.approved_decisions};
    const activation::ActivationReport report =
        engine.activate(decisions, decisions_text, authorization);
    connection->close();

    std::cout << "kepler1007-orbit-activate: activation status: "
              << activation::to_string(report.status) << '\n';
    std::cout << "batch_hash: " << report.batch_hash << '\n';
    std::cout << "orbits activated: " << report.activated << '\n';
    std::cout << "already applied (skipped): " << report.already_applied
              << '\n';
    std::cout << "deferred (no DB change): " << report.deferred << '\n';
    std::cout << "rejected (no DB change): " << report.rejected << '\n';
    std::cout << "ledger entries written: " << report.ledger_entries_written
              << '\n';
    for (const std::string& conflict : report.conflicts) {
        std::cerr << "conflict: " << conflict << '\n';
    }
    if (!report.error.empty()) {
        std::cerr << "kepler1007-orbit-activate: " << report.error << '\n';
    }
    switch (report.status) {
    case activation::ActivationStatus::Committed:
        std::cout << "batch committed to '" << connected_name << "'\n";
        return 0;
    case activation::ActivationStatus::AuthorizationRefused:
        return kExitGate;
    case activation::ActivationStatus::Conflict:
        return kExitConflict;
    case activation::ActivationStatus::Failed:
        return kExitTransaction;
    }
    return kExitTransaction;
}