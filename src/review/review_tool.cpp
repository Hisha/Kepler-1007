// kepler1007-orbit-review (K1007-012 Phase 1: scientific review classifier).
//
// READ-ONLY classification vehicle: it issues SELECT statements ONLY, never
// opens a write transaction, and never modifies the database or any draft.
// Its output is the owner-review package:
//
//   1. a versioned review manifest (JSON, every decision `pending`, status
//      UNAPPROVED) keyed by canonical solution_key, carrying the DB-retained
//      apply-batch identity, the policy-document and audit-artifact hashes,
//      the per-solution expected canonical_hash, and the deterministic
//      classification of every orbit_solutions row (REQ-012-002/003/004);
//   2. a Markdown candidate report covering ALL candidates with reason codes
//      and the assignment-mandated named cases (Kepler-1007 b and the three
//      unresolved-mu cases BD-10 3166 b / Kepler-32 b / Kepler-32 c).
//
// Classification is eligibility, NOT approval: no decision field is ever
// filled in by this tool, and activation stays behind the REQ-012-004 gate
// (an owner-approved manifest). Warnings route to review; they are never
// automatic exclusion (K1007-009 policy C §7).
//
// Configuration comes ONLY from KEPLER_DB_* environment variables (names
// reported, values never printed — K1007-002/003 pattern). The connected
// database identity is verified before the first collection query.
//
// Usage:
//   kepler1007-orbit-review --manifest-out <path> --report-out <path>
//       [--audit-json <path>] [--policy-doc <path>] [--snapshot <path>]
//       [--p2-rung-enabled | --p2-rung-disabled]
//
// Exit codes: 0 success; 2 usage; 3 environment/identity failure;
// 4 collection/query failure; 5 output write failure.

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "catalog/importer.hpp"
#include "catalog/sdk_connection.hpp"
#include "catalog/sha256.hpp"
#include "db/db_config.hpp"
#include "review/review_policy.hpp"

#include <hisha/database/mariadb/MariaDbProvider.hpp>

namespace {

using namespace kepler;

constexpr std::string_view kToolName = "kepler1007-orbit-review";

constexpr int kExitUsage = 2;
constexpr int kExitEnv = 3;
constexpr int kExitCollect = 4;
constexpr int kExitWrite = 5;

// Default input locations (repo-root relative; the runbook invokes the tool
// from the repository root). Optional artifacts degrade to null entries with
// a diagnostic rather than failing the run.
constexpr std::string_view kDefaultAuditPath =
    "assignments/K1007-008/evidence/mu-classification.json";
constexpr std::string_view kDefaultPolicyPath =
    "assignments/K1007-012/scientific-activation-policy.md";
constexpr std::string_view kDefaultSnapshotPath =
    "build/catalog-cache/pscomppars-k1007-004.csv";

// The assignment-mandated named cases (REQ-012-002): every one of these
// subjects MUST appear explicitly in the report with its classification.
const std::vector<std::string> kNamedCases = {
    "Kepler-1007 b", "BD-10 3166 b", "Kepler-32 b", "Kepler-32 c",
    "BD+15 2375 b", "BEBOP-4 AB b", "2MASS J01033563-5515561 AB b"};

// ── Small local helpers (same patterns as apply_tool.cpp / preview.cpp) ───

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

std::string json_escape(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (const char c : text) {
        switch (c) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {
                out += "\\u";
                out += "0123456789abcdef"[(c >> 4) & 0xF];
                out += "0123456789abcdef"[c & 0xF];
            } else {
                out += c;
            }
        }
    }
    return out;
}

std::string json_quoted(std::string_view text) {
    return "\"" + json_escape(text) + "\"";
}

std::string json_number(double value) {
    std::ostringstream oss;
    oss << std::setprecision(17) << value;
    return oss.str();
}

