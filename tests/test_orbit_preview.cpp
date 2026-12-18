// Kepler-1007 read-only orbital preview ACCEPTANCE test (K1007-008 Phase 3).
//
// CTest name: kepler_orbit_preview_acceptance (registered through the CMake
// script tests/orbit_preview_acceptance.cmake, which verifies the compressed
// artifact pin, decompresses the COMMITTED K1007-004 artifact into the build
// tree, verifies the uncompressed pin, and then runs this binary with the
// decompressed CSV + a work directory — offline, read-only, deterministic).
//
// The binary drives the kepler1007-orbit-preview CLI as a subprocess
// (same pattern as kepler_server_negative_startup) and asserts BOTH the
// process exit status and the stdout/stderr diagnostics for every case of
// the normative contract (assignments/K1007-008/preview-contract.md §9):
//
//   1. negative exit codes + stderr diagnostics (usage/input/output);
//   2. --help exit 0 with usage;
//   3. summary counts on the real snapshot (101/99/2, 213/213/0/0, 21 μ
//      mismatches with Kepler-1007 b rel-diff 0.2482…, 2 exclusions with
//      both host names, 1 low_quality_tperi, normalization_guard = 0);
//   4. JSON schema keys + types + normative ordering (§4.3);
//   5. determinism: two runs, different CWD + output paths ⇒ byte-identical;
//   6. output safety: overwrite refusal/--force, directory, missing parent,
//      input-identical, failed run leaves no output file (§7);
//   7. golden cases (Kepler-1007 b, 11 Com b, 14 And b, 1RXS b, HIP 41378,
//      55 Cnc B, both exclusions) + μ cross-check values pinned against the
//      core's flag strings for all 21 mismatched planets (§4.4);
//   8. time round-trip bjd_to_epoch_game_us / epoch_game_us_to_bjd
//      (in-process, exact integer cases);
//   9. shuffled-input order: fixture rows reversed ⇒ identical JSON apart
//      from the input-identity fields (the rows genuinely change the input
//      bytes, hence input_sha256; everything the pipeline canonicalizes is
//      byte-identical — see the test body for the exact comparison);
//  10. all checks use the record_check harness (no assert): every check is
//      active in Debug AND Release.
//
// No database, no network, no environment dependency. Usage:
//   <binary> <snapshot.csv> <work-dir>

#include <sys/wait.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "catalog/csv_parser.hpp"
#include "catalog/selection.hpp"
#include "catalog/sha256.hpp"
#include "catalog/tap_query.hpp"
#include "generation/completion.hpp"
#include "generation/config.hpp"
#include "generation/eligibility.hpp"
#include "generation/observations.hpp"
#include "generation/orbital_math.hpp"
#include "preview/preview.hpp"

using namespace kepler;

// ── Check harness (same pattern as the other validation tests; no assert —
// every check stays active in Release) ──────────────────────────────────────

int g_checks = 0;
int g_failures = 0;

void record_check(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::cerr << "FAILED: " << what << '\n';
    }
}

#define CHECK(cond) record_check(static_cast<bool>(cond), #cond)
#define CHECK_MSG(cond, msg) record_check(static_cast<bool>(cond), msg)

// ── Pinned identities (K1007-004 committed artifact; preview-contract §2.1) ─

constexpr std::uint64_t kExpectedCsvBytes = 15296268ULL;
constexpr const char* kExpectedCsvSha256 =
    "0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c";
constexpr long long kExpectedDataRows = 6477;
constexpr std::uint64_t kPinnedSeed = 20261215;
constexpr const char* kPinnedConfigIdentity =
    "e4e317299d67688268d4892122486fe00fa24d1d6cdd4475ac308588efecc7f9";

// Pinned summary figures measured from the committed artifact bytes
// (assignments/K1007-008/evidence/verification.md).
constexpr std::size_t kSelected = 101;
constexpr std::size_t kRejections = 218;
constexpr std::size_t kHostsEligible = 99;
constexpr std::size_t kHostsExcluded = 2;
constexpr std::size_t kDrafts = 213;
constexpr std::size_t kMuMismatchFlags = 21;
constexpr std::size_t kLowQualityFlags = 1;
constexpr std::size_t kPinnedSelectionTarget = 101;

const std::set<std::string> kExcludedHostnames = {
    "2MASS J11011926-7732383", "2MASS J16262785-2625152"};

// The 8 host classes of the positive fixture (preview-contract §9): every
// row of these classes is extracted from the REAL snapshot by this binary.
const std::set<std::string> kFixtureClasses = {
    "Kepler-1007",
    "11 Com",
    "55 Cnc B",
    "HIP 41378",
    "14 And",
    "1RXS J160929.1-210524",
    "2MASS J11011926-7732383",
    "2MASS J16262785-2625152",
};

// Golden values (preview-contract §9; reference-frame-and-epoch.md §6).
constexpr const char* kK1007bMuFlag =
    "mu_crosscheck_mismatch: relative difference 0.2482352921056694 "
    "exceeds tolerance 0.1 (values preserved)";
constexpr const char* kK1007bMuRelDiff = "0.2482352921056694";
constexpr const char* k11ComBM0 = "6.170601157245557";

// ── Seeded constants (offline copies of migrations/V001__foundation.sql
// seed values — same pattern as tests/test_snapshot_generation.cpp) ────────

catalog::UnitConstants seeded_unit_constants() {
    catalog::UnitConstants constants;
    constants.solar_mass_kg = 1.98847e30;
    constants.earth_mass_kg = 5.9722e24;
    constants.earth_radius_m = 6.371e6;
    constants.solar_radius_m = 6.957e8;
    constants.solar_luminosity_w = 3.828e26;
    return constants;
}

generation::GenerationConstants seeded_constants() {
    generation::GenerationConstants constants;
    constants.gravitational_constant_m3_kg1_s2 = 6.67430e-11;
    constants.astronomical_unit_m = 1.495978707e11;
    constants.units = seeded_unit_constants();
    return constants;
}

generation::GenerationConfig default_config() {
    generation::GenerationConfig config;
    std::string error;
    if (!config.validate(error)) {
        std::cerr << "FAILED: default config invalid: " << error << '\n';
        ++g_failures;
    }
    return config;
}

// ── Subprocess runner (pattern: test_server_negative_startup.cpp) ─────────

struct RunResult {
    int exit_status{-1};
    std::string out; // stdout
    std::string err; // stderr
};

std::string read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::string();
    }
    std::stringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

bool file_exists(const std::filesystem::path& path) {
    std::error_code ec;
    return std::filesystem::exists(path, ec);
}

// Runs the preview CLI with the given arguments (cwd), capturing stdout and
// stderr separately. Every argument is a fixed literal controlled by this
// test (no user input); double quotes protect against embedded spaces.
RunResult run_cli(const std::vector<std::string>& arguments,
                  const std::filesystem::path& cwd,
                  const std::filesystem::path& out_file,
                  const std::filesystem::path& err_file) {
    std::string command = "cd \"" + cwd.string() + "\" && \"" +
                          std::string(KEPLER_ORBIT_PREVIEW_BINARY) + "\"";
    for (const std::string& argument : arguments) {
        command += " \"" + argument + "\"";
    }
    command += " >\"" + out_file.string() + "\" 2>\"" + err_file.string() +
               "\"";
    RunResult result;
    const int status = std::system(command.c_str());
    if (status != -1 && WIFEXITED(status)) {
        result.exit_status = WEXITSTATUS(status);
    }
    result.out = read_file(out_file);
    result.err = read_file(err_file);
    return result;
}

void expect_status(const RunResult& result, int expected,
                   const std::string& what) {
    record_check(result.exit_status == expected,
                 what + " (exit status " + std::to_string(result.exit_status) +
                     ", expected " + std::to_string(expected) + "; stderr: " +
                     result.err + ")");
}

void expect_needle(const std::string& haystack, const std::string& needle,
                   const std::string& what) {
    record_check(haystack.find(needle) != std::string::npos,
                 what + " (missing '" + needle + "'; got: " + haystack + ")");
}

// ── JSON inspection helpers (the renderer's output shape is normative, so
// targeted substring scans are exact and deterministic) ────────────────────

std::size_t find_from(const std::string& hay, const std::string& needle,
                      std::size_t from) {
    return hay.find(needle, from);
}

// Reads the raw token after `key:` (a JSON number/bool/null literal) up to
// the next ',' '}' or ']'.
std::string token_after(const std::string& hay, std::size_t pos,
                        const std::string& key) {
    const std::string at = "\"" + key + "\":";
    const std::size_t start = hay.find(at, pos);
    if (start == std::string::npos) {
        return std::string("<missing " + key + ">");
    }
    std::size_t i = start + at.size();
    std::string token;
    while (i < hay.size() && hay[i] != ',' && hay[i] != '}' &&
           hay[i] != ']') {
        token.push_back(hay[i++]);
    }
    return token;
}