std::string json_string_or_null(const std::optional<std::string>& value) {
    return value ? json_quoted(*value) : std::string("null");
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

// Lenient cell readers: the SDK adapter reports BIGINT as Integer, DOUBLE as
// Double and text as Text; numeric columns delivered as text are parsed
// rather than silently dropped (fail-closed would hide collectable data).
std::optional<std::int64_t> cell_int(const catalog::DbValue& value) {
    if (value.kind == catalog::DbValue::Kind::Integer) {
        return value.integer;
    }
    if (value.kind == catalog::DbValue::Kind::Double) {
        return static_cast<std::int64_t>(value.number);
    }
    if (value.kind == catalog::DbValue::Kind::Text && !value.text.empty()) {
        try {
            return std::stoll(value.text);
        } catch (const std::exception&) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

std::optional<double> cell_double(const catalog::DbValue& value) {
    if (value.kind == catalog::DbValue::Kind::Double) {
        return value.number;
    }
    if (value.kind == catalog::DbValue::Kind::Integer) {
        return static_cast<double>(value.integer);
    }
    if (value.kind == catalog::DbValue::Kind::Text && !value.text.empty()) {
        try {
            return std::stod(value.text);
        } catch (const std::exception&) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

std::optional<std::string> cell_text(const catalog::DbValue& value) {
    if (value.kind == catalog::DbValue::Kind::Text) {
        return value.text;
    }
    return std::nullopt;
}

// ── Argument parsing ────────────────────────────────────────────────────────

struct Args {
    std::string manifest_out;
    std::string report_out;
    std::string audit_path = std::string(kDefaultAuditPath);
    std::string policy_path = std::string(kDefaultPolicyPath);
    std::string snapshot_path = std::string(kDefaultSnapshotPath);
    bool p2_rung_enabled{true}; // OD-4 default: P2 rung enabled, flagged
};

void print_usage() {
    std::cerr << "usage: kepler1007-orbit-review --manifest-out <path> "
                 "--report-out <path>\n"
                 "  [--audit-json <path>] [--policy-doc <path>] "
                 "[--snapshot <path>]\n"
                 "  [--p2-rung-enabled | --p2-rung-disabled]\n"
                 "Read-only classification; writes only the two output "
                 "files.\n";
}

int parse_args(int argc, char** argv, Args& out) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg(argv[i]);
        auto next_value = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << kToolName << ": " << name
                          << " requires a value\n";
                std::exit(kExitUsage);
            }
            return argv[++i];
        };
        if (arg == "--manifest-out") {
            out.manifest_out = next_value("--manifest-out");
        } else if (arg == "--report-out") {
            out.report_out = next_value("--report-out");
        } else if (arg == "--audit-json") {
            out.audit_path = next_value("--audit-json");
        } else if (arg == "--policy-doc") {
            out.policy_path = next_value("--policy-doc");
        } else if (arg == "--snapshot") {
            out.snapshot_path = next_value("--snapshot");
        } else if (arg == "--p2-rung-enabled") {
            out.p2_rung_enabled = true;
        } else if (arg == "--p2-rung-disabled") {
            out.p2_rung_enabled = false;
        } else if (arg == "--help" || arg == "-h") {
            print_usage();
            std::exit(0);
        } else {
            std::cerr << kToolName << ": unknown option '" << arg << "'\n";
            print_usage();
            return kExitUsage;
        }
    }
    if (out.manifest_out.empty() || out.report_out.empty()) {
        std::cerr << kToolName
                  << ": --manifest-out and --report-out are required\n";
        print_usage();
        return kExitUsage;
    }
    return 0;
}

// ── Database collection (SELECT only) ──────────────────────────────────────

struct BatchIdentity {
    bool found{false};
    std::string batch_hash;
    std::string manifest_hash;
    std::string batch_state;
    std::string generator_key;
    std::string generator_version;
    std::int64_t seed{0};
    std::string source_key;
    std::string catalog_version;
};

// One collected orbit_solutions row plus its binding enrichment.
struct RawCandidate {
    review::CandidateInput input;
    std::int64_t planet_matches{0};
};

class Collector {
public:
    explicit Collector(catalog::ICatalogConnection& connection)
        : connection_(connection) {}

    bool query(const std::string& sql,
               std::vector<std::vector<catalog::DbValue>>& rows,
               std::string& error_out) {
        return connection_.query(sql, {}, rows, error_out);
    }

    // The single collection query: every solution with provenance counts,
    // frame/phase provenance classes, planet binding and the star aggregate
    // of the bound planet's system. LEFT JOINs keep unbound solutions
    // visible (they classify as binding failures, never silently vanish).
    bool collect_candidates(std::vector<RawCandidate>& out,
                            std::string& error_out) {
        static constexpr const char* kSql =
            "SELECT os.solution_id,"
            "       os.subject_key, os.solution_key, os.coherence_status,"
            "       os.selected_rung, os.lifecycle_status,"
            "       os.semi_major_axis_m, os.eccentricity, os.inclination_deg,"
            "       os.lon_asc_node_deg, os.arg_periapsis_deg,"
            "       os.mean_anomaly_at_epoch_deg, os.epoch_game_us,"
            "       os.mu_m3_s2, os.mu_source, os.canonical_hash,"
            "       (SELECT COUNT(*) FROM orbit_element_provenance p"
            "         WHERE p.solution_id = os.solution_id),"
            "       (SELECT p.provenance_class FROM orbit_element_provenance p"
            "         WHERE p.solution_id = os.solution_id"
            "           AND p.element_key = 'inclination_deg'),"
            "       (SELECT p.reference_frame FROM orbit_element_provenance p"
            "         WHERE p.solution_id = os.solution_id"
            "           AND p.element_key = 'inclination_deg'),"
            "       (SELECT p.provenance_class FROM orbit_element_provenance p"
            "         WHERE p.solution_id = os.solution_id"
            "           AND p.element_key = 'mean_anomaly_at_epoch_deg'),"
            "       pb.body_id, s.star_count, s.star_body_id"
            "  FROM orbit_solutions os"
            "  LEFT JOIN celestial_bodies pb"
            "    ON pb.local_designation = os.subject_key"
            "   AND pb.type_key = 'planet'"
            "  LEFT JOIN (SELECT cb.system_id, COUNT(*) AS star_count,"
            "                    MIN(cb.body_id) AS star_body_id"
            "               FROM celestial_bodies cb"
            "              WHERE cb.type_key = 'star'"
            "              GROUP BY cb.system_id) s"
            "    ON s.system_id = pb.system_id"
            " ORDER BY os.solution_id, pb.body_id";
        std::vector<std::vector<catalog::DbValue>> rows;
        if (!query(kSql, rows, error_out)) {
            return false;
        }
        std::map<std::int64_t, RawCandidate> by_solution;
        for (const auto& row : rows) {
            if (row.size() < 23) {
                error_out = "collection row has " + std::to_string(row.size()) +
                            " cells; expected 23";
                return false;
            }
            const std::int64_t solution_id =
                cell_int(row[0]).value_or(-1);
            auto& entry = by_solution[solution_id];
            if (entry.input.solution_id == 0) {
                entry.input.solution_id = solution_id;
                entry.input.subject_key = cell_text(row[1]).value_or("");
                entry.input.solution_key = cell_text(row[2]).value_or("");
                entry.input.coherence_status =
                    cell_text(row[3]).value_or("");
                entry.input.selected_rung = cell_text(row[4]).value_or("");
                entry.input.lifecycle_status =
                    cell_text(row[5]).value_or("");
                entry.input.semi_major_axis_m = cell_double(row[6]);
                entry.input.eccentricity = cell_double(row[7]);
                entry.input.inclination_deg = cell_double(row[8]);
                entry.input.lon_asc_node_deg = cell_double(row[9]);
                entry.input.arg_periapsis_deg = cell_double(row[10]);
                entry.input.mean_anomaly_at_epoch_deg = cell_double(row[11]);
                entry.input.epoch_game_us = cell_int(row[12]);
                entry.input.mu_m3_s2 = cell_double(row[13]);
                entry.input.mu_source = cell_text(row[14]);
                entry.input.canonical_hash = cell_text(row[15]).value_or("");
                entry.input.provenance_rows =
                    cell_int(row[16]).value_or(0);
                entry.input.inclination_provenance_class = cell_text(row[17]);
                entry.input.inclination_reference_frame = cell_text(row[18]);
                entry.input.mean_anomaly_provenance_class = cell_text(row[19]);
            }
            const auto planet_body = cell_int(row[20]);
            if (planet_body) {
                if (entry.planet_matches == 0) {
                    entry.input.planet_body_id = *planet_body;
                }
                ++entry.planet_matches;
            }
            const auto star_count = cell_int(row[21]);
            entry.input.star_count = star_count.value_or(0);
            const auto star_body = cell_int(row[22]);
            if (star_count.value_or(0) == 1 && star_body) {
                entry.input.star_body_id = *star_body;
            }
        }
        for (auto& pair : by_solution) {
            auto& entry = pair.second;
            entry.input.planet_body_matches = entry.planet_matches;
            out.push_back(std::move(entry));
        }
        return true;
    }

    bool collect_warnings(std::map<std::int64_t, std::vector<review::CandidateWarning>>&
                              out,
                          std::string& error_out) {
        static constexpr const char* kSql =
            "SELECT solution_id, warning_code, inputs_summary"
            "  FROM orbit_scientific_warnings"
            " ORDER BY solution_id, warning_code";
        std::vector<std::vector<catalog::DbValue>> rows;
        if (!query(kSql, rows, error_out)) {
            return false;
        }
        for (const auto& row : rows) {
            if (row.size() < 3) {
                error_out = "warning row has " + std::to_string(row.size()) +
                            " cells; expected 3";
                return false;
            }
            review::CandidateWarning warning;
            warning.code = cell_text(row[1]).value_or("");
            warning.inputs_summary = cell_text(row[2]);
            out[cell_int(row[0]).value_or(0)].push_back(std::move(warning));
        }
        return true;
    }

    bool collect_batch_identity(BatchIdentity& out, std::string& error_out) {
        static constexpr const char* kSql =
            "SELECT b.batch_hash, b.manifest_hash, b.state,"
            "       g.generator_key, g.generator_version, g.seed"
            "  FROM orbit_apply_batches b"
            "  JOIN generation_runs g ON g.run_id = b.generation_run_id"
            " ORDER BY b.batch_id";
        std::vector<std::vector<catalog::DbValue>> rows;
        if (!query(kSql, rows, error_out)) {
            return false;
        }
        if (!rows.empty() && rows[0].size() >= 6) {
            out.found = true;
            out.batch_hash = cell_text(rows[0][0]).value_or("");
            out.manifest_hash = cell_text(rows[0][1]).value_or("");
            out.batch_state = cell_text(rows[0][2]).value_or("");
            out.generator_key = cell_text(rows[0][3]).value_or("");
            out.generator_version = cell_text(rows[0][4]).value_or("");
            out.seed = cell_int(rows[0][5]).value_or(0);
        }
        static constexpr const char* kSourceSql =
            "SELECT source_key, catalog_version FROM catalog_sources"
            " ORDER BY source_id";
        std::vector<std::vector<catalog::DbValue>> source_rows;
        if (!query(kSourceSql, source_rows, error_out)) {
            return false;
        }
        if (!source_rows.empty() && source_rows[0].size() >= 2) {
            out.source_key = cell_text(source_rows[0][0]).value_or("");
            out.catalog_version = cell_text(source_rows[0][1]).value_or("");
        }
        return true;
    }

private:
    catalog::ICatalogConnection& connection_;
};

// ── Artifact hashing (optional enrichment inputs) ──────────────────────────

struct ArtifactIdentity {
    bool present{false};
    std::string path;
    std::string sha256;
    std::size_t bytes{0};
    std::string note; // why absent, when present == false
};

ArtifactIdentity hash_artifact(const std::string& path,
                               std::string& note_out) {
    ArtifactIdentity identity;
    identity.path = path;
    std::string text;
    if (!read_file(path, text, note_out)) {
        identity.note = note_out;
        return identity;
    }
    identity.present = true;
    identity.sha256 = catalog::Sha256::hex_of(text);
    identity.bytes = text.size();
    return identity;
}

// ── Manifest / report rendering ────────────────────────────────────────────

struct ClassifiedCandidate {
    review::CandidateInput input;
    review::CandidateResult result;
};

struct Counts {
    std::size_t total{0};
    std::map<review::Classification, std::size_t> by_classification;
};

std::string codes_csv(const std::vector<std::string>& codes) {
    std::string out;
    for (std::size_t i = 0; i < codes.size(); ++i) {
        if (i != 0) {
            out += ',';
        }
        out += codes[i];
    }
    return out;
}

std::string build_manifest_json(
    const Args& args, const std::vector<ClassifiedCandidate>& candidates,
    const BatchIdentity& batch, const ArtifactIdentity& policy,
    const ArtifactIdentity& audit, const ArtifactIdentity& snapshot,
    std::size_t audit_pairs) {
    std::ostringstream out;
    out << "{\n";
    out << "  \"manifest_version\": 1,\n";
    out << "  \"assignment\": \"K1007-012\",\n";
    out << "  \"status\": \"UNAPPROVED\",\n";
    out << "  \"note\": \"Every decision is pending owner scientific review. "
           "Classification is scientific eligibility, not approval; "
           "activation requires owner-approved decisions in this manifest "
           "(REQ-012-004). This tool never activates anything.\",\n";
    out << "  \"policy_document\": {\"path\": " << json_quoted(policy.path)
        << ", \"sha256\": " << json_quoted(policy.sha256);
    if (policy.present) {
        out << "},\n";
    } else {
        out << ", \"note\": " << json_quoted(policy.note) << "},\n";
    }
    out << "  \"audit_artifact\": {\"path\": " << json_quoted(audit.path)
        << ", \"sha256\": " << json_quoted(audit.sha256)
        << ", \"pairs\": " << audit_pairs;
    if (audit.present) {
        out << "},\n";
    } else {
        out << ", \"note\": " << json_quoted(audit.note) << "},\n";
    }
    out << "  \"snapshot\": {\"path\": " << json_quoted(snapshot.path)
        << ", \"sha256\": " << json_quoted(snapshot.sha256)
        << ", \"bytes\": " << snapshot.bytes;
    if (snapshot.present) {
        out << "},\n";
    } else {
        out << ", \"note\": " << json_quoted(snapshot.note) << "},\n";
    }
    out << "  \"database\": {\"name\": \""
        << db::kDevelopmentDatabaseName << "\", \"pre_live\": true},\n";
    if (batch.found) {
        out << "  \"apply_batch\": {\"batch_hash\": "
            << json_quoted(batch.batch_hash) << ", \"manifest_hash\": "
            << json_quoted(batch.manifest_hash) << ", \"state\": "
            << json_quoted(batch.batch_state) << ", \"generator\": {\"key\": "
            << json_quoted(batch.generator_key) << ", \"version\": "
            << json_quoted(batch.generator_version) << ", \"seed\": "
            << batch.seed << "}, \"catalog\": {\"source_key\": "
            << json_quoted(batch.source_key) << ", \"version\": "
            << json_quoted(batch.catalog_version) << "}},\n";
    } else {
        out << "  \"apply_batch\": null,\n";
    }
    out << "  \"p2_rung_enabled\": " << (args.p2_rung_enabled ? "true" : "false")
        << ",\n";

    Counts counts;
    counts.total = candidates.size();
    for (const auto& candidate : candidates) {
        ++counts.by_classification[candidate.result.classification];
    }
    out << "  \"counts\": {\"total\": " << counts.total
        << ", \"activatable\": " << counts.by_classification[review::Classification::Activatable]
        << ", \"review_required\": " << counts.by_classification[review::Classification::ReviewRequired]
        << ", \"deferred\": " << counts.by_classification[review::Classification::Deferred]
        << ", \"rejected\": " << counts.by_classification[review::Classification::Rejected]
        << ", \"excluded\": " << counts.by_classification[review::Classification::Excluded]
        << "},\n";

    // Deterministic state identity: sha256 over the sorted per-candidate
    // (solution_key | canonical_hash | classification | reason codes) lines.
    // Reproducibility check for rebuild replay: the same DB state + policy
    // inputs always produce the same state_hash.
    catalog::Sha256 state_hasher;
    std::string state_text;
    for (const auto& candidate : candidates) {
        state_text += candidate.input.solution_key;
        state_text += '|';
        state_text += candidate.input.canonical_hash;
        state_text += '|';
        state_text += review::to_string(candidate.result.classification);
        state_text += '|';
        state_text += codes_csv(candidate.result.reason_codes);
        state_text += '\n';
    }
    state_hasher.update(state_text.data(), state_text.size());
    out << "  \"state_hash\": \"" << state_hasher.hex_digest() << "\",\n";

    out << "  \"candidates\": [\n";
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const auto& candidate = candidates[i];
        out << "    {\n";
        out << "      \"solution_key\": "
            << json_quoted(candidate.input.solution_key) << ",\n";
        out << "      \"subject_key\": "
            << json_quoted(candidate.input.subject_key) << ",\n";
        out << "      \"expected_canonical_hash\": "
            << json_quoted(candidate.input.canonical_hash) << ",\n";
        out << "      \"classification\": \""
            << review::to_string(candidate.result.classification) << "\",\n";
        out << "      \"reason_codes\": [";
        for (std::size_t j = 0; j < candidate.result.reason_codes.size();
             ++j) {
            out << (j == 0 ? "" : ", ")
                << json_quoted(candidate.result.reason_codes[j]);
        }
        out << "],\n";
        out << "      \"diagnostics\": [";
        for (std::size_t j = 0; j < candidate.result.diagnostics.size(); ++j) {
            out << (j == 0 ? "" : ", ")
                << json_quoted(candidate.result.diagnostics[j]);
        }
        out << "],\n";
        out << "      \"audit_class\": "
            << json_string_or_null(candidate.input.audit_class) << ",\n";
        out << "      \"decision\": \"pending\",\n";
        out << "      \"decision_note\": \"\"\n";
        out << "    }" << (i + 1 < candidates.size() ? "," : "") << '\n';
    }
    out << "  ]\n";
    out << "}\n";
    return out.str();
}

std::string build_report_markdown(
    const Args& args, const std::vector<ClassifiedCandidate>& candidates,
    const BatchIdentity& batch, const ArtifactIdentity& policy,
    const ArtifactIdentity& audit, const ArtifactIdentity& snapshot,
    std::size_t audit_pairs) {
    Counts counts;
    counts.total = candidates.size();
    for (const auto& candidate : candidates) {
        ++counts.by_classification[candidate.result.classification];
    }

    std::ostringstream out;
    out << "# K1007-012 — Orbit review candidates (owner-review package)\n\n"
        << "Status: **UNAPPROVED** — every decision is `pending` owner "
        "scientific\n"
        << "review. Classification is scientific eligibility, not approval; "
        "activation\n"
        << "requires approved decisions recorded in "
        "`evidence/review-manifest-v1.json`\n"
        << "(REQ-012-004). This report was produced by the read-only "
        "classifier\n"
        << "`kepler1007-orbit-review`; it activates nothing and modifies no "
        "draft.\n\n";
    out << "Inputs: policy `" << policy.path << "`"
        << (policy.present ? " (sha256 `" + policy.sha256 + "`)"
                           : " (MISSING: " + policy.note + ")");
    out << "\n\nAudit artifact `" << audit.path << "`"
        << (audit.present
                ? " (sha256 `" + audit.sha256 + "`, " +
                      std::to_string(audit_pairs) + " pairs)"
                : " (absent: " + audit.note + ")");
    out << "\n\n";

    out << "## Summary\n\n"
        << "| Classification | Count |\n|---|---|\n";
    out << "| activatable | "
        << counts.by_classification[review::Classification::Activatable]
        << " |\n";
    out << "| review_required | "
        << counts.by_classification[review::Classification::ReviewRequired]
        << " |\n";
    out << "| deferred | "
        << counts.by_classification[review::Classification::Deferred]
        << " |\n";
    out << "| rejected | "
        << counts.by_classification[review::Classification::Rejected]
        << " |\n";
    out << "| excluded | "
        << counts.by_classification[review::Classification::Excluded]
        << " |\n";
    out << "| **total** | " << counts.total << " |\n\n";
    if (batch.found) {
        out << "DB apply-batch identity: `" << batch.batch_hash << "` ("
            << batch.batch_state << "), manifest `" << batch.manifest_hash
            << "`, generator " << batch.generator_key << ' '
            << batch.generator_version << " seed " << batch.seed << ", "
            << "catalog " << batch.source_key << ' ' << batch.catalog_version
            << ".\n\n";
    }
    out << "P2 rung " << (args.p2_rung_enabled ? "enabled" : "disabled")
        << " for this run (OD-4 default: enabled, flagged).\n\n";

    // ── Named-case coverage (REQ-012-002) ──────────────────────────────────
    out << "## Named-case coverage (REQ-012-002)\n\n"
        << "Every assignment-mandated named case must appear below with its "
        "classification.\n"
        << "A `MISSING` row is a defect, not a classification.\n\n"
        << "| Subject | Classification | Reason codes | Audit class |\n"
        << "|---|---|---|---|\n";
    for (const std::string& named : kNamedCases) {
        const ClassifiedCandidate* found = nullptr;
        for (const auto& candidate : candidates) {
            if (candidate.input.subject_key == named) {
                found = &candidate;
                break;
            }
        }
        if (found) {
            out << "| " << named << " | "
                << review::to_string(found->result.classification) << " | "
                << codes_csv(found->result.reason_codes) << " | "
                << found->input.audit_class.value_or("—") << " |\n";
        } else {
            out << "| " << named << " | **MISSING — defect** | — | — |\n";
        }
    }
    out << '\n';

    // ── Detail for every non-clean candidate ───────────────────────────────
    out << "## Candidates requiring owner attention\n\n";
    bool any_attention = false;
    for (const auto& candidate : candidates) {
        if (candidate.result.classification ==
            review::Classification::Activatable) {
            continue;
        }
        any_attention = true;
        out << "### " << candidate.input.subject_key << "\n\n"
            << "- solution_key: `" << candidate.input.solution_key << "`\n"
            << "- expected_canonical_hash: `" << candidate.input.canonical_hash
            << "`\n"
            << "- classification: **"
            << review::to_string(candidate.result.classification) << "**\n"
            << "- reason codes: `" << codes_csv(candidate.result.reason_codes)
            << "`\n"
            << "- rung: " << candidate.input.selected_rung
            << ", coherence: " << candidate.input.coherence_status;
        if (candidate.input.audit_class) {
            out << ", audit class: `" << *candidate.input.audit_class << '`';
        }
        out << "\n";
        for (const std::string& diagnostic : candidate.result.diagnostics) {
            out << "- diagnostic: " << diagnostic << "\n";
        }
        for (const review::CandidateWarning& warning :
             candidate.input.warnings) {
            out << "- warning: `" << warning.code << '`';
            if (warning.inputs_summary) {
                out << " — " << *warning.inputs_summary;
            }
            out << "\n";
        }
        out << "\n";
    }
    if (!any_attention) {
        out << "None — every candidate classified `activatable` "
               "(still not approved).\n\n";
    }

    // ── Full candidate table ────────────────────────────────────────────────
    out << "## All candidates (" << counts.total << ")\n\n"
        << "| Subject | Classification | Reason codes | Audit class | "
        << "Decision |\n|---|---|---|---|---|\n";
    for (const auto& candidate : candidates) {
        out << "| " << candidate.input.subject_key << " | "
            << review::to_string(candidate.result.classification) << " | "
            << codes_csv(candidate.result.reason_codes) << " | "
            << candidate.input.audit_class.value_or("—") << " | pending |\n";
    }
    out << '\n';
    return out.str();
}