// Reads the string value after `"key":"` (no escapes expected in the scanned
// values; catalog identifiers are ASCII and quotes are escaped by the
// renderer, which this scan treats as part of the value — only used for
// needles without embedded quotes).
std::string string_after(const std::string& hay, std::size_t pos,
                         const std::string& key) {
    const std::string at = "\"" + key + "\":\"";
    const std::size_t start = hay.find(at, pos);
    if (start == std::string::npos) {
        return std::string("<missing " + key + ">");
    }
    const std::size_t i = start + at.size();
    const std::size_t end = hay.find('"', i);
    return hay.substr(i, end - i);
}

// Counts non-overlapping occurrences of needle in hay.
std::size_t count_occurrences(const std::string& hay,
                              const std::string& needle) {
    std::size_t count = 0;
    std::size_t pos = 0;
    while (true) {
        const std::size_t at = hay.find(needle, pos);
        if (at == std::string::npos) {
            break;
        }
        ++count;
        pos = at + needle.size();
    }
    return count;
}

bool keys_in_order(const std::string& hay, std::size_t from,
                   const std::vector<std::string>& keys,
                   const std::string& what) {
    std::size_t previous = from;
    bool ok = true;
    for (const std::string& key : keys) {
        const std::size_t at = hay.find(key, previous);
        if (at == std::string::npos || at < previous) {
            record_check(false, what + " (key '" + key +
                                      "' missing or out of order)");
            ok = false;
            break;
        }
        previous = at;
    }
    return ok;
}

// Extracts the flat mu_mismatches array region from a summary JSON payload.
std::string mu_mismatches_region(const std::string& json) {
    const std::size_t start = json.find("\"mu_mismatches\":[");
    if (start == std::string::npos) {
        return std::string();
    }
    const std::size_t end = json.find(']', start);
    if (end == std::string::npos) {
        return std::string();
    }
    return json.substr(start, end - start + 1);
}

struct JsonMuEntry {
    std::string planet;
    std::string system;
    std::string relative_difference;
    std::string tolerance;
};

std::vector<JsonMuEntry> parse_mu_entries(const std::string& region) {
    std::vector<JsonMuEntry> entries;
    std::size_t pos = 0;
    while (true) {
        const std::size_t at = region.find("{\"planet\":\"", pos);
        if (at == std::string::npos) {
            break;
        }
        JsonMuEntry entry;
        entry.planet = string_after(region, at, "planet");
        entry.system = string_after(region, at, "system");
        entry.relative_difference =
            token_after(region, at, "relative_difference");
        entry.tolerance = token_after(region, at, "tolerance");
        entries.push_back(entry);
        pos = at + 1;
    }
    return entries;
}

// The core's flag string form (completion.cpp:327-343):
// "mu_crosscheck_mismatch: relative difference X exceeds tolerance Y
//  (values preserved)".
struct CoreMuFlag {
    std::string planet;
    std::string system;
    std::string relative_difference;
    std::string tolerance;
};

bool parse_core_mu_flag(const std::string& flag, CoreMuFlag& out) {
    constexpr std::string_view kPrefix = "mu_crosscheck_mismatch: ";
    if (!flag.starts_with(kPrefix)) {
        return false;
    }
    const std::string body = flag.substr(kPrefix.size());
    const std::string rel_marker = "relative difference ";
    const std::string tol_marker = " exceeds tolerance ";
    const std::size_t rel_at = body.find(rel_marker);
    const std::size_t tol_at = body.find(tol_marker);
    if (rel_at == std::string::npos || tol_at == std::string::npos ||
        tol_at < rel_at) {
        return false;
    }
    out.relative_difference = body.substr(rel_at + rel_marker.size(),
                                          tol_at - rel_at -
                                              rel_marker.size());
    const std::size_t paren = body.find(" (values preserved)", tol_at);
    if (paren == std::string::npos) {
        return false;
    }
    out.tolerance = body.substr(tol_at + tol_marker.size(),
                                paren - tol_at - tol_marker.size());
    return true;
}

// ── Fixture construction (real snapshot rows, re-emitted RFC 4180) ────────

std::string csv_field(const std::string& field) {
    if (field.find_first_of(",\"\n\r") == std::string::npos) {
        return field;
    }
    std::string out = "\"";
    for (const char ch : field) {
        if (ch == '"') {
            out += "\"\"";
        } else {
            out.push_back(ch);
        }
    }
    out += '"';
    return out;
}

std::string emit_row(const std::vector<std::string>& row) {
    std::string out;
    for (std::size_t i = 0; i < row.size(); ++i) {
        out += i == 0 ? "" : ",";
        out += csv_field(row[i]);
    }
    out += "\n";
    return out;
}

void write_fixture(const std::filesystem::path& path,
                   const catalog::Snapshot& snapshot,
                   const std::vector<std::vector<std::string>>& rows) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    std::string header;
    for (std::size_t i = 0; i < snapshot.columns.size(); ++i) {
        header += i == 0 ? "" : ",";
        header += csv_field(snapshot.columns[i]);
    }
    header += "\n";
    out << header;
    for (const std::vector<std::string>& row : rows) {
        out << emit_row(row);
    }
}

// ── In-process pipeline facts (μ flag pinning + identifier resolution) ────

struct PipelineFacts {
    catalog::Snapshot snapshot;
    catalog::SelectionResult selection;
    std::set<std::string> selected_hostnames;
    std::map<std::string, std::string> rejected_hostname_reason;
    std::string budget_class; // first class (ascending) not selected/rejected
    std::vector<CoreMuFlag> core_mu_flags;
};

bool build_pipeline_facts(const std::string& snapshot_text,
                          PipelineFacts& facts, std::string& error) {
    if (!catalog::parse_snapshot_csv(snapshot_text, catalog::kSnapshotColumns(),
                                     kExpectedDataRows, facts.snapshot,
                                     error)) {
        return false;
    }
    facts.selection =
        catalog::select_systems(facts.snapshot, kPinnedSelectionTarget);
    if (!facts.selection.ok) {
        error = "selection failed: " + facts.selection.error;
        return false;
    }
    for (const catalog::SelectedSystem& system : facts.selection.systems) {
        facts.selected_hostnames.insert(system.hostname);
    }
    for (const catalog::Rejection& rejection : facts.selection.rejections) {
        facts.rejected_hostname_reason.emplace(rejection.hostname,
                                               rejection.reason);
    }
    // Distinct hostname classes, ascending.
    const int hostname_col = catalog::column_index(facts.snapshot, "hostname");
    std::set<std::string> classes;
    for (const std::vector<std::string>& row : facts.snapshot.rows) {
        classes.insert(row[static_cast<std::size_t>(hostname_col)]);
    }
    for (const std::string& hostname : classes) {
        if (facts.selected_hostnames.count(hostname) == 0 &&
            facts.rejected_hostname_reason.count(hostname) == 0) {
            facts.budget_class = hostname;
            break;
        }
    }
    // Full pure pipeline for the core μ flag strings.
    generation::GenerationInputs inputs;
    if (!generation::build_generation_inputs(
            facts.snapshot, facts.selection, seeded_unit_constants(), inputs,
            error)) {
        return false;
    }
    const generation::GenerationConfig config = default_config();
    const generation::EligibilityResult eligibility =
        generation::evaluate_eligibility(inputs.hosts, config);
    const generation::GenerationConstants constants = seeded_constants();
    const std::vector<generation::OrbitDraft> drafts =
        generation::complete_observed_orbits(inputs, eligibility, config,
                                             constants, kPinnedSeed);
    for (const generation::OrbitDraft& draft : drafts) {
        for (const std::string& flag : draft.flags) {
            CoreMuFlag parsed;
            if (parse_core_mu_flag(flag, parsed)) {
                parsed.planet = draft.planet;
                parsed.system = draft.system;
                facts.core_mu_flags.push_back(std::move(parsed));
            }
        }
    }
    return true;
}