bool write_file(const std::string& path, const std::string& content,
                std::string& error_out) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        error_out = "cannot open '" + path + "' for writing";
        return false;
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    if (!out) {
        error_out = "write failed for '" + path + "'";
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    Args args;
    if (const int usage = parse_args(argc, argv, args); usage != 0) {
        return usage;
    }

    // ── Environment FIRST (names only, never values) ───────────────────────
    const auto names = db::development_env_names();
    const auto missing = db::missing_required_env(names);
    if (!missing.empty()) {
        std::cerr << kToolName << ": missing required environment "
                     "variable(s):";
        for (const std::string& name : missing) {
            std::cerr << ' ' << name;
        }
        std::cerr << '\n';
        return kExitEnv;
    }
    std::string options_error;
    auto options = db::connection_options_from_env(names, options_error);
    if (!options) {
        std::cerr << kToolName << ": " << options_error << '\n';
        return kExitEnv;
    }

    // ── Read-only connection through the installed MariaDB provider ────────
    db::EnvironmentCredentialSource credentials(names.password);
    auto factory = hisha::database::mariadb::create_factory();
    auto connection_result =
        factory->connect(*options, hisha::database::DatabaseLimits{},
                         credentials);
    if (!connection_result) {
        std::cerr << kToolName << ": connect failed: "
                  << sdk_error_text(connection_result.error()) << '\n';
        return kExitEnv;
    }
    auto connection = std::move(connection_result).value();

    // Verify the connected database identity BEFORE any collection query.
    catalog::SdkCatalogConnection adapter(*connection);
    std::vector<std::vector<catalog::DbValue>> name_rows;
    std::string verify_error;
    if (!adapter.query("SELECT DATABASE()", {}, name_rows, verify_error) ||
        name_rows.empty() || name_rows[0].empty() ||
        name_rows[0][0].kind != catalog::DbValue::Kind::Text) {
        std::cerr << kToolName << ": cannot verify connected database: "
                  << verify_error << '\n';
        connection->close();
        return kExitEnv;
    }
    const std::string connected_name = name_rows[0][0].text;
    if (connected_name != options->database ||
        connected_name != db::kDevelopmentDatabaseName) {
        std::cerr << kToolName << ": connected database '" << connected_name
                  << "' is not the configured development database '"
                  << db::kDevelopmentDatabaseName << "'; refusing to "
                     "classify\n";
        connection->close();
        return kExitEnv;
    }

    // ── Collection (SELECT only) ────────────────────────────────────────────
    Collector collector(adapter);
    std::vector<RawCandidate> raw;
    std::map<std::int64_t, std::vector<review::CandidateWarning>> warnings;
    BatchIdentity batch;
    std::string collect_error;
    if (!collector.collect_candidates(raw, collect_error)) {
        std::cerr << kToolName << ": candidate collection failed: "
                  << collect_error << '\n';
        connection->close();
        return kExitCollect;
    }
    if (!collector.collect_warnings(warnings, collect_error)) {
        std::cerr << kToolName << ": warning collection failed: "
                  << collect_error << '\n';
        connection->close();
        return kExitCollect;
    }
    if (!collector.collect_batch_identity(batch, collect_error)) {
        std::cerr << kToolName << ": batch-identity collection failed: "
                  << collect_error << '\n';
        connection->close();
        return kExitCollect;
    }
    connection->close(); // read-only: no transaction was ever opened

    // ── Audit enrichment (optional, pinned read-only artifact) ─────────────
    std::map<std::string, std::string> audit_by_subject;
    std::string audit_note;
    ArtifactIdentity audit = hash_artifact(args.audit_path, audit_note);
    std::size_t audit_pairs = 0;
    if (audit.present) {
        std::string audit_text;
        if (read_file(args.audit_path, audit_text, audit_note)) {
            auto pairs = review::parse_mu_audit_pairs(audit_text);
            audit_pairs = pairs.size();
            for (auto& [planet, classification] : pairs) {
                audit_by_subject[std::move(planet)] = std::move(classification);
            }
        }
    }

    // ── Classification (pure policy module) ────────────────────────────────
    std::vector<ClassifiedCandidate> candidates;
    candidates.reserve(raw.size());
    for (auto& entry : raw) {
        auto warning_it = warnings.find(entry.input.solution_id);
        if (warning_it != warnings.end()) {
            entry.input.warnings = warning_it->second;
        }
        auto audit_it = audit_by_subject.find(entry.input.subject_key);
        if (audit_it != audit_by_subject.end()) {
            entry.input.audit_class = audit_it->second;
        }
        entry.input.p2_rung_enabled = args.p2_rung_enabled;
        // Classify BEFORE moving the input (list-init order would move
        // first and classify the moved-from candidate).
        const review::CandidateResult result =
            review::classify_candidate(entry.input);
        candidates.push_back(
            ClassifiedCandidate{std::move(entry.input), std::move(result)});
    }
    // Deterministic report/manifest order: canonical solution_key.
    std::sort(candidates.begin(), candidates.end(),
              [](const ClassifiedCandidate& left,
                 const ClassifiedCandidate& right) {
                  return left.input.solution_key < right.input.solution_key;
              });

    // ── Outputs ─────────────────────────────────────────────────────────────
    std::string policy_note;
    const ArtifactIdentity policy = hash_artifact(args.policy_path, policy_note);
    std::string snapshot_note;
    const ArtifactIdentity snapshot = hash_artifact(args.snapshot_path, snapshot_note);

    const std::string manifest_json = build_manifest_json(
        args, candidates, batch, policy, audit, snapshot, audit_pairs);
    const std::string report_md = build_report_markdown(
        args, candidates, batch, policy, audit, snapshot, audit_pairs);
    std::string write_error;
    if (!write_file(args.manifest_out, manifest_json, write_error)) {
        std::cerr << kToolName << ": " << write_error << '\n';
        return kExitWrite;
    }
    if (!write_file(args.report_out, report_md, write_error)) {
        std::cerr << kToolName << ": " << write_error << '\n';
        return kExitWrite;
    }

    // ── Summary (stdout) ────────────────────────────────────────────────────
    std::size_t activatable = 0;
    std::size_t review_required = 0;
    std::size_t deferred = 0;
    std::size_t rejected = 0;
    std::size_t excluded = 0;
    for (const auto& candidate : candidates) {
        switch (candidate.result.classification) {
        case review::Classification::Activatable:
            ++activatable;
            break;
        case review::Classification::ReviewRequired:
            ++review_required;
            break;
        case review::Classification::Deferred:
            ++deferred;
            break;
        case review::Classification::Rejected:
            ++rejected;
            break;
        case review::Classification::Excluded:
            ++excluded;
            break;
        }
    }
    std::cout << kToolName << ": classified " << candidates.size()
              << " solution(s) in '" << connected_name << "' (read-only)\n"
              << "activatable: " << activatable << "\n"
              << "review_required: " << review_required << "\n"
              << "deferred: " << deferred << "\n"
              << "rejected: " << rejected << "\n"
              << "excluded: " << excluded << "\n"
              << "manifest: " << args.manifest_out << "\n"
              << "report: " << args.report_out << "\n"
              << "STATUS: UNAPPROVED — every decision pending owner review; "
                 "nothing activated\n";
    return 0;
}