// ── The acceptance run ─────────────────────────────────────────────────────

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: " << argv[0]
                  << " <decompressed pscomppars snapshot csv> <work-dir>\n";
        return 2;
    }
    const std::filesystem::path snapshot_path = argv[1];
    const std::filesystem::path workdir = argv[2];

    std::error_code ec;
    std::filesystem::create_directories(workdir / "cwd-a", ec);
    std::filesystem::create_directories(workdir / "cwd-b", ec);
    const std::filesystem::path cwd_a = workdir / "cwd-a";
    const std::filesystem::path cwd_b = workdir / "cwd-b";

    // Per-case stdout/stderr capture files (reused; content checked per case).
    const std::filesystem::path run_out = workdir / "run.out";
    const std::filesystem::path run_err = workdir / "run.err";
    const std::string snapshot_arg = snapshot_path.string();

    // ── T0: pin re-verification (defense in depth; the registration script
    // already verified both pins) ───────────────────────────────────────────
    const std::string snapshot_text = read_file(snapshot_path);
    CHECK_MSG(snapshot_text.size() == kExpectedCsvBytes,
              "snapshot byte count matches the K1007-004 pin");
    const std::string snapshot_sha = catalog::Sha256::hex_of(snapshot_text);
    CHECK_MSG(snapshot_sha == kExpectedCsvSha256,
              "snapshot sha256 matches the K1007-004 uncompressed pin");
    if (snapshot_text.size() != kExpectedCsvBytes ||
        snapshot_sha != kExpectedCsvSha256) {
        std::cerr << "pin verification failed — aborting\n";
        return 1;
    }

    // In-process parse for fixture construction + pipeline facts.
    catalog::Snapshot snapshot;
    std::string error;
    if (!catalog::parse_snapshot_csv(snapshot_text, catalog::kSnapshotColumns(),
                                     kExpectedDataRows, snapshot, error)) {
        std::cerr << "parse failed: " << error << '\n';
        return 1;
    }
    const int hostname_col = catalog::column_index(snapshot, "hostname");
    const int pl_name_col = catalog::column_index(snapshot, "pl_name");
    const int orbper_col = catalog::column_index(snapshot, "pl_orbper");
    const int orbsmax_col = catalog::column_index(snapshot, "pl_orbsmax");

    // ── T1 (§9.2): --help exits 0 with usage ──────────────────────────────
    {
        const RunResult result = run_cli({"--help"}, workdir, run_out, run_err);
        expect_status(result, 0, "help-exit-0");
        expect_needle(result.out, "Usage:", "help-usage-stdout");
        expect_needle(result.out, "kepler1007-orbit-preview", "help-binary-name");
        expect_needle(result.out, "k1007-orbit-preview/1", "help-schema-version");
        CHECK_MSG(result.err.empty(), "help-writes-no-stderr");
    }

    // ── T2 (§9.3): summary counts on the real snapshot ────────────────────
    std::string summary_json;
    {
        const RunResult result =
            run_cli({"--snapshot", snapshot_arg, "--format", "json"}, workdir,
                    run_out, run_err);
        expect_status(result, 0, "summary-json-exit-0");
        summary_json = result.out;
        expect_needle(result.out, "\"schema_version\":\"k1007-orbit-preview/1\"",
                      "summary-schema-version");
        expect_needle(result.out, "\"mode\":\"summary\"", "summary-mode");
        expect_needle(result.out, "\"generator_key\":\"universe-populate\"",
                      "summary-generator-key");
        expect_needle(result.out, "\"algorithm_version\":\"0.1.0\"",
                      "summary-algorithm-version");
        expect_needle(result.out,
                      "\"eligibility_policy_version\":\"k1007-elig-v1\"",
                      "summary-eligibility-policy");
        expect_needle(result.out, "\"seed\":20261215", "summary-seed");
        expect_needle(result.out,
                      std::string("\"config_identity\":\"") +
                          kPinnedConfigIdentity + "\"",
                      "summary-config-identity");
        expect_needle(result.out, "\"epoch_anchor_bjd\":2450000",
                      "summary-epoch-anchor");
        expect_needle(result.out, "\"input_mode\":\"pinned_snapshot\"",
                      "summary-input-mode");
        expect_needle(result.out,
                      std::string("\"input_sha256\":\"") + kExpectedCsvSha256 +
                          "\"",
                      "summary-input-sha256");
        expect_needle(result.out, "\"input_bytes\":15296268", "summary-input-bytes");
        expect_needle(result.out, "\"selection_target_systems\":101",
                      "summary-selection-target");
        expect_needle(result.out, "\"systems_selected\":101",
                      "summary-systems-selected");
        expect_needle(result.out, "\"rejections_total\":218",
                      "summary-rejections-total");
        expect_needle(result.out,
                      "{\"reason\":\"inconsistent_host_parameters\",\"count\":218}",
                      "summary-rejection-counts");
        expect_needle(result.out, "\"hosts_evaluated\":101",
                      "summary-hosts-evaluated");
        expect_needle(result.out, "\"hosts_eligible\":99", "summary-hosts-eligible");
        expect_needle(result.out, "\"hosts_excluded\":2", "summary-hosts-excluded");
        expect_needle(result.out, "\"exclusions_truncated\":false",
                      "summary-exclusions-truncated");
        expect_needle(result.out,
                      "\"hostname\":\"2MASS J11011926-7732383\","
                      "\"reason_code\":\"host_mass_unavailable\"",
                      "summary-exclusion-1");
        expect_needle(result.out,
                      "\"hostname\":\"2MASS J16262785-2625152\","
                      "\"reason_code\":\"host_mass_unavailable\"",
                      "summary-exclusion-2");
        expect_needle(result.out, "\"drafts_total\":213", "summary-drafts-total");
        expect_needle(result.out, "\"completed\":213", "summary-completed");
        expect_needle(result.out, "\"uncompleted\":0", "summary-uncompleted");
        expect_needle(result.out, "\"blocked\":0", "summary-blocked");
        expect_needle(result.out, "\"flags_mu_crosscheck_mismatch\":21",
                      "summary-mu-flags");
        expect_needle(result.out, "\"flags_low_quality_tperi\":1",
                      "summary-low-quality-flags");
        expect_needle(result.out, "\"flags_normalization_guard\":0",
                      "summary-guard-flags-zero");
        expect_needle(result.out, "\"tperi_derived_m0\":77",
                      "summary-tperi-derived-m0");
        expect_needle(result.out,
                      "\"mu_mismatches_truncated\":false",
                      "summary-mu-truncated");
        expect_needle(result.out,
                      "\"low_quality_tperi_truncated\":false",
                      "summary-lq-truncated");
        expect_needle(result.out,
                      "\"epoch_convention\":\"epoch_game_us = (t_BJD - 2450000) "
                      "* 86400 * 1e6; all rows epoch_game_us = 0\"",
                      "summary-epoch-convention");
        // Summary mode never dumps all systems (§4.1).
        expect_needle(result.out, "\"drafts\":[]", "summary-drafts-empty");
        // Kepler-1007 b μ mismatch entry (bounded list, golden value).
        expect_needle(
            result.out,
            std::string("{\"planet\":\"Kepler-1007 b\",\"system\":\"Kepler-1007\","
                        "\"relative_difference\":") +
                kK1007bMuRelDiff + ",\"tolerance\":0.1,",
            "summary-k1007b-mu-entry");
        // The single low-quality Tperi entry.
        expect_needle(result.out,
                      "{\"planet\":\"BD+15 2375 b\",\"system\":\"BD+15 2375\"",
                      "summary-low-quality-entry");
        CHECK_MSG(result.err.empty(), "summary-json-writes-no-stderr");
    }
    {
        const RunResult result = run_cli({"--snapshot", snapshot_arg}, workdir,
                                         run_out, run_err);
        expect_status(result, 0, "summary-text-exit-0");
        expect_needle(result.out,
                      "kepler1007-orbit-preview  schema=k1007-orbit-preview/1  "
                      "mode=summary",
                      "text-header");
        expect_needle(result.out,
                      "input: mode=pinned_snapshot sha256=" +
                          std::string(kExpectedCsvSha256) +
                          " bytes=15296268 selection_target=101",
                      "text-input-identity");
        expect_needle(result.out,
                      "selection: systems_selected=101 rejections_total=218",
                      "text-selection");
        expect_needle(result.out,
                      "eligibility: hosts_evaluated=101 hosts_eligible=99 "
                      "hosts_excluded=2",
                      "text-eligibility");
        expect_needle(result.out, "2MASS J11011926-7732383 | "
                                      "host_mass_unavailable |",
                      "text-exclusion-1");
        expect_needle(result.out, "2MASS J16262785-2625152 | "
                                      "host_mass_unavailable |",
                      "text-exclusion-2");
        expect_needle(result.out,
                      "drafts: total=213 completed=213 uncompleted=0 blocked=0",
                      "text-drafts");
        expect_needle(result.out,
                      "flags: mu_crosscheck_mismatch=21 low_quality_tperi=1 "
                      "normalization_guard=0",
                      "text-flags");
        expect_needle(result.out,
                      "  Kepler-1007 b | system=Kepler-1007 | "
                      "relative_difference=" +
                          std::string(kK1007bMuRelDiff),
                      "text-k1007b-mu-entry");
        // §4.5: no paths in the payload.
        CHECK_MSG(result.out.find(workdir.string()) == std::string::npos,
                  "text-payload-contains-no-paths");
    }

    // ── T3 (§9.4): JSON schema key order + token vocabulary ──────────────
    {
        keys_in_order(summary_json, 0,
                      {"\"schema_version\":", "\"mode\":", "\"run\":{",
                       "\"selection\":{", "\"eligibility\":{",
                       "\"drafts_summary\":{", "\"drafts\":"},
                      "json-top-level-key-order");
        const std::size_t run_start = summary_json.find("\"run\":{");
        const std::size_t selection_start =
            summary_json.find("\"selection\":{");
        keys_in_order(summary_json, run_start,
                      {"\"generator_key\":", "\"algorithm_version\":",
                       "\"eligibility_policy_version\":", "\"seed\":",
                       "\"config_identity\":", "\"epoch_anchor_bjd\":",
                       "\"input_mode\":", "\"input_sha256\":",
                       "\"input_bytes\":", "\"selection_target_systems\":"},
                      "json-run-key-order");
        (void)selection_start;
        // Integer vs double rendering (§5): seed/bytes are plain integers.
        CHECK_MSG(token_after(summary_json, 0, "seed") == "20261215",
                  "json-seed-is-plain-integer");
        CHECK_MSG(token_after(summary_json, 0, "input_bytes") == "15296268",
                  "json-input-bytes-is-plain-integer");

        const RunResult result = run_cli(
            {"--snapshot", snapshot_arg, "--planet", "Kepler-1007 b",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(result, 0, "planet-json-exit-0");
        const std::string planet_json = result.out;
        expect_needle(planet_json, "\"mode\":\"planet\"", "planet-mode");
        keys_in_order(planet_json, 0,
                      {"\"planet\":", "\"system\":", "\"state\":", "\"reason\":",
                       "\"elements\":", "\"mu_source\":", "\"mu_crosscheck\":",
                       "\"dominant_observation_key\":", "\"flags\":",
                       "\"derived_value_notes\":", "\"run_context\":",
                       "\"observed_inputs\":"},
                      "json-draft-key-order");
        keys_in_order(
            planet_json, 0,
            {"\"key\":\"semi_major_axis_m\"", "\"key\":\"eccentricity\"",
             "\"key\":\"inclination_deg\"", "\"key\":\"lon_asc_node_deg\"",
             "\"key\":\"arg_periapsis_deg\"",
             "\"key\":\"mean_anomaly_at_epoch_deg\"",
             "\"key\":\"epoch_game_us\"", "\"key\":\"mu_m3_s2\""},
            "json-element-key-order");
        keys_in_order(
            planet_json, 0,
            {"\"property\":\"st_mass\"", "\"property\":\"pl_orbper\"",
             "\"property\":\"pl_orbsmax\"", "\"property\":\"pl_orbeccen\"",
             "\"property\":\"pl_orbtper\"", "\"property\":\"pl_orbincl\"",
             "\"property\":\"pl_bmasse\""},
            "json-observed-inputs-order");
        // Token vocabulary (§4.3): provenance classes + frame tags + states.
        const std::set<std::string> kProvenances = {
            "observed", "derived", "estimated", "generated"};
        const std::set<std::string> kFrames = {"n/a", "sky", "system_plane",
                                               "unspecified-completion"};
        const std::set<std::string> kStates = {"observed", "missing",
                                               "malformed"};
        bool tokens_ok = true;
        std::size_t pos = 0;
        while (true) {
            const std::string key = "\"provenance\":\"";
            const std::size_t at = planet_json.find(key, pos);
            if (at == std::string::npos) {
                break;
            }
            tokens_ok = tokens_ok &&
                        kProvenances.count(string_after(planet_json, at,
                                                        "provenance")) != 0;
            pos = at + 1;
        }
        pos = 0;
        while (true) {
            const std::size_t at = planet_json.find("\"reference_frame\":\"", pos);
            if (at == std::string::npos) {
                break;
            }
            tokens_ok = tokens_ok && kFrames.count(
                                         string_after(planet_json, at,
                                                      "reference_frame")) != 0;
            pos = at + 1;
        }
        // The observed-input state vocabulary applies to the observed_inputs
        // records only (the draft-level "state" key carries the completion
        // state: completed/uncompleted/blocked).
        const std::size_t observed_inputs_at =
            planet_json.find("\"observed_inputs\":[");
        CHECK_MSG(observed_inputs_at != std::string::npos,
                  "json-observed-inputs-section-present");
        if (observed_inputs_at != std::string::npos) {
            pos = observed_inputs_at;
            while (true) {
                const std::size_t at =
                    planet_json.find("\"state\":\"", pos);
                if (at == std::string::npos) {
                    break;
                }
                tokens_ok = tokens_ok &&
                            kStates.count(
                                string_after(planet_json, at, "state")) != 0;
                pos = at + 1;
            }
        }
        CHECK_MSG(tokens_ok, "json-token-vocabulary");
        // Element units (§4.3, REQ-008-006).
        expect_needle(planet_json,
                      "\"key\":\"epoch_game_us\",\"value\":0,\"unit\":\"\xc2\xb5s\"",
                      "json-epoch-unit-microsign");
        expect_needle(planet_json, "\"key\":\"mu_m3_s2\"", "json-mu-element");
        expect_needle(planet_json, ",\"unit\":\"m^3/s^2\"", "json-mu-unit");
        expect_needle(planet_json, "\"key\":\"eccentricity\",\"value\":0,"
                                       "\"unit\":\"\"",
                      "json-eccentricity-dimensionless");
    }

    // ── T4 (§9.5): determinism — two runs, different CWD + output paths ──
    {
        const std::filesystem::path out1 = workdir / "det-1.json";
        const std::filesystem::path out2 = workdir / "cwd-b" / "det-2.json";
        // Idempotent across re-runs in the same work directory.
        std::filesystem::remove(out1);
        std::filesystem::remove(out2);
        const RunResult r1 = run_cli(
            {"--snapshot", snapshot_arg, "--format", "json",
             "--output", out1.string()},
            cwd_a, workdir / "det1.out", workdir / "det1.err");
        const RunResult r2 = run_cli(
            {"--snapshot", snapshot_arg, "--format", "json",
             "--output", out2.string()},
            cwd_b, workdir / "det2.out", workdir / "det2.err");
        expect_status(r1, 0, "determinism-run-1");
        expect_status(r2, 0, "determinism-run-2");
        CHECK_MSG(r1.out == r2.out, "determinism-stdout-byte-identical");
        CHECK_MSG(!r1.out.empty(), "determinism-payload-not-empty");
        const std::string f1 = read_file(out1);
        const std::string f2 = read_file(out2);
        CHECK_MSG(f1 == r1.out, "determinism-output-file-1-matches-stdout");
        CHECK_MSG(f2 == r2.out, "determinism-output-file-2-matches-stdout");
        CHECK_MSG(f1 == f2, "determinism-output-files-byte-identical");
        // §5: the payload contains no filesystem paths (input identified by
        // hash + bytes only).
        CHECK_MSG(r1.out.find(workdir.string()) == std::string::npos &&
                      r2.out.find(workdir.string()) == std::string::npos,
                  "determinism-payload-contains-no-paths");
    }

    // ── T5 (§9.6): output safety (§7) ─────────────────────────────────────
    {
        // Existing file without --force: refused, content preserved.
        const std::filesystem::path target = workdir / "exists.txt";
        {
            std::ofstream out(target, std::ios::binary | std::ios::trunc);
            out << "KEEP-ME";
        }
        const RunResult result = run_cli(
            {"--snapshot", snapshot_arg, "--format", "json",
             "--output", target.string()},
            workdir, run_out, run_err);
        expect_status(result, 5, "output-existing-without-force");
        expect_needle(result.err, "use --force to overwrite",
                      "output-existing-diagnostic");
        CHECK_MSG(read_file(target) == "KEEP-ME",
                  "output-existing-content-preserved");
        CHECK_MSG(result.out.empty(), "output-existing-no-stdout-payload");

        // With --force: overwritten with the payload.
        const RunResult forced = run_cli(
            {"--snapshot", snapshot_arg, "--format", "json", "--force",
             "--output", target.string()},
            workdir, run_out, run_err);
        expect_status(forced, 0, "output-force-exit-0");
        CHECK_MSG(read_file(target) == forced.out,
                  "output-force-content-is-payload");

        // Directory target: refused.
        const RunResult dir_result = run_cli(
            {"--snapshot", snapshot_arg, "--output", workdir.string()},
            workdir, run_out, run_err);
        expect_status(dir_result, 5, "output-directory");
        expect_needle(dir_result.err, "existing directory",
                      "output-directory-diagnostic");

        // Missing parent: refused (no implicit directory creation).
        const RunResult parent_result = run_cli(
            {"--snapshot", snapshot_arg, "--output",
             (workdir / "no-such-dir" / "out.txt").string()},
            workdir, run_out, run_err);
        expect_status(parent_result, 5, "output-missing-parent");
        expect_needle(parent_result.err, "parent directory does not exist",
                      "output-missing-parent-diagnostic");
        CHECK_MSG(!file_exists(workdir / "no-such-dir"),
                  "output-missing-parent-not-created");

        // Identical to the protected input: refused; input untouched.
        const RunResult input_result = run_cli(
            {"--snapshot", snapshot_arg, "--output", snapshot_arg}, workdir,
            run_out, run_err);
        expect_status(input_result, 5, "output-identical-to-input");
        expect_needle(input_result.err, "identical to the protected input",
                      "output-identical-diagnostic");
        CHECK_MSG(catalog::Sha256::hex_of(read_file(snapshot_path)) ==
                      kExpectedCsvSha256,
                  "output-identical-leaves-input-intact");

        // A failed run leaves no output file behind (§7 write ordering).
        const std::filesystem::path never = workdir / "never-written.txt";
        const std::filesystem::path flipped = workdir / "flipped.csv";
        std::string corrupted = snapshot_text;
        {
            corrupted[5000000] = static_cast<char>(corrupted[5000000] ^ 0x01);
            std::ofstream out(flipped, std::ios::binary | std::ios::trunc);
            out << corrupted;
        }
        const std::string flipped_sha = catalog::Sha256::hex_of(corrupted);
        const RunResult bad_pin = run_cli(
            {"--snapshot", flipped.string(), "--output", never.string()},
            workdir, run_out, run_err);
        expect_status(bad_pin, 3, "bad-pin-exit-3");
        expect_needle(bad_pin.err, "expected sha256 " +
                                       std::string(kExpectedCsvSha256),
                      "bad-pin-expected-shown");
        expect_needle(bad_pin.err, "got " + flipped_sha,
                      "bad-pin-actual-shown");
        CHECK_MSG(!file_exists(never), "failed-run-leaves-no-output-file");

        // Empty --output value and --force without --output: usage errors.
        const RunResult empty_out = run_cli(
            {"--snapshot", snapshot_arg, "--output", ""}, workdir, run_out,
            run_err);
        expect_status(empty_out, 2, "output-empty-value");
        expect_needle(empty_out.err, "'--output' requires a non-empty value",
                      "output-empty-diagnostic");
        // --force without --output: usage error (an input option is supplied
        // so the --force rule is the one that fires; the bare --force case
        // is covered by the input-option check in the usage-error table).
        const RunResult force_only = run_cli({"--fixture", "x.csv", "--force"},
                                             workdir, run_out, run_err);
        expect_status(force_only, 2, "output-force-without-output");
        expect_needle(force_only.err, "'--force' requires '--output'",
                      "output-force-without-diagnostic");
    }

    // ── T6 (§9.7): golden cases ────────────────────────────────────────────
    // Kepler-1007 b: i=89.94° sky observed verbatim, e=0 observed, Tperi
    // missing ⇒ M0 generated, epoch 0, μ mismatch flagged.
    {
        const RunResult result = run_cli(
            {"--snapshot", snapshot_arg, "--planet", "Kepler-1007 b",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(result, 0, "golden-k1007b-exit-0");
        const std::string& json = result.out;
        expect_needle(json, "\"planet\":\"Kepler-1007 b\",\"system\":"
                            "\"Kepler-1007\",\"state\":\"completed\",\"reason\":\"\"",
                      "golden-k1007b-state");
        expect_needle(json,
                      "\"key\":\"inclination_deg\",\"value\":89.94,\"unit\":\"deg\","
                      "\"provenance\":\"observed\"",
                      "golden-k1007b-inclination-observed");
        // The observed sky inclination is rendered verbatim (frame sky).
        expect_needle(json,
                      "\"key\":\"inclination_deg\",\"value\":89.94,\"unit\":\"deg\","
                      "\"provenance\":\"observed\",\"source_observation_key\":"
                      "\"planet:Kepler-1007 b:pl_orbincl\",\"formula_id\":null,"
                      "\"reference_frame\":\"sky\"",
                      "golden-k1007b-inclination-sky-frame");
        expect_needle(json,
                      "\"key\":\"eccentricity\",\"value\":0,\"unit\":\"\",\"provenance\":"
                      "\"observed\"",
                      "golden-k1007b-eccentricity-observed");
        expect_needle(json,
                      "\"key\":\"mean_anomaly_at_epoch_deg\",\"value\":62.63677708070525,"
                      "\"unit\":\"deg\",\"provenance\":\"generated\"",
                      "golden-k1007b-m0-generated");
        expect_needle(json,
                      "\"key\":\"epoch_game_us\",\"value\":0,\"unit\":\"\xc2\xb5s\",\"provenance\":"
                      "\"derived\"",
                      "golden-k1007b-epoch-zero");
        expect_needle(json, "\"key\":\"mean_anomaly_at_epoch_deg\"",
                      "golden-k1007b-m0-key-present");
        expect_needle(json,
                      "\"property\":\"pl_orbtper\",\"state\":\"missing\"",
                      "golden-k1007b-tperi-missing");
        expect_needle(json,
                      "\"property\":\"st_mass\",\"state\":\"observed\",\"value\":0.73",
                      "golden-k1007b-st-mass-observed");
        expect_needle(json,
                      "\"flags\":[\"" + std::string(kK1007bMuFlag) + "\"]",
                      "golden-k1007b-mu-flag");
        expect_needle(json,
                      "\"relative_difference\":" + std::string(kK1007bMuRelDiff) +
                          ",\"tolerance\":0.1,\"flagged\":true",
                      "golden-k1007b-mu-crosscheck");
        expect_needle(json, "\"mu_source\":\"derived_from_relative_orbit\"",
                      "golden-k1007b-mu-source");
    }
    // 11 Com b: measured Tperi=2454519.4, P=323.21 ⇒ M0 golden; zero flags
    // (no-mismatch control).
    {
        const RunResult result = run_cli(
            {"--snapshot", snapshot_arg, "--planet", "11 Com b",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(result, 0, "golden-11com-b-exit-0");
        expect_needle(result.out,
                      "\"key\":\"mean_anomaly_at_epoch_deg\",\"value\":" +
                          std::string(k11ComBM0) + ",\"unit\":\"deg\",\"provenance\":"
                          "\"derived\"",
                      "golden-11com-b-m0");
        expect_needle(result.out, "\"flags\":[]", "golden-11com-b-zero-flags");
        expect_needle(result.out,
                      "\"property\":\"pl_orbtper\",\"state\":\"observed\"",
                      "golden-11com-b-tperi-observed");
    }
    // In-process golden M0 recomputation (reference-frame §6 formula).
    {
        const double recomputed = generation::mean_anomaly_deg_from_tperi(
            2450000.0, 2454519.4, 323.21);
        const std::string rendered = std::format("{}", recomputed);
        CHECK_MSG(rendered == k11ComBM0,
                  "golden-11com-b-m0-in-process-recompute (got " + rendered +
                      ", expected " + k11ComBM0 + ")");
    }
    // 14 And b: e=0 is an OBSERVATION (not the generated circular
    // assumption); zero flags (no-mismatch control).
    {
        const RunResult result = run_cli(
            {"--snapshot", snapshot_arg, "--planet", "14 And b",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(result, 0, "golden-14and-b-exit-0");
        expect_needle(result.out,
                      "\"key\":\"eccentricity\",\"value\":0,\"unit\":\"\",\"provenance\":"
                      "\"observed\"",
                      "golden-14and-b-e-observed");
        expect_needle(result.out, "\"flags\":[]", "golden-14and-b-zero-flags");
    }
    // 1RXS J160929.1-210524 b: e NOT reported ⇒ generated assumption e=0 +
    // canonical omega=0.
    {
        const RunResult result = run_cli(
            {"--snapshot", snapshot_arg, "--planet", "1RXS J160929.1-210524 b",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(result, 0, "golden-1rxs-b-exit-0");
        expect_needle(result.out,
                      "\"key\":\"eccentricity\",\"value\":0,\"unit\":\"\",\"provenance\":"
                      "\"generated\"",
                      "golden-1rxs-b-e-generated");
        expect_needle(result.out,
                      "\"key\":\"arg_periapsis_deg\",\"value\":0,\"unit\":\"deg\",\"provenance\":"
                      "\"generated\"",
                      "golden-1rxs-b-omega-canonical-zero");
        expect_needle(result.out,
                      "\"property\":\"pl_orbeccen\",\"state\":\"missing\"",
                      "golden-1rxs-b-eccen-missing");
    }
    // HIP 41378 g: observed i=95.0° preserved verbatim; 6-draft system.
    {
        const RunResult result = run_cli(
            {"--snapshot", snapshot_arg, "--planet", "HIP 41378 g",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(result, 0, "golden-hip41378g-exit-0");
        expect_needle(result.out,
                      "\"key\":\"inclination_deg\",\"value\":95,\"unit\":\"deg\",\"provenance\":"
                      "\"observed\"",
                      "golden-hip41378g-inclination-observed");
    }
    // 55 Cnc B b/c: e=0 observed (multi-planet host, sy_snum=2).
    {
        const RunResult result = run_cli(
            {"--snapshot", snapshot_arg, "--system", "55 Cnc B",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(result, 0, "golden-55cncb-system-exit-0");
        CHECK_MSG(count_occurrences(result.out, "\"state\":\"completed\"") >= 2,
                  "golden-55cncb-two-completed-drafts");
        expect_needle(result.out, "\"planet\":\"55 Cnc B b\"",
                      "golden-55cncb-planet-b");
        expect_needle(result.out, "\"planet\":\"55 Cnc B c\"",
                      "golden-55cncb-planet-c");
        // Both eccentricities observed at 0.
        std::size_t pos = 0;
        int observed_zero_e = 0;
        while (true) {
            const std::size_t at = result.out.find(
                "\"key\":\"eccentricity\",\"value\":0,\"unit\":\"\",\"provenance\":\"observed\"",
                pos);
            if (at == std::string::npos) {
                break;
            }
            ++observed_zero_e;
            pos = at + 1;
        }
        CHECK_MSG(observed_zero_e == 2,
                  "golden-55cncb-both-e-observed-zero (got " +
                      std::to_string(observed_zero_e) + ")");
    }
    // HIP 41378: exactly 6 drafts (b–g); multi-planet system.
    {
        const RunResult result = run_cli(
            {"--snapshot", snapshot_arg, "--system", "HIP 41378",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(result, 0, "golden-hip41378-system-exit-0");
        for (char letter : {'b', 'c', 'd', 'e', 'f', 'g'}) {
            expect_needle(result.out,
                          std::string("\"planet\":\"HIP 41378 ") + letter + "\"",
                          "golden-hip41378-planet-" + letter);
        }
        CHECK_MSG(count_occurrences(result.out, "\"state\":\"completed\"") == 6,
                  "golden-hip41378-six-completed-drafts");
    }
    // Both eligibility-excluded hosts: selected but excluded ⇒ exit 0 with
    // the exclusion record and zero drafts (the observable no-placeholder
    // path; §3).
    {
        const RunResult result = run_cli(
            {"--snapshot", snapshot_arg, "--system", "2MASS J11011926-7732383",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(result, 0, "golden-excluded-host-system-exit-0");
        expect_needle(result.out, "\"mode\":\"system\"",
                      "golden-excluded-host-mode");
        expect_needle(result.out,
                      "\"hostname\":\"2MASS J11011926-7732383\",\"reason_code\":"
                      "\"host_mass_unavailable\"",
                      "golden-excluded-host-record");
        expect_needle(result.out, "\"drafts\":[]", "golden-excluded-host-zero-drafts");
    }
    {
        const RunResult result = run_cli(
            {"--snapshot", snapshot_arg, "--planet", "KOINTREAU-4 b",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(result, 0, "golden-excluded-planet-exit-0");
        expect_needle(result.out,
                      "\"hostname\":\"2MASS J16262785-2625152\",\"reason_code\":"
                      "\"host_mass_unavailable\"",
                      "golden-excluded-planet-record");
        expect_needle(result.out, "\"drafts\":[]", "golden-excluded-planet-zero-drafts");
    }

    // ── T7 (§9.7/§4.4): μ cross-check pinned against the core flag strings
    // for ALL mismatched planets. The CLI payload's relative_difference must
    // be bit-identical (same shortest round-trip string) to the value the
    // completion core carried in its flag. ─────────────────────────────────
    PipelineFacts facts;
    {
        CHECK_MSG(build_pipeline_facts(snapshot_text, facts, error),
                  "in-process pipeline facts (" + error + ")");
        if (!error.empty() || facts.core_mu_flags.empty()) {
            std::cerr << "cannot continue μ pinning: " << error << '\n';
            return 1;
        }
        CHECK_MSG(facts.core_mu_flags.size() == kMuMismatchFlags,
                  "core carries exactly 21 mu mismatch flags (got " +
                      std::to_string(facts.core_mu_flags.size()) + ")");

        const std::string region = mu_mismatches_region(summary_json);
        const std::vector<JsonMuEntry> cli_entries = parse_mu_entries(region);
        CHECK_MSG(cli_entries.size() == facts.core_mu_flags.size(),
                  "CLI mu_mismatches list has one entry per core flag (got " +
                      std::to_string(cli_entries.size()) + ")");
        std::size_t matched = 0;
        for (std::size_t i = 0;
             i < std::min(cli_entries.size(), facts.core_mu_flags.size());
             ++i) {
            const JsonMuEntry& cli = cli_entries[i];
            const CoreMuFlag& core = facts.core_mu_flags[i];
            const bool ok = cli.planet == core.planet &&
                            cli.system == core.system &&
                            cli.relative_difference == core.relative_difference &&
                            cli.tolerance == core.tolerance;
            if (ok) {
                ++matched;
            } else {
                record_check(
                    false,
                    "mu-pin-" + core.planet + " (CLI " + cli.planet + "/" +
                        cli.relative_difference + " vs core " + core.planet +
                        "/" + core.relative_difference + ")");
            }
        }
        CHECK_MSG(matched == kMuMismatchFlags,
                  "all 21 mu mismatch values pinned against core flag strings");
        // The golden Kepler-1007 b value is among them, exact.
        bool k1007b_pinned = false;
        for (const JsonMuEntry& entry : cli_entries) {
            if (entry.planet == "Kepler-1007 b") {
                k1007b_pinned = entry.relative_difference == kK1007bMuRelDiff;
            }
        }
        CHECK_MSG(k1007b_pinned, "mu-pin-kepler-1007-b-golden");
    }

    // ── T8 (§9.8): time round-trip (header-only, in-process) ──────────────
    {
        constexpr double anchor = 2450000.0;
        CHECK_MSG(generation::bjd_to_epoch_game_us(anchor, anchor) == 0,
                  "time-exact-anchor-zero");
        // Exact integer day cases (86400e6 µs/day exactly representable).
        CHECK_MSG(generation::bjd_to_epoch_game_us(2450001.0, anchor) ==
                      86400000000LL,
                  "time-exact-plus-one-day");
        CHECK_MSG(generation::bjd_to_epoch_game_us(2449999.0, anchor) ==
                      -86400000000LL,
                  "time-exact-minus-one-day");
        CHECK_MSG(generation::epoch_game_us_to_bjd(86400000000LL, anchor) ==
                      2450001.0,
                  "time-inverse-exact-plus-one-day");
        CHECK_MSG(generation::epoch_game_us_to_bjd(-86400000000LL, anchor) ==
                      2449999.0,
                  "time-inverse-exact-minus-one-day");
        CHECK_MSG(generation::bjd_to_epoch_game_us(2450000.5, anchor) ==
                      43200000000LL,
                  "time-exact-half-day");
        // Exact quarter-day cases (0.25/0.75 and 86400e6 are all exactly
        // representable, so the product and the inverse are exact).
        CHECK_MSG(generation::bjd_to_epoch_game_us(2450000.25, anchor) ==
                      21600000000LL,
                  "time-exact-quarter-day");
        CHECK_MSG(generation::bjd_to_epoch_game_us(2450000.75, anchor) ==
                      64800000000LL,
                  "time-exact-three-quarters-day");
        CHECK_MSG(generation::epoch_game_us_to_bjd(21600000000LL, anchor) ==
                      2450000.25,
                  "time-inverse-exact-quarter-day");
        // Inverse round-trip on the golden Tperi case (11 Com b).
        const std::int64_t epoch_us =
            generation::bjd_to_epoch_game_us(2454519.4, anchor);
        const double back = generation::epoch_game_us_to_bjd(epoch_us, anchor);
        CHECK_MSG(std::abs(back - 2454519.4) <= 1e-9,
                  "time-round-trip-11com-tperi (got " + std::to_string(back) +
                      ")");
        // Round-trip consistency for an arbitrary (non-integer-µs) value:
        // the error is dominated by the double representation near BJD
        // 2450000 (1 ulp ≈ 4.7e-10 d) plus the 0.5 µs quantization, so the
        // honest bound is ~1e-9 d.
        CHECK_MSG(std::abs(generation::epoch_game_us_to_bjd(
                               generation::bjd_to_epoch_game_us(
                                   2450000.123456789, anchor),
                               anchor) -
                       2450000.123456789) <= 1e-9,
                  "time-round-trip-arbitrary-within-bound");
    }

    // ── T9 (§9.1): usage errors — exit 2, offending option named ──────────
    {
        struct UsageCase {
            std::vector<std::string> args;
            std::string needle;
            const char* name;
        };
        const std::vector<UsageCase> cases = {
            {{"--bogus"}, "unknown option", "unknown-option"},
            {{"positional"}, "unknown option", "positional-argument"},
            {{"--snapshot"}, "requires a value", "missing-value"},
            {{"--snapshot", snapshot_arg, "--fixture", "x.csv"},
             "mutually exclusive", "snapshot-plus-fixture"},
            {{"--fixture", "x.csv", "--system", "A", "--planet", "B"},
             "mutually exclusive", "system-plus-planet"},
            {{"--fixture", "x.csv", "--seed", "abc"},
             "non-negative integer", "seed-non-integer"},
            {{"--fixture", "x.csv", "--seed", "-1"},
             "non-negative integer", "seed-negative"},
            {{"--fixture", "x.csv", "--seed", "99999999999999999999999999"},
             "uint64 range", "seed-overflow"},
            {{"--fixture", "x.csv", "--format", "xml"},
             "unknown '--format' value", "unknown-format"},
            {{"--snapshot", snapshot_arg, "--output", ""},
             "requires a non-empty value", "empty-output"},
            {{"--fixture", "x.csv", "--force"},
             "'--force' requires '--output'", "force-without-output"},
            {{"--format", "json"}, "exactly one input option is required",
             "no-input"},
            {{"--snapshot", snapshot_arg, "--snapshot", snapshot_arg},
             "given more than once", "duplicate-option"},
        };
        for (const UsageCase& test_case : cases) {
            const RunResult result =
                run_cli(test_case.args, workdir, run_out, run_err);
            expect_status(result, 2, std::string("usage-") + test_case.name);
            expect_needle(result.err, "kepler1007-orbit-preview: usage: ",
                          std::string("usage-") + test_case.name + "-prefix");
            expect_needle(result.err, test_case.needle,
                          std::string("usage-") + test_case.name + "-detail");
            CHECK_MSG(result.out.empty(),
                      std::string("usage-") + test_case.name + "-no-stdout");
        }
        // Valid extreme seeds are accepted (uint64 range).
        const RunResult max_seed = run_cli(
            {"--snapshot", snapshot_arg, "--seed", "18446744073709551615",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(max_seed, 0, "seed-uint64-max-accepted");
        expect_needle(max_seed.out, "\"seed\":18446744073709551615",
                      "seed-uint64-max-reported");
        // Observed values are seed-independent (§5): in system mode the
        // observed inclination of Kepler-1007 b is unchanged.
        const RunResult max_seed_system = run_cli(
            {"--snapshot", snapshot_arg, "--system", "Kepler-1007",
             "--seed", "18446744073709551615", "--format", "json"},
            workdir, run_out, run_err);
        expect_status(max_seed_system, 0, "seed-uint64-max-system-exit-0");
        expect_needle(max_seed_system.out,
                      "\"property\":\"pl_orbincl\",\"state\":\"observed\","
                      "\"value\":89.94",
                      "seed-change-preserves-observed");
    }

    // ── T10 (§9.1): input errors — exit 3 ─────────────────────────────────
    {
        // Missing file.
        const RunResult missing = run_cli({"--snapshot", "/nonexistent/x.csv"},
                                          workdir, run_out, run_err);
        expect_status(missing, 3, "input-missing-file");
        expect_needle(missing.err, "cannot open input file",
                      "input-missing-diagnostic");

        // Wrong header (one column renamed).
        {
            std::string wrong_header = snapshot_text;
            const std::size_t newline = wrong_header.find('\n');
            wrong_header.replace(0, newline,
                                 wrong_header.substr(0, newline) + " ");
            const std::filesystem::path path = workdir / "wrong-header.csv";
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out << wrong_header;
            const RunResult result =
                run_cli({"--fixture", path.string()}, workdir, run_out, run_err);
            expect_status(result, 3, "input-wrong-header");
            expect_needle(result.err, "snapshot contract violation",
                          "input-wrong-header-diagnostic");
        }
        // Malformed CSV (hand-written, not CSV at all).
        {
            const std::filesystem::path path = workdir / "malformed.csv";
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out << "this,is,not\na,csv,,\"unclosed\n";
            const RunResult result =
                run_cli({"--fixture", path.string()}, workdir, run_out, run_err);
            expect_status(result, 3, "input-malformed-csv");
            expect_needle(result.err, "snapshot contract violation",
                          "input-malformed-diagnostic");
        }
        // Truncated file (header + one full row + a mid-row cut).
        {
            std::istringstream lines(snapshot_text);
            std::string header_line;
            std::getline(lines, header_line);
            std::string first_row;
            std::getline(lines, first_row);
            std::string second_row;
            std::getline(lines, second_row);
            const std::filesystem::path path = workdir / "truncated.csv";
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out << header_line << "\n" << first_row << "\n"
                << second_row.substr(0, second_row.size() / 2) << "\n";
            const RunResult result =
                run_cli({"--fixture", path.string()}, workdir, run_out, run_err);
            expect_status(result, 3, "input-truncated");
            expect_needle(result.err, "snapshot contract violation",
                          "input-truncated-diagnostic");
        }
        // Duplicate pl_name (parser contract violation).
        {
            std::vector<std::vector<std::string>> rows;
            for (const std::vector<std::string>& row : snapshot.rows) {
                if (row[static_cast<std::size_t>(hostname_col)] ==
                    "Kepler-1007") {
                    rows.push_back(row);
                    rows.push_back(row); // same pl_name twice
                    break;
                }
            }
            const std::filesystem::path path = workdir / "duplicate.csv";
            write_fixture(path, snapshot, rows);
            const RunResult result =
                run_cli({"--fixture", path.string()}, workdir, run_out, run_err);
            expect_status(result, 3, "input-duplicate-pl-name");
            expect_needle(result.err, "snapshot contract violation",
                          "input-duplicate-diagnostic");
        }
    }

    // ── T11 (§9.9 + fixture table): fixtures built from REAL rows ─────────
    // 11a. Positive 8-class fixture: selection/eligibility/draft counts and
    // golden values still hold in fixture mode.
    std::vector<std::vector<std::string>> fixture_rows;
    for (const std::vector<std::string>& row : snapshot.rows) {
        if (kFixtureClasses.count(
                row[static_cast<std::size_t>(hostname_col)]) != 0) {
            fixture_rows.push_back(row);
        }
    }
    const std::filesystem::path fixture_path = workdir / "fixture8.csv";
    write_fixture(fixture_path, snapshot, fixture_rows);
    {
        const RunResult result = run_cli(
            {"--fixture", fixture_path.string(), "--format", "json"}, workdir,
            run_out, run_err);
        expect_status(result, 0, "fixture8-summary-exit-0");
        const std::string& json = result.out;
        expect_needle(json, "\"input_mode\":\"fixture\"", "fixture8-input-mode");
        // target = slot 0 (reserved) + one per other class = 8 (§2.2).
        expect_needle(json, "\"selection_target_systems\":8",
                      "fixture8-target");
        expect_needle(json, "\"systems_selected\":8", "fixture8-selected");
        expect_needle(json, "\"rejections_total\":0", "fixture8-rejections");
        expect_needle(json, "\"hosts_evaluated\":8", "fixture8-evaluated");
        expect_needle(json, "\"hosts_eligible\":6", "fixture8-eligible");
        expect_needle(json, "\"hosts_excluded\":2", "fixture8-excluded");
        expect_needle(json, "\"drafts_total\":12", "fixture8-drafts-total");
        expect_needle(json, "\"completed\":12", "fixture8-completed");
        expect_needle(json, "\"flags_mu_crosscheck_mismatch\":3",
                      "fixture8-mu-count");
        expect_needle(json, "\"flags_low_quality_tperi\":0",
                      "fixture8-low-quality-count");
        expect_needle(json, "\"flags_normalization_guard\":0",
                      "fixture8-guard-count");
        // All 8 fixture classes are internally consistent (they are selected
        // classes of the real snapshot): zero rejection entries.
        expect_needle(json, "\"rejection_counts\":[]",
                      "fixture8-no-rejection-entries");
        // Both exclusions present; golden Kepler-1007 b value unchanged.
        expect_needle(json, "\"hostname\":\"2MASS J11011926-7732383\"",
                      "fixture8-exclusion-1");
        expect_needle(json, "\"hostname\":\"2MASS J16262785-2625152\"",
                      "fixture8-exclusion-2");
        expect_needle(json,
                      "\"relative_difference\":" +
                          std::string(kK1007bMuRelDiff),
                      "fixture8-k1007b-mu-value");
    }
    // 11b. Reversed fixture rows: the pipeline canonicalizes before output —
    // the JSON is byte-identical apart from the input-identity fields (the
    // reversed file genuinely has different bytes, hence a different
    // input_sha256; input_bytes is unchanged because the same row set is
    // present). This is the exact, honest form of §9.9's determinism case.
    {
        std::vector<std::vector<std::string>> reversed(fixture_rows.rbegin(),
                                                       fixture_rows.rend());
        const std::filesystem::path reversed_path =
            workdir / "fixture8-reversed.csv";
        write_fixture(reversed_path, snapshot, reversed);
        const RunResult result = run_cli(
            {"--fixture", reversed_path.string(), "--format", "json"}, workdir,
            run_out, run_err);
        expect_status(result, 0, "fixture8-reversed-exit-0");
        const std::string& reversed_json = result.out;
        const RunResult original = run_cli(
            {"--fixture", fixture_path.string(), "--format", "json"}, workdir,
            run_out, run_err);
        expect_status(original, 0, "fixture8-reversed-baseline");
        constexpr std::string_view kShaKey = "\"input_sha256\":\"";
        const std::size_t sha_at = reversed_json.find(kShaKey);
        CHECK_MSG(sha_at != std::string::npos, "fixture8-reversed-has-sha-field");
        std::string stripped_reversed = reversed_json.substr(0, sha_at + kShaKey.size());
        stripped_reversed += "<INPUT-SHA>";
        stripped_reversed += reversed_json.substr(sha_at + kShaKey.size() + 64);
        const std::size_t sha_at_orig = original.out.find(kShaKey);
        std::string stripped_original = original.out.substr(0, sha_at_orig + kShaKey.size());
        stripped_original += "<INPUT-SHA>";
        stripped_original += original.out.substr(sha_at_orig + kShaKey.size() + 64);
        CHECK_MSG(stripped_reversed == stripped_original,
                  "fixture8-reversed-identical-except-input-identity");
        // The input bytes genuinely differ (so the sha fields MUST differ).
        const std::string reversed_sha =
            string_after(reversed_json, sha_at, "input_sha256");
        const std::string original_sha =
            string_after(original.out, sha_at_orig, "input_sha256");
        CHECK_MSG(reversed_sha != original_sha,
                  "fixture8-reversed-sha-differs");
        // input_bytes unchanged (same row set).
        CHECK_MSG(token_after(reversed_json, 0, "input_bytes") ==
                      token_after(original.out, 0, "input_bytes"),
                  "fixture8-reversed-bytes-count-unchanged");
    }
    // 11c. Excluded-host identifier in fixture mode: exit 0, zero drafts.
    {
        const RunResult result = run_cli(
            {"--fixture", fixture_path.string(), "--system",
             "2MASS J16262785-2625152", "--format", "json"},
            workdir, run_out, run_err);
        expect_status(result, 0, "fixture8-excluded-host-exit-0");
        expect_needle(result.out, "\"drafts\":[]", "fixture8-excluded-zero-drafts");
    }
    // 11d. Non-ASCII hostname fixture: the class is rejected by selection
    // (R2); --system on it reports the rejection reason (exit 2) even though
    // selection itself fails closed; --system on the reserved class reports
    // the fail-closed selection error (exit 3).
    {
        std::vector<std::vector<std::string>> rows;
        for (const std::vector<std::string>& row : snapshot.rows) {
            if (row[static_cast<std::size_t>(hostname_col)] == "Kepler-1007") {
                rows.push_back(row);
                break;
            }
        }
        std::vector<std::string> non_ascii = rows.front();
        non_ascii[static_cast<std::size_t>(hostname_col)] =
            "Kepler-\xc3\xa9"
            "1007"; // 'é' — non-ASCII class designation
        non_ascii[static_cast<std::size_t>(pl_name_col)] = "Kepler-1007 c";
        rows.push_back(non_ascii);
        const std::filesystem::path path = workdir / "non-ascii.csv";
        write_fixture(path, snapshot, rows);
        const RunResult rejected_class = run_cli(
            {"--fixture", path.string(), "--system", "Kepler-\xc3\xa9"
                                                      "1007",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(rejected_class, 2, "non-ascii-system-exit-2");
        expect_needle(rejected_class.err, "non_ascii_designation",
                      "non-ascii-rejection-reason");
        expect_needle(rejected_class.err, "Kepler-\xc3\xa9"
                                          "1007",
                      "non-ascii-hostname-named");
        const RunResult reserved = run_cli(
            {"--fixture", path.string(), "--system", "Kepler-1007",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(reserved, 3, "non-ascii-reserved-exit-3");
        expect_needle(reserved.err, "insufficient_eligible_hosts",
                      "non-ascii-fail-closed-reason");
    }
    // 11e. Malformed/out-of-range values: property rejections surface as
    // malformed observed-input states — never silently dropped.
    {
        std::vector<std::vector<std::string>> rows;
        for (const std::vector<std::string>& row : snapshot.rows) {
            if (row[static_cast<std::size_t>(hostname_col)] == "Kepler-1007") {
                rows.push_back(row);
                break;
            }
        }
        std::vector<std::string> malformed_period = rows.front();
        malformed_period[static_cast<std::size_t>(pl_name_col)] =
            "Kepler-1007 c";
        malformed_period[static_cast<std::size_t>(orbper_col)] = "abc";
        malformed_period[static_cast<std::size_t>(orbsmax_col)] = "";
        rows.push_back(malformed_period);
        std::vector<std::string> out_of_range_a = rows.front();
        out_of_range_a[static_cast<std::size_t>(pl_name_col)] =
            "Kepler-1007 d";
        out_of_range_a[static_cast<std::size_t>(orbper_col)] = "";
        out_of_range_a[static_cast<std::size_t>(orbsmax_col)] = "999999";
        rows.push_back(out_of_range_a);
        const std::filesystem::path path = workdir / "malformed-values.csv";
        write_fixture(path, snapshot, rows);
        const RunResult result = run_cli(
            {"--fixture", path.string(), "--system", "Kepler-1007",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(result, 0, "malformed-values-exit-0");
        expect_needle(result.out,
                      "\"property\":\"pl_orbper\",\"state\":\"malformed\"",
                      "malformed-period-state");
        expect_needle(result.out, "malformed_number",
                      "malformed-period-note");
        expect_needle(result.out,
                      "\"property\":\"pl_orbsmax\",\"state\":\"malformed\"",
                      "out-of-range-state");
        expect_needle(result.out, "out_of_bounds", "out-of-range-note");
        expect_needle(result.out, "\"drafts_total\":3",
                      "malformed-values-draft-count");
        expect_needle(result.out, "\"completed\":1", "malformed-values-completed");
        expect_needle(result.out, "\"uncompleted\":2",
                      "malformed-values-uncompleted");
        expect_needle(result.out,
                      "\"planet\":\"Kepler-1007 c\",\"system\":\"Kepler-1007\","
                      "\"state\":\"uncompleted\"",
                      "malformed-period-uncompleted-draft");
        expect_needle(result.out,
                      "\"planet\":\"Kepler-1007 d\",\"system\":\"Kepler-1007\","
                      "\"state\":\"uncompleted\"",
                      "out-of-range-uncompleted-draft");
    }

    // ── T12 (§3): identifier resolution on the REAL pinned snapshot ──────
    {
        CHECK_MSG(!facts.budget_class.empty(),
                  "a valid class beyond the selection budget exists");
        // Unknown system / planet: exit 2 with reason.
        const RunResult unknown_system = run_cli(
            {"--snapshot", snapshot_arg, "--system", "No Such System X",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(unknown_system, 2, "unknown-system-exit-2");
        expect_needle(unknown_system.err, "unknown system 'No Such System X'",
                      "unknown-system-reason");
        const RunResult unknown_planet = run_cli(
            {"--snapshot", snapshot_arg, "--planet", "No Such Planet X",
             "--format", "json"},
            workdir, run_out, run_err);
        expect_status(unknown_planet, 2, "unknown-planet-exit-2");
        expect_needle(unknown_planet.err, "unknown planet 'No Such Planet X'",
                      "unknown-planet-reason");
        // A selection-rejected class: its rejection reason is reported
        // (whether or not selection otherwise succeeded).
        CHECK_MSG(!facts.rejected_hostname_reason.empty(),
                  "the real snapshot carries selection rejections");
        if (!facts.rejected_hostname_reason.empty()) {
            const auto& [hostname, reason] = *facts.rejected_hostname_reason.begin();
            const RunResult rejected = run_cli(
                {"--snapshot", snapshot_arg, "--system", hostname,
                 "--format", "json"},
                workdir, run_out, run_err);
            expect_status(rejected, 2, "rejected-class-exit-2");
            expect_needle(rejected.err, reason, "rejected-class-reason");
            expect_needle(rejected.err, hostname, "rejected-class-hostname");
        }
        // A valid class beyond the selection budget: "not selected (budget)".
        if (!facts.budget_class.empty()) {
            const RunResult budget = run_cli(
                {"--snapshot", snapshot_arg, "--system", facts.budget_class,
                 "--format", "json"},
                workdir, run_out, run_err);
            expect_status(budget, 2, "budget-class-exit-2");
            expect_needle(budget.err, "not selected (budget)",
                          "budget-class-reason");
            expect_needle(budget.err, facts.budget_class,
                          "budget-class-hostname");
        }
    }

    std::cout << "kepler_orbit_preview_acceptance: "
              << (g_checks - g_failures) << "/" << g_checks
              << " checks passed\n";
    if (g_failures == 0) {
        std::cout << "kepler_orbit_preview_acceptance: PASS\n";
    }
    return g_failures == 0 ? 0 : 1;
}