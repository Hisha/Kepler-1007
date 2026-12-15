// Kepler-1007 deterministic catalog validation test (K1007-004 Phase B).
//
// CTest name: kepler_validation_catalog. ALWAYS registered. Covers the
// assignment §6 automated deterministic test items 1–7 (TST1–TST7):
//
//   TST1  provider query construction, strict CSV/snapshot contract,
//         selection reproducibility from identical snapshot bytes, and the
//         exact 101-system manifest (Kepler-1007 + 100 distinct others);
//   TST2  multi-planet grouping, alias/cross-identification handling and
//         every ambiguous-host rejection rule (R1–R7, reserved slot);
//   TST3  null/missing values, uncertainty (D-ERRSIGN), units, numeric
//         bounds, malformed records, provenance preservation, and the
//         strict timestamp/unit-constant helpers;
//   TST4  retry limits, exponential backoff, jitter bounds, Retry-After
//         integer/HTTP-date handling, 429/503, transport failure/timeout
//         and response-size caps with a mocked transport, deterministic
//         sleeper/clock and deterministic jitter;
//   TST5  cache-hit behavior, interrupted-download (resume) handling and
//         safe checksum validation (including SHA-256 NIST vectors and
//         cache tamper detection);
//   TST6  dry-run performs no DB writes; the initialization preflight
//         refuses an incorrect database identity, schema/migration/seed
//         deviation, or a populated catalog ("already initialized");
//         no credential-like material in any executed statement;
//   TST7  one-time initialization: first run creates everything inside
//         one all-or-nothing transaction, a second init is refused with
//         zero changes and no transaction, rollback on error, fault
//         injection, and no fabricated game-ready orbits.
//
// No database, no network, no environment dependency: the import engine
// runs against an in-memory fake connection (FakeCatalogConnection) and
// the fetch layer against scripted transports. sdk_connection.cpp is
// compiled into this target for type-checking only and is never invoked
// (same pattern as kepler_validation_orbit_rules).
//
// All checks are explicit result inspections (no assert) and remain
// active in Release.

#include "catalog/csv_parser.hpp"
#include "catalog/http_fetch.hpp"
#include "catalog/importer.hpp"
#include "catalog/manifest.hpp"
#include "catalog/normalize.hpp"
#include "catalog/selection.hpp"
#include "catalog/sha256.hpp"
#include "catalog/snapshot.hpp"
#include "catalog/tap_query.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace kepler::catalog;

int g_checks = 0;
int g_failures = 0;

void record_check(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

#define CHECK(cond) record_check(static_cast<bool>(cond), #cond)
#define CHECK_MSG(cond, msg) record_check(static_cast<bool>(cond), msg)

// ── Fixture helpers ────────────────────────────────────────────────────────

std::vector<std::string> snapshot_columns() {
    std::vector<std::string> columns;
    columns.reserve(kSnapshotColumns().size());
    for (const auto& column : kSnapshotColumns()) {
        columns.push_back(std::string(column));
    }
    return columns;
}

using Overrides = std::map<std::string, std::string>;

std::vector<std::string> make_row(const std::string& hostname,
                                  const std::string& pl_name,
                                  const Overrides& overrides = {}) {
    std::vector<std::string> row(kSnapshotColumns().size(), std::string());
    const auto columns = snapshot_columns();
    row[0] = hostname;
    row[1] = pl_name;
    for (const auto& [key, value] : overrides) {
        const auto it = std::find(columns.begin(), columns.end(), key);
        if (it != columns.end()) {
            row[static_cast<std::size_t>(it - columns.begin())] = value;
        }
    }
    return row;
}

Snapshot make_snapshot(std::vector<std::vector<std::string>> rows) {
    Snapshot snapshot;
    snapshot.columns = snapshot_columns();
    snapshot.rows = std::move(rows);
    return snapshot;
}

// Joins fields with commas (fixture fields never contain separators) and
// terminates every record with LF.
std::string rows_to_csv(const std::vector<std::vector<std::string>>& rows) {
    std::ostringstream out;
    for (const auto& row : rows) {
        for (std::size_t i = 0; i < row.size(); ++i) {
            if (i > 0) {
                out << ',';
            }
            out << row[i];
        }
        out << '\n';
    }
    return out.str();
}

std::string csv_of(const std::vector<std::string>& header,
                   const std::vector<std::vector<std::string>>& rows) {
    std::vector<std::vector<std::string>> all;
    all.push_back(header);
    all.insert(all.end(), rows.begin(), rows.end());
    return rows_to_csv(all);
}

std::string csv_of(const std::vector<std::string_view>& header,
                   const std::vector<std::vector<std::string>>& rows) {
    std::vector<std::vector<std::string>> all;
    all.reserve(rows.size() + 1);
    all.emplace_back(header.begin(), header.end());
    all.insert(all.end(), rows.begin(), rows.end());
    return rows_to_csv(all);
}

bool contains(const std::vector<std::string>& haystack,
              const std::string& needle) {
    return std::find(haystack.begin(), haystack.end(), needle) !=
           haystack.end();
}

std::vector<std::string> split_lines(std::string text) {
    std::vector<std::string> lines;
    std::istringstream stream(std::move(text));
    std::string line;
    while (std::getline(stream, line)) {
        lines.push_back(line);
    }
    return lines;
}

// ── TST5 (part 1): SHA-256 NIST vectors ───────────────────────────────────

void test_sha256_nist_vectors() {
    CHECK_MSG(Sha256::hex_of("") ==
                  "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991"
                  "b7852b855",
              "SHA-256 of the empty string matches the NIST vector");
    CHECK_MSG(Sha256::hex_of("abc") ==
                  "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff6"
                  "1f20015ad",
              "SHA-256 of \"abc\" matches the NIST vector");
    CHECK_MSG(
        Sha256::hex_of("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmn"
                       "omnopnopq") ==
            "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db"
            "06c1",
        "SHA-256 of the 56-byte string matches the NIST vector");
    const std::string million_a(1000000, 'a');
    CHECK_MSG(Sha256::hex_of(million_a) ==
                  "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39"
                  "ccc7112cd0",
              "SHA-256 of one million 'a' matches the NIST vector");
    // Incremental update() must agree with the one-shot helper.
    Sha256 incremental;
    incremental.update("abc", 3);
    CHECK_MSG(incremental.hex_digest() ==
                  Sha256::hex_of("abc"),
              "Incremental SHA-256 update matches the one-shot digest");
}

// ── TST1 (part 1): TAP query construction + URL pinning ───────────────────

void test_tap_query_construction() {
    CHECK_MSG(kTapSyncEndpoint ==
                  "https://exoplanetarchive.ipac.caltech.edu/TAP/sync",
              "TAP sync endpoint is pinned to the NASA Exoplanet Archive");
    CHECK_MSG(build_precount_query() == "select count(*) from pscomppars",
              "Pre-count query is pinned");
    const std::string snapshot_query = build_snapshot_query();
    CHECK_MSG(snapshot_query.rfind("select ", 0) == 0,
              "Snapshot query starts with SELECT");
    CHECK_MSG(snapshot_query.find(" from pscomppars order by pl_name asc") !=
                  std::string::npos,
              "Snapshot query pins the table and the stable total order");
    CHECK_MSG(snapshot_query.find("select *") == std::string::npos,
              "Snapshot query never uses SELECT *");
    // Every pinned column appears exactly once, in pinned order.
    std::size_t cursor = 0;
    bool ordered = true;
    for (const auto& column : kSnapshotColumns()) {
        const std::size_t found = snapshot_query.find(std::string(column),
                                                      cursor);
        if (found == std::string::npos) {
            ordered = false;
            break;
        }
        cursor = found + column.size();
    }
    CHECK_MSG(ordered, "All pinned columns appear in order");
    // ASCII-only, single line (meta serialization requirement).
    CHECK_MSG(snapshot_query.find('\n') == std::string::npos &&
                  snapshot_query.find('\r') == std::string::npos,
              "Snapshot query is a single ASCII line");

    CHECK_MSG(url_encode("a b&c=d/e%f~z-_.X") ==
                  "a%20b%26c%3Dd%2Fe%25f~z-_.X",
              "url_encode passes the RFC 3986 unreserved set and escapes "
              "everything else");
    const std::string url = build_tap_url(kTapSyncEndpoint, snapshot_query);
    CHECK_MSG(url ==
                  std::string(kTapSyncEndpoint) + "?query=" +
                      url_encode(snapshot_query) + "&format=csv",
              "TAP URL is <endpoint>?query=<encoded>&format=csv");
    CHECK_MSG(url.find(' ') == std::string::npos,
              "The built URL contains no raw spaces");
}

// ── TST1 (part 1): strict CSV / snapshot contract ─────────────────────────

void test_csv_contract() {
    const auto columns = kSnapshotColumns();

    // Well-formed minimal snapshot (identity columns only matter).
    std::vector<std::vector<std::string>> rows = {
        make_row("Kepler-1007", "Kepler-1007 b"),
        make_row("Kepler-1007", "Kepler-1007 c")};
    Snapshot snapshot;
    std::string error;
    CHECK_MSG(parse_snapshot_csv(csv_of(columns, rows), columns,
                                 static_cast<long long>(rows.size()),
                                 snapshot, error),
              "Valid snapshot parses and validates");
    CHECK_MSG(snapshot.rows.size() == 2 && snapshot.columns.size() ==
                                          kSnapshotColumns().size(),
              "Validated snapshot carries header + rows");

    // Header drift fails closed.
    std::vector<std::string> bad_header(columns.begin(), columns.end());
    std::swap(bad_header[0], bad_header[1]);
    CHECK_MSG(!parse_snapshot_csv(csv_of(bad_header, rows), columns,
                                  static_cast<long long>(rows.size()),
                                  snapshot, error),
              "Header column drift fails closed");
    CHECK_MSG(error.find("header column") != std::string::npos,
              "Header drift error names the column");

    // Row field-count mismatch fails closed.
    std::vector<std::vector<std::string>> short_row = rows;
    short_row[1].pop_back();
    CHECK_MSG(!parse_snapshot_csv(csv_of(columns, short_row), columns,
                                  static_cast<long long>(short_row.size()),
                                  snapshot, error),
              "Short row fails closed");

    // Duplicate pl_name fails closed (total order ⇒ snapshot inconsistency).
    std::vector<std::vector<std::string>> dup = rows;
    dup[1][1] = "Kepler-1007 b";
    CHECK_MSG(!parse_snapshot_csv(csv_of(columns, dup), columns,
                                  static_cast<long long>(dup.size()),
                                  snapshot, error),
              "Duplicate pl_name fails closed");

    // Empty mandatory identity fails closed.
    std::vector<std::vector<std::string>> no_hostname = rows;
    no_hostname[0][0].clear();
    CHECK_MSG(!parse_snapshot_csv(csv_of(columns, no_hostname), columns,
                                  static_cast<long long>(no_hostname.size()),
                                  snapshot, error),
              "Empty hostname fails closed");
    std::vector<std::vector<std::string>> no_pl_name = rows;
    no_pl_name[0][1].clear();
    CHECK_MSG(!parse_snapshot_csv(csv_of(columns, no_pl_name), columns,
                                  static_cast<long long>(no_pl_name.size()),
                                  snapshot, error),
              "Empty pl_name fails closed");

    // Pre-count mismatch fails closed.
    CHECK_MSG(!parse_snapshot_csv(csv_of(columns, rows), columns,
                                  static_cast<long long>(rows.size()) + 1,
                                  snapshot, error),
              "Row-count/pre-count mismatch fails closed");
    CHECK_MSG(parse_snapshot_csv(csv_of(columns, rows), columns, -1, snapshot,
                                 error),
              "Row-count check is skipped for expected_row_count < 0");

    // RFC 4180 core semantics.
    CsvParseResult rfc =
        parse_csv_rfc4180("a,b\r\n\"x,y\",\"he\"\"llo\"\r\n\"line1\nline2\""
                          ",z\r\n");
    CHECK_MSG(rfc.ok && rfc.records.size() == 3,
              "RFC 4180 quoted fields, \"\" escapes and embedded newlines "
              "parse");
    CHECK_MSG(rfc.ok && rfc.records[1][0] == "x,y" &&
                  rfc.records[1][1] == "he\"llo",
              "Quoted field contents are exact");
    CHECK_MSG(rfc.ok && rfc.records[2][0] == "line1\nline2",
              "Embedded newline inside quotes is preserved");
    CHECK_MSG(!parse_csv_rfc4180("a,\"b\r\n").ok,
              "Unterminated quoted field fails closed");
    CHECK_MSG(!parse_csv_rfc4180("a,\"b\"c\r\n").ok,
              "Garbage after a closing quote fails closed");
    CHECK_MSG(!parse_csv_rfc4180("").ok,
              "Empty response body fails closed");
    CHECK_MSG(!parse_csv_rfc4180("a,b\r\n\r\nc,d\r\n").ok,
              "Blank line fails closed (strict RFC 4180)");
    // Header-only body is a valid single record for the parser; the
    // data-record requirement is enforced upstream (selection fails closed
    // when the reserved host is absent).
    CHECK_MSG(parse_csv_rfc4180("a,b\n").ok &&
                  parse_csv_rfc4180("a,b\n").records.size() == 1,
              "Header-only body parses as exactly one header record");

    // Column helpers.
    CHECK_MSG(column_index(snapshot, "pl_name") == 1,
              "column_index finds pinned columns");
    CHECK_MSG(column_index(snapshot, "no_such_column") == -1,
              "column_index returns -1 for unknown columns");
    CHECK_MSG(column_value(snapshot, snapshot.rows[0], "hostname") ==
                  "Kepler-1007",
              "column_value returns the cell");
    CHECK_MSG(column_value(snapshot, snapshot.rows[0], "no_such_column")
                  .empty(),
              "column_value returns empty for unknown columns");
}// ── Fixture builder for host systems ───────────────────────────────────────

struct HostSpec {
    std::string hostname;
    std::size_t planet_count{1};
    long long sy_snum{1};
    long long sy_pnum{-1}; // -1 ⇒ planet_count
    bool tier_c_missing_measurements{false};
    std::map<std::string, std::string> overrides;
};

// Builds a validated Snapshot directly from host specs (bypasses the CSV
// parser; the parser contract is covered separately in test_csv_contract).
// Non-tier-C hosts get explicit pl_rade/pl_bmasse so they do not
// accidentally qualify for tier C (empty measurements ⇒ tier C).
Snapshot build_fixture_snapshot(const std::vector<HostSpec>& hosts) {
    std::vector<std::vector<std::string>> rows;
    for (const HostSpec& spec : hosts) {
        const long long pnum = spec.sy_pnum >= 0
                                   ? spec.sy_pnum
                                   : static_cast<long long>(spec.planet_count);
        for (std::size_t i = 0; i < spec.planet_count; ++i) {
            Overrides overrides = spec.overrides;
            overrides["sy_snum"] = std::to_string(spec.sy_snum);
            overrides["sy_pnum"] = std::to_string(pnum);
            if (!spec.tier_c_missing_measurements) {
                overrides["pl_rade"] = "1.5";
                overrides["pl_bmasse"] = "2.0";
            } else if (i == 0) {
                overrides["pl_rade"] = std::string();
                overrides["pl_bmasse"] = std::string();
            } else {
                overrides["pl_rade"] = "1.5";
                overrides["pl_bmasse"] = "2.0";
            }
            const std::string pl_name =
                spec.hostname + " " + std::string(1, static_cast<char>('b' + i));
            rows.push_back(make_row(spec.hostname, pl_name, overrides));
        }
    }
    return make_snapshot(std::move(rows));
}

CacheMetadata fixture_meta() {
    CacheMetadata meta;
    meta.endpoint = kTapSyncEndpoint;
    meta.url = std::string(kTapSyncEndpoint) + "?query=fixed&format=csv";
    meta.query = build_snapshot_query();
    meta.retrieved_utc = "20261214T101530Z";
    meta.sha256 = Sha256::hex_of("fixture-body");
    meta.byte_count = 12;
    meta.row_count = 0;
    meta.precount = 0;
    return meta;
}

// ── TST1: reproducibility, reserved slot, 101-system manifest ─────────────

void test_selection_101_reproducible() {
    std::vector<HostSpec> hosts;
    hosts.push_back(HostSpec{"Kepler-1007", 2, 1, 2});
    for (int i = 0; i < 100; ++i) {
        char name[16];
        std::snprintf(name, sizeof(name), "Host-%03d", i);
        hosts.push_back(HostSpec{name, 1, 1, 1});
    }
    const Snapshot snapshot = build_fixture_snapshot(hosts);

    const SelectionResult first = select_systems(snapshot, 101);
    CHECK_MSG(first.ok, "101-host fixture selects successfully");
    if (!first.ok) {
        std::cerr << "  detail: " << first.error << '\n';
        return;
    }
    CHECK_MSG(first.systems.size() == 101,
              "exactly 101 systems selected (reserved + 100)");
    CHECK_MSG(first.systems[0].hostname == "Kepler-1007" &&
                  first.systems[0].tier == "reserved",
              "slot 0 is the reserved Kepler-1007");

    std::set<std::string> hostnames;
    for (const SelectedSystem& system : first.systems) {
        hostnames.insert(system.hostname);
        CHECK_MSG(!system.planets.empty(),
                  "every selected system has at least one planet");
        bool sorted = true;
        for (std::size_t i = 1; i < system.planets.size(); ++i) {
            if (system.planets[i].pl_name < system.planets[i - 1].pl_name) {
                sorted = false;
            }
        }
        CHECK_MSG(sorted, "planets are ascending by pl_name");
    }
    CHECK_MSG(hostnames.size() == 101, "all 101 hostnames are distinct");
    CHECK_MSG(hostnames.count("Kepler-1007") == 1 &&
                  hostnames.count("Host-000") == 1 &&
                  hostnames.count("Host-099") == 1,
              "the reserved host and the full Host-000..099 range are present");

    // Reproducibility: same snapshot bytes ⇒ identical selection and
    // byte-identical manifest.
    const Snapshot again = build_fixture_snapshot(hosts);
    const SelectionResult second = select_systems(again, 101);
    CHECK_MSG(second.ok && second.systems.size() == first.systems.size(),
              "re-selection yields the same system count");
    bool identical = second.ok;
    for (std::size_t i = 0; identical && i < first.systems.size(); ++i) {
        identical = first.systems[i].hostname == second.systems[i].hostname &&
                    first.systems[i].tier == second.systems[i].tier &&
                    first.systems[i].planets.size() ==
                        second.systems[i].planets.size();
        for (std::size_t p = 0;
             identical && p < first.systems[i].planets.size(); ++p) {
            identical =
                first.systems[i].planets[p].pl_name ==
                second.systems[i].planets[p].pl_name;
        }
    }
    CHECK_MSG(identical, "re-selection is identical (deterministic)");

    const CacheMetadata meta = fixture_meta();
    const std::string manifest_a =
        build_selection_manifest(first, meta, "20261214T101530Z",
                                 "k1007-004-selection-v1");
    const std::string manifest_b =
        build_selection_manifest(second, meta, "20261214T101530Z",
                                 "k1007-004-selection-v1");
    CHECK_MSG(manifest_a == manifest_b,
              "manifest text is byte-identical for identical selections");

    const std::vector<std::string> lines = split_lines(manifest_a);
    CHECK_MSG(lines.size() == 8 + 1 + 101,
              "manifest has 8 metadata lines + header + 101 rows");
    CHECK_MSG(lines[0].rfind("# selection_utc=", 0) == 0 &&
                  lines[7].rfind("# algorithm_version=", 0) == 0,
              "manifest metadata lines are # key=value");
    CHECK_MSG(lines[8] ==
                  "slot,hostname,tier,sy_snum,sy_pnum,planet_count,planets,"
                  "notes",
              "manifest header row is exact");
    CHECK_MSG(lines[9].find(",Kepler-1007,reserved,") != std::string::npos,
              "manifest slot 0 row is Kepler-1007/reserved");
    bool slots_sequential = true;
    for (std::size_t i = 0; i < 101; ++i) {
        const std::string expected = std::to_string(i) + ",";
        if (lines[9 + i].compare(0, expected.size(), expected) != 0) {
            slots_sequential = false;
            break;
        }
    }
    CHECK_MSG(slots_sequential, "manifest slots run 0..100 in order");
    // Kepler-1007 row joins its two planets with ';', ascending.
    CHECK_MSG(lines[9].find("Kepler-1007 b;Kepler-1007 c") !=
                  std::string::npos,
              "planets are semicolon-joined in ascending order");
}

// ── TST2: tier assignment, caps and overflow into D ───────────────────────

void test_selection_tiers() {
    std::vector<HostSpec> hosts;
    hosts.push_back(HostSpec{"Kepler-1007", 1, 1, 1});
    // 12 tier-A candidates (sy_snum >= 2); cap is 10 ⇒ 2 overflow to D.
    for (int i = 0; i < 12; ++i) {
        char name[16];
        std::snprintf(name, sizeof(name), "AHost-%02d", i);
        hosts.push_back(HostSpec{name, 1, 2, 1});
    }
    // 5 tier-B candidates (sy_pnum >= 5, sy_snum 1).
    for (int i = 0; i < 5; ++i) {
        char name[16];
        std::snprintf(name, sizeof(name), "BHost-%02d", i);
        hosts.push_back(HostSpec{name, 1, 1, 5});
    }
    // 5 tier-C candidates (empty pl_rade/pl_bmasse on the single row).
    for (int i = 0; i < 5; ++i) {
        char name[16];
        std::snprintf(name, sizeof(name), "CHost-%02d", i);
        hosts.push_back(HostSpec{name, 1, 1, 1, true});
    }
    // 8 plain D hosts (measurements present ⇒ tier C ineligible).
    for (int i = 0; i < 8; ++i) {
        char name[16];
        std::snprintf(name, sizeof(name), "DHost-%02d", i);
        hosts.push_back(HostSpec{name, 1, 1, 1});
    }
    const Snapshot snapshot = build_fixture_snapshot(hosts);

    // Target 27 = reserved + A(10) + B(5) + C(5) + D(6).
    const SelectionResult selection = select_systems(snapshot, 27);
    CHECK_MSG(selection.ok, "tier fixture selects successfully");
    if (!selection.ok) {
        std::cerr << "  detail: " << selection.error << '\n';
        return;
    }
    CHECK_MSG(selection.systems.size() == 27, "exactly 27 systems selected");

    std::size_t count_a = 0;
    std::size_t count_b = 0;
    std::size_t count_c = 0;
    std::size_t count_d = 0;
    std::set<std::string> tier_a_names;
    std::set<std::string> selected_names;
    for (const SelectedSystem& system : selection.systems) {
        selected_names.insert(system.hostname);
        if (system.tier == "A") {
            ++count_a;
            tier_a_names.insert(system.hostname);
        } else if (system.tier == "B") {
            ++count_b;
        } else if (system.tier == "C") {
            ++count_c;
        } else if (system.tier == "D") {
            ++count_d;
        }
    }
    CHECK_MSG(count_a == 10 && count_b == 5 && count_c == 5 && count_d == 6,
              "tier counts respect caps A=10 B=5 C=5 and D fills to target");
    CHECK_MSG(tier_a_names.count("AHost-00") == 1 &&
                  tier_a_names.count("AHost-09") == 1,
              "tier A takes the byte-ascending first 10 A candidates");
    CHECK_MSG(tier_a_names.count("AHost-10") == 0 &&
                  tier_a_names.count("AHost-11") == 0,
              "tier-A overflow hosts are not in tier A");
    CHECK_MSG(selected_names.count("AHost-10") == 1 &&
                  selected_names.count("AHost-11") == 1,
              "tier-A overflow hosts fall into the D pool (not dropped)");
    // D fills with the byte-ascending remainder of the pool: AHost-10 and
    // AHost-11 come before DHost-* (byte order A < D).
    std::vector<std::string> d_names;
    for (const SelectedSystem& system : selection.systems) {
        if (system.tier == "D") {
            d_names.push_back(system.hostname);
        }
    }
    CHECK_MSG(d_names.size() == 6 && d_names[0] == "AHost-10" &&
                  d_names[1] == "AHost-11",
              "D pool is byte-ascending with overflow first");

    // Multi-star annotation for sy_snum >= 2 systems.
    bool multi_star_seen = false;
    for (const SelectedSystem& system : selection.systems) {
        if (system.tier != "A") {
            continue;
        }
        multi_star_seen =
            multi_star_seen ||
            std::any_of(system.notes.begin(), system.notes.end(),
                        [](const std::string& note) {
                            return note.rfind("multi_star(", 0) == 0;
                        });
    }
    CHECK_MSG(multi_star_seen, "tier-A systems carry the multi_star note");
}

// ── TST2: rejection rules R1–R7 + reserved-slot fail-closed ───────────────

void test_selection_rejections() {
    // R1: row-level missing identity (constructed snapshot, parser bypass).
    {
        std::vector<std::vector<std::string>> rows = {
            make_row("Kepler-1007", "Kepler-1007 b"),
            make_row("", "Orphan b"),
            make_row("Host-A", ""),
            make_row("Host-B", "Host-B b")};
        const Snapshot snapshot = make_snapshot(rows);
        const SelectionResult selection = select_systems(snapshot, 2);
        bool found_r1 = false;
        for (const Rejection& rejection : selection.rejections) {
            found_r1 = found_r1 || rejection.reason == "missing_identity";
        }
        CHECK_MSG(found_r1, "R1 missing_identity is recorded for bad rows");
        CHECK_MSG(selection.ok,
                  "R1 rows are dropped without failing the whole run");
    }
    // R2: non-ASCII hostname.
    {
        std::vector<std::vector<std::string>> rows = {
            make_row("Kepler-1007", "Kepler-1007 b"),
            make_row("K\xe9pler-X", "K\xe9pler-X b"),
            make_row("Host-B", "Host-B b")};
        const Snapshot snapshot = make_snapshot(rows);
        const SelectionResult selection = select_systems(snapshot, 2);
        bool found = false;
        for (const Rejection& rejection : selection.rejections) {
            found = found ||
                    (rejection.reason == "non_ascii_designation" &&
                     rejection.hostname == "K\xe9pler-X");
        }
        CHECK_MSG(found, "R2 non_ascii_designation rejects the class");
    }
    // R3: identity collision (lowercase+trim equal).
    {
        std::vector<std::vector<std::string>> rows = {
            make_row("Kepler-1007", "Kepler-1007 b"),
            make_row("Host X", "Host X b"),
            make_row("host x", "host x b"),
            make_row("Host-B", "Host-B b")};
        const Snapshot snapshot = make_snapshot(rows);
        const SelectionResult selection = select_systems(snapshot, 3);
        std::size_t collisions = 0;
        for (const Rejection& rejection : selection.rejections) {
            collisions += rejection.reason == "identity_collision" ? 1 : 0;
        }
        CHECK_MSG(collisions == 2,
                  "R3 rejects both members of a colliding pair");
    }
    // R4: planet suffix misused as hostname. K1007-004 corrective review:
    // the shape check (last token a single letter b–z) alone is NOT
    // sufficient — stellar components are conventionally designated with a
    // single upper-case letter (16 Cyg B, GJ 667 C, 55 Cnc B), so a class
    // is rejected only with planet-designation evidence: the hostname
    // appears somewhere as a pl_name, or the final token is lower-case.
    {
        // (a) A true planetary designation (lower-case suffix) is still
        //     rejected — the safeguard for misclassified planet rows.
        std::vector<std::vector<std::string>> rows = {
            make_row("Kepler-1007", "Kepler-1007 b"),
            make_row("Some Star b", "Some Star b b"),
            make_row("Host-B", "Host-B b")};
        const Snapshot snapshot = make_snapshot(rows);
        const SelectionResult selection = select_systems(snapshot, 2);
        bool found = false;
        for (const Rejection& rejection : selection.rejections) {
            found = found ||
                    (rejection.reason == "planet_suffix_as_hostname" &&
                     rejection.hostname == "Some Star b");
        }
        CHECK_MSG(found, "R4 rejects a lower-case-suffix planet designation");
    }
    {
        // (b) Legitimate stellar components (upper-case suffix) are
        //     accepted and selected — including the ambiguous
        //     `55 Cnc` / `55 Cnc B` base-name overlap (a genuine second
        //     stellar component, not an alias).
        std::vector<std::vector<std::string>> rows = {
            make_row("Kepler-1007", "Kepler-1007 b"),
            make_row("16 Cyg B", "16 Cyg B b", {{"sy_snum", "2"}}),
            make_row("16 Cyg B", "16 Cyg B c", {{"sy_snum", "2"}}),
            make_row("GJ 667 C", "GJ 667 C b"),
            make_row("55 Cnc", "55 Cnc b"),
            make_row("55 Cnc B", "55 Cnc B b"),
            make_row("Host-B", "Host-B b")};
        const Snapshot snapshot = make_snapshot(rows);
        const SelectionResult selection = select_systems(snapshot, 6);
        bool suffix_rejection = false;
        for (const Rejection& rejection : selection.rejections) {
            suffix_rejection =
                suffix_rejection ||
                (rejection.reason == "planet_suffix_as_hostname" &&
                 (rejection.hostname == "16 Cyg B" ||
                  rejection.hostname == "GJ 667 C" ||
                  rejection.hostname == "55 Cnc B"));
        }
        CHECK_MSG(!suffix_rejection,
                  "R4 does not reject upper-case stellar-component "
                  "hostnames (16 Cyg B, GJ 667 C, 55 Cnc B)");
        const auto is_selected = [&selection](const char* hostname) {
            for (const SelectedSystem& system : selection.systems) {
                if (system.hostname == hostname) {
                    return true;
                }
            }
            return false;
        };
        CHECK_MSG(selection.ok && is_selected("16 Cyg B") &&
                      is_selected("GJ 667 C") && is_selected("55 Cnc") &&
                      is_selected("55 Cnc B"),
                  "stellar-component classes remain eligible and selected");
    }
    {
        // (c) An upper-case-suffix hostname that also appears somewhere as
        //     a planet designation (pl_name) IS rejected: direct identity
        //     evidence overrides the stellar-component convention.
        std::vector<std::vector<std::string>> rows = {
            make_row("Kepler-1007", "Kepler-1007 b"),
            make_row("Host C", "Host C b"),
            make_row("Other Host", "Host C"), // 'Host C' exists as a pl_name
            make_row("Host-B", "Host-B b")};
        const Snapshot snapshot = make_snapshot(rows);
        const SelectionResult selection = select_systems(snapshot, 3);
        bool found = false;
        for (const Rejection& rejection : selection.rejections) {
            found = found ||
                    (rejection.reason == "planet_suffix_as_hostname" &&
                     rejection.hostname == "Host C");
        }
        CHECK_MSG(found,
                  "R4 rejects an upper-case-suffix hostname that appears as "
                  "a pl_name (identity evidence)");
    }
    // R5: alias collision (pl_name base is a distinct hostname).
    {
        std::vector<std::vector<std::string>> rows = {
            make_row("Kepler-1007", "Kepler-1007 b"),
            make_row("Alpha", "Alpha"),   // no dot ⇒ ignored
            make_row("Alpha", "Beta.01"), // base Beta is a distinct class
            make_row("Beta", "Beta b"),
            make_row("Host-B", "Host-B b")};
        const Snapshot snapshot = make_snapshot(rows);
        const SelectionResult selection = select_systems(snapshot, 4);
        std::size_t collisions = 0;
        for (const Rejection& rejection : selection.rejections) {
            collisions += rejection.reason == "alias_collision" ? 1 : 0;
        }
        CHECK_MSG(collisions == 2,
                  "R5 rejects both the referencing and the referenced class");
        bool alpha_or_beta_selected = false;
        for (const SelectedSystem& system : selection.systems) {
            alpha_or_beta_selected =
                alpha_or_beta_selected || system.hostname == "Alpha" ||
                system.hostname == "Beta";
        }
        CHECK_MSG(!alpha_or_beta_selected,
                  "R5-rejected classes are never selected");
    }
    // R6: inconsistent sy_snum across rows of one class.
    {
        std::vector<std::vector<std::string>> rows = {
            make_row("Kepler-1007", "Kepler-1007 b"),
            make_row("Split-Host", "Split-Host b", {{"sy_snum", "1"}}),
            make_row("Split-Host", "Split-Host c", {{"sy_snum", "2"}}),
            make_row("Host-B", "Host-B b")};
        const Snapshot snapshot = make_snapshot(rows);
        const SelectionResult selection = select_systems(snapshot, 2);
        bool found = false;
        for (const Rejection& rejection : selection.rejections) {
            found = found ||
                    (rejection.reason == "inconsistent_system_composition" &&
                     rejection.hostname == "Split-Host");
        }
        CHECK_MSG(found, "R6 inconsistent_system_composition rejects");
    }
    // R7: inconsistent host parameters (st_teff differs).
    {
        std::vector<std::vector<std::string>> rows = {
            make_row("Kepler-1007", "Kepler-1007 b"),
            make_row("Teff-Host", "Teff-Host b", {{"st_teff", "5000"}}),
            make_row("Teff-Host", "Teff-Host c", {{"st_teff", "6000"}}),
            make_row("Host-B", "Host-B b")};
        const Snapshot snapshot = make_snapshot(rows);
        const SelectionResult selection = select_systems(snapshot, 2);
        bool found = false;
        for (const Rejection& rejection : selection.rejections) {
            found = found ||
                    (rejection.reason == "inconsistent_host_parameters" &&
                     rejection.hostname == "Teff-Host");
        }
        CHECK_MSG(found, "R7 inconsistent_host_parameters rejects");
    }
    // Cross-identification annotation (base is NOT a distinct hostname).
    {
        std::vector<std::vector<std::string>> rows = {
            make_row("Kepler-1007", "Kepler-1007 b"),
            make_row("HD 108236", "HD 108236"),
            make_row("HD 108236", "TOI-1233.01"),
            make_row("Host-B", "Host-B b")};
        const Snapshot snapshot = make_snapshot(rows);
        const SelectionResult selection = select_systems(snapshot, 2);
        CHECK_MSG(selection.ok, "cross-ID rows do not fail selection");
        bool annotated = false;
        for (const SelectedSystem& system : selection.systems) {
            if (system.hostname != "HD 108236") {
                continue;
            }
            for (const std::string& note : system.notes) {
                annotated =
                    annotated || note == "cross_identification:TOI-1233.01";
            }
        }
        CHECK_MSG(annotated,
                  "cross-identification is annotated, not rejected");
    }
    // Reserved slot: missing Kepler-1007 fails closed.
    {
        std::vector<std::vector<std::string>> rows = {
            make_row("Host-A", "Host-A b"),
            make_row("Host-B", "Host-B b")};
        const Snapshot snapshot = make_snapshot(rows);
        const SelectionResult selection = select_systems(snapshot, 3);
        CHECK_MSG(!selection.ok &&
                      selection.error.rfind("kepler_1007_missing", 0) == 0,
              "missing Kepler-1007 fails closed");
    }
    // Reserved slot: rejected Kepler-1007 fails closed.
    {
        std::vector<std::vector<std::string>> rows = {
            make_row("Kepler-1007", "Kepler-1007 b", {{"sy_snum", "1"}}),
            make_row("Kepler-1007", "Kepler-1007 c", {{"sy_snum", "2"}}),
            make_row("Host-B", "Host-B b")};
        const Snapshot snapshot = make_snapshot(rows);
        const SelectionResult selection = select_systems(snapshot, 2);
        CHECK_MSG(!selection.ok &&
                      selection.error.rfind("kepler_1007_rejected", 0) == 0,
              "rejected Kepler-1007 fails closed (reserved slot unfillable)");
    }
    // Insufficient eligible hosts fails closed.
    {
        std::vector<std::vector<std::string>> rows = {
            make_row("Kepler-1007", "Kepler-1007 b"),
            make_row("Host-A", "Host-A b"),
            make_row("Host-B", "Host-B b")};
        const Snapshot snapshot = make_snapshot(rows);
        const SelectionResult selection = select_systems(snapshot, 101);
        CHECK_MSG(!selection.ok &&
                      selection.error.rfind("insufficient_eligible_hosts",
                                            0) == 0,
              "too few eligible hosts fails closed");
    }
    // Rejection ledger is deterministic CSV.
    {
        std::vector<std::vector<std::string>> rows = {
            make_row("Kepler-1007", "Kepler-1007 b"),
            make_row("K\xe9pler-X", "K\xe9pler-X b"),
            make_row("Host-B", "Host-B b")};
        const Snapshot snapshot = make_snapshot(rows);
        const SelectionResult selection = select_systems(snapshot, 2);
        const std::string ledger = build_selection_rejections(selection);
        const std::vector<std::string> lines = split_lines(ledger);
        CHECK_MSG(!lines.empty() &&
                      lines[0] == "reason,hostname,pl_name,detail",
                  "rejection ledger header is exact");
        CHECK_MSG(ledger == build_selection_rejections(selection),
                  "rejection ledger is deterministic");
    }
}// ── TST3: strict parsing, bounds, conversions, normalization ──────────────

UnitConstants fixture_constants() {
    UnitConstants constants;
    constants.solar_mass_kg = 1.989e30;
    constants.earth_mass_kg = 5.972e24;
    constants.earth_radius_m = 6.371e6;
    constants.solar_radius_m = 6.957e8;
    constants.solar_luminosity_w = 3.828e26;
    return constants;
}

void test_parse_double_strict_bounds() {
    const auto ok_value = [](const char* text, const char* column,
                             double expected) {
        const StrictDouble parsed = parse_double_strict(text, column);
        CHECK_MSG(parsed.ok && parsed.value == expected,
                  std::string("parse_double_strict accepts '") + text +
                      "' for " + column);
    };
    const auto reject_with = [&](const char* text, const char* column,
                                 const char* reason) {
        const StrictDouble parsed = parse_double_strict(text, column);
        CHECK_MSG(!parsed.ok && parsed.reason == reason,
                  std::string("parse_double_strict rejects '") + text +
                      "' for " + column + " (" + reason + ")");
    };

    ok_value("1.5", "ra", 1.5);
    ok_value("1e3", "pl_orbper", 1000.0);
    ok_value("-2.5", "dec", -2.5);
    ok_value("360", "ra", 360.0);   // inclusive upper bound
    ok_value("-90", "dec", -90.0);  // inclusive lower bound
    ok_value("90", "dec", 90.0);
    ok_value("2459000", "pl_orbtper", 2459000.0); // BJD window
    ok_value("0.9999", "pl_orbeccen", 0.9999);
    ok_value("-0.5", "pl_radeerr2", -0.5); // err2 is the negative side
    // st_lum is log10(L/L☉): negative values are valid (K1007-004
    // corrective review; Kepler-1007's actual snapshot value is negative).
    ok_value("-0.56838", "st_lum", -0.56838);
    ok_value("3.8", "st_lum", 3.8);
    ok_value("-20", "st_lum", -20.0); // inclusive bounds
    ok_value("20", "st_lum", 20.0);
    // Wide-imaging companions: genuine multi-hundred-million-day periods
    // (COCONUTS-2 b: 4.02e8 d) and their uncertainty bounds.
    ok_value("402000000", "pl_orbper", 4.02e8);
    ok_value("470000000", "pl_orbpererr1", 4.7e8);
    ok_value("-100000000", "pl_orbpererr2", -1.0e8);

    reject_with("", "ra", "malformed");
    reject_with("abc", "ra", "malformed");
    reject_with("1.5abc", "ra", "malformed"); // no partial acceptance
    reject_with("1", "no_such_column", "malformed"); // unregistered column
    reject_with("inf", "ra", "malformed");
    reject_with("nan", "ra", "malformed");
    reject_with("400", "ra", "out_of_bounds");
    reject_with("-91", "dec", "out_of_bounds");
    reject_with("1.0", "pl_orbeccen", "out_of_bounds"); // exclusive hi
    reject_with("1000000", "pl_orbtper", "out_of_bounds");
    reject_with("2700000", "pl_orbtper", "out_of_bounds");
    reject_with("-0.5", "pl_radeerr1", "out_of_bounds"); // err1 sign rule
    reject_with("0.5", "pl_radeerr2", "out_of_bounds");  // err2 sign rule
    reject_with("-21", "st_lum", "out_of_bounds"); // log10 bounds still hold
    reject_with("21", "st_lum", "out_of_bounds");
    reject_with("-0.5", "st_lumerr1", "out_of_bounds"); // err1 sign rule
    reject_with("2e12", "pl_orbper", "out_of_bounds");
}

void test_unit_conversions() {
    const UnitConstants constants = fixture_constants();
    CHECK_MSG(convert_solar_mass_to_kg(2.0, constants) == 2.0 * 1.989e30,
              "solar_mass → kg conversion is exact");
    CHECK_MSG(convert_earth_mass_to_kg(3.0, constants) == 3.0 * 5.972e24,
              "earth_mass → kg conversion is exact");
    CHECK_MSG(convert_solar_radius_to_m(1.5, constants) == 1.5 * 6.957e8,
              "solar_radius → m conversion is exact");
    CHECK_MSG(convert_earth_radius_to_m(2.5, constants) == 2.5 * 6.371e6,
              "earth_radius → m conversion is exact");
    // st_lum is log10(L/L☉) (K1007-004 corrective review): the body
    // conversion is 10^st_lum × solar_luminosity_w, not a linear multiply.
    CHECK_MSG(convert_log10_luminosity_to_w(1.0, constants) ==
                  10.0 * 3.828e26,
              "log10 luminosity 1 → 10 L☉ in W");
    CHECK_MSG(convert_log10_luminosity_to_w(0.0, constants) ==
                  1.0 * 3.828e26,
              "log10 luminosity 0 → exactly 1 L☉ in W");
    CHECK_MSG(std::abs(convert_log10_luminosity_to_w(-0.5, constants) -
                       0.31622776601683794 * 3.828e26) <=
                  1e-12 * 3.828e26,
              "log10 luminosity -0.5 → 10^-0.5 L☉ in W");
}

void test_utc_timestamp_helper() {
    std::string datetime;
    CHECK_MSG(utc_timestamp_to_datetime("20261214T101530Z", datetime) &&
                  datetime == "2026-12-14 10:15:30",
              "UTC timestamp converts to DATETIME literal");
    CHECK_MSG(utc_timestamp_to_datetime("19700101T000000Z", datetime) &&
                  datetime == "1970-01-01 00:00:00",
              "epoch boundary is accepted");
    CHECK_MSG(!utc_timestamp_to_datetime("19691231T235959Z", datetime),
              "pre-epoch timestamp fails closed");
    CHECK_MSG(!utc_timestamp_to_datetime("20261214T101530", datetime),
              "missing trailing Z fails closed");
    CHECK_MSG(!utc_timestamp_to_datetime("2026-12-14 10:15:30", datetime),
              "SQL-style timestamp fails closed");
    CHECK_MSG(!utc_timestamp_to_datetime("20261314T000000Z", datetime),
              "month 13 fails closed");
    CHECK_MSG(!utc_timestamp_to_datetime("20261232T000000Z", datetime),
              "day 32 fails closed");
    CHECK_MSG(!utc_timestamp_to_datetime("20261214T240000Z", datetime),
              "hour 24 fails closed");
    CHECK_MSG(!utc_timestamp_to_datetime("20261214T106000Z", datetime),
              "minute 60 fails closed");
    CHECK_MSG(!utc_timestamp_to_datetime("20261214X101530Z", datetime),
              "separator deviation fails closed");
}

// Builds a SelectedSystem whose planets map to snapshot rows 0..n-1.
SelectedSystem make_norm_system(const std::string& hostname,
                                const std::vector<std::string>& pl_names) {
    SelectedSystem system;
    system.hostname = hostname;
    system.tier = "D";
    for (std::size_t i = 0; i < pl_names.size(); ++i) {
        system.planets.push_back({pl_names[i], i});
        system.row_indices.push_back(i);
    }
    return system;
}

// Shared system/star parameters (byte-identical across rows: system
// parameters must be consistent; star parameters come from row 0).
Overrides shared_system_params() {
    return {
        {"sy_snum", "1"},      {"sy_pnum", "2"},
        {"ra", "10.5"},        {"dec", "-3.25"},
        {"sy_dist", "100.5"},  {"sy_plx", "10"},
        {"disc_year", "2020"}, {"st_teff", "5772"},
        {"st_mass", "1.0"},    {"st_rad", "1.0"},
        {"st_lum", "1.0"},     {"st_met", "0.1"},
        {"st_spectype", "G2V"}};
}

const ObservationRecord* find_observation(const SystemNormalization& norm,
                                          ObservationScope scope,
                                          const std::string& external,
                                          const std::string& property) {
    for (const ObservationRecord& record : norm.observations) {
        if (record.scope == scope && record.external_object_id == external &&
            record.property_key == property) {
            return &record;
        }
    }
    return nullptr;
}

void test_normalize_system_happy_path() {
    Overrides planet_b = {
        {"pl_orbper", "5.0"},
        {"pl_orbeccen", "0.2"},
        {"pl_orbtper", "2459000.5"},
        {"pl_rade", "2.5"},
        {"pl_radeerr1", "0.3"},
        {"pl_radeerr2", "-0.2"},
        {"pl_bmasse", "8"},
        {"pl_eqt", "800"},
        {"pl_controv_flag", "0"}};
    std::vector<std::vector<std::string>> rows = {
        make_row("NormHost", "NormHost b",
                 [&planet_b]() {
                     Overrides all = shared_system_params();
                     for (const auto& [k, v] : planet_b) {
                         all[k] = v;
                     }
                     return all;
                 }()),
        make_row("NormHost", "NormHost c", shared_system_params())};
    const Snapshot snapshot = make_snapshot(rows);
    const SelectedSystem system =
        make_norm_system("NormHost", {"NormHost b", "NormHost c"});

    SystemNormalization norm;
    std::vector<PropertyRejection> rejections;
    std::string error;
    CHECK_MSG(normalize_system(system, snapshot, fixture_constants(), norm,
                               rejections, error),
              "normalization succeeds for the fixture system");
    if (error.empty() == false) {
        std::cerr << "  detail: " << error << '\n';
        return;
    }
    CHECK_MSG(rejections.empty(),
              "clean fixture produces no property rejections");

    // Star body.
    CHECK_MSG(norm.star.is_star && norm.star.local_designation.empty() &&
                  norm.star.display_name == "NormHost",
              "star body carries no local designation (D-IDENTITY)");
    CHECK_MSG(norm.star.mass_kg.has_value() &&
                  *norm.star.mass_kg == 1.0 * 1.989e30 &&
                  norm.star.radius_m.has_value() &&
                  *norm.star.radius_m == 1.0 * 6.957e8 &&
                  norm.star.luminosity_w.has_value() &&
                  // st_lum = 1.0 is log10(L/L☉) ⇒ 10^1 L☉ (K1007-004
                  // corrective review; the linear reading gave 1 L☉).
                  *norm.star.luminosity_w == 10.0 * 3.828e26 &&
                  norm.star.temperature_k.has_value() &&
                  *norm.star.temperature_k == 5772.0,
              "star body fields are converted with the seeded constants");
    CHECK_MSG(norm.star.spectral_class == "G2V",
              "ASCII ≤ 16-char spectral type is stored on the star body");

    // Planet bodies (ascending pl_name).
    CHECK_MSG(norm.planets.size() == 2, "both planets normalized");
    if (norm.planets.size() == 2) {
        CHECK_MSG(norm.planets[0].local_designation == "NormHost b" &&
                      !norm.planets[0].is_star,
                  "planet body designation is the full pl_name");
        CHECK_MSG(norm.planets[0].mass_kg.has_value() &&
                      *norm.planets[0].mass_kg == 8.0 * 5.972e24 &&
                      norm.planets[0].radius_m.has_value() &&
                      *norm.planets[0].radius_m == 2.5 * 6.371e6,
              "planet mass/radius converted to kg/m");
        CHECK_MSG(!norm.planets[0].luminosity_w.has_value() &&
                      !norm.planets[0].temperature_k.has_value() &&
                      norm.planets[0].spectral_class.empty(),
              "planet temperature/luminosity stay NULL (pl_eqt modeled)");
        CHECK_MSG(!norm.planets[1].mass_kg.has_value() &&
                      !norm.planets[1].radius_m.has_value(),
              "missing planet measurements stay NULL (no fabrication)");
    }

    // System-scoped observations + unit literals.
    const ObservationRecord* ra =
        find_observation(norm, ObservationScope::System, "NormHost", "ra");
    CHECK_MSG(ra != nullptr && ra->value_double.has_value() &&
                  *ra->value_double == 10.5 && ra->unit.has_value() &&
                  *ra->unit == "deg" && ra->value_status == "reported",
              "ra observation: deg unit, reported status");
    const ObservationRecord* dec =
        find_observation(norm, ObservationScope::System, "NormHost", "dec");
    CHECK_MSG(dec != nullptr && *dec->value_double == -3.25 &&
                  *dec->unit == "deg",
              "dec observation carries the deg unit");
    const ObservationRecord* dist =
        find_observation(norm, ObservationScope::System, "NormHost",
                         "sy_dist");
    CHECK_MSG(dist != nullptr && *dist->value_double == 100.5 &&
                  *dist->unit == "pc",
              "sy_dist observation carries the pc unit");
    const ObservationRecord* plx =
        find_observation(norm, ObservationScope::System, "NormHost",
                         "sy_plx");
    CHECK_MSG(plx != nullptr && *plx->unit == "mas",
              "sy_plx observation carries the mas unit");
    const ObservationRecord* year =
        find_observation(norm, ObservationScope::System, "NormHost",
                         "disc_year");
    CHECK_MSG(year != nullptr && *year->unit == "yr",
              "disc_year observation carries the yr unit");
    const ObservationRecord* snum =
        find_observation(norm, ObservationScope::System, "NormHost",
                         "sy_snum");
    CHECK_MSG(snum != nullptr && !snum->unit.has_value(),
              "unitless properties carry a NULL unit");

    // Star-scoped observations.
    const ObservationRecord* teff =
        find_observation(norm, ObservationScope::Star, "NormHost",
                         "st_teff");
    CHECK_MSG(teff != nullptr && *teff->value_double == 5772.0 &&
                  *teff->unit == "K",
              "st_teff observation carries the K unit");
    const ObservationRecord* met =
        find_observation(norm, ObservationScope::Star, "NormHost",
                         "st_met");
    CHECK_MSG(met != nullptr && *met->unit == "[Fe/H]",
              "st_met observation carries the [Fe/H] unit");
    const ObservationRecord* spectype =
        find_observation(norm, ObservationScope::Star, "NormHost",
                         "st_spectype");
    CHECK_MSG(spectype != nullptr && spectype->value_text.has_value() &&
                  *spectype->value_text == "G2V" &&
                  !spectype->unit.has_value(),
              "st_spectype is always preserved as a text observation");

    // Planet-scoped observations, D-ERRSIGN and not_reported semantics.
    const ObservationRecord* rade = find_observation(
        norm, ObservationScope::Planet, "NormHost b", "pl_rade");
    CHECK_MSG(rade != nullptr && *rade->value_double == 2.5 &&
                  *rade->unit == "earth_radius" &&
                  rade->uncertainty.has_value() && *rade->uncertainty == 0.3 &&
                  rade->value_status == "reported",
              "pl_rade carries err1 as a positive sigma (D-ERRSIGN)");
    CHECK_MSG(rade != nullptr &&
                  planned_uncertainty_kind(*rade) == "sigma",
              "uncertainty kind is sigma when an uncertainty is present");
    const ObservationRecord* rade_err2 = find_observation(
        norm, ObservationScope::Planet, "NormHost b", "pl_rade_err2");
    CHECK_MSG(rade_err2 != nullptr && rade_err2->value_double.has_value() &&
                  *rade_err2->value_double == -0.2 &&
                  rade_err2->unit.has_value() &&
                  *rade_err2->unit == "earth_radius" &&
                  !rade_err2->uncertainty.has_value() &&
                  planned_uncertainty_kind(*rade_err2) == "none",
              "asymmetric err2 becomes its own raw row without uncertainty");
    const ObservationRecord* orbper = find_observation(
        norm, ObservationScope::Planet, "NormHost b", "pl_orbper");
    CHECK_MSG(orbper != nullptr && *orbper->unit == "day",
              "pl_orbper observation carries the day unit");
    const ObservationRecord* tper = find_observation(
        norm, ObservationScope::Planet, "NormHost b", "pl_orbtper");
    CHECK_MSG(tper != nullptr && *tper->unit == "BJD" &&
                  *tper->value_double == 2459000.5,
              "pl_orbtper is a full BJD value");
    const ObservationRecord* eccen = find_observation(
        norm, ObservationScope::Planet, "NormHost b", "pl_orbeccen");
    CHECK_MSG(eccen != nullptr && !eccen->unit.has_value(),
              "pl_orbeccen is unitless");
    const ObservationRecord* eqt = find_observation(
        norm, ObservationScope::Planet, "NormHost b", "pl_eqt");
    CHECK_MSG(eqt != nullptr && *eqt->unit == "K",
              "pl_eqt observation carries the K unit");
    const ObservationRecord* rade_c = find_observation(
        norm, ObservationScope::Planet, "NormHost c", "pl_rade");
    CHECK_MSG(rade_c != nullptr && !rade_c->value_double.has_value() &&
                  rade_c->value_status == "not_reported" &&
                  rade_c->unit.has_value() &&
                  *rade_c->unit == "earth_radius",
              "empty source value is an explicit not_reported row (NULL ≠ 0)");
    const ObservationRecord* bmasse_c = find_observation(
        norm, ObservationScope::Planet, "NormHost c", "pl_bmasse");
    CHECK_MSG(bmasse_c != nullptr &&
                  bmasse_c->value_status == "not_reported",
              "missing planet mass is also not_reported");
    const ObservationRecord* flag = find_observation(
        norm, ObservationScope::Planet, "NormHost b", "pl_controv_flag");
    CHECK_MSG(flag != nullptr && flag->value_status == "reported",
              "pl_controv_flag '0' is reported");
}

void test_normalize_rejections() {
    static std::string norm_error_unused; // shared error sink for the helper
    const auto normalize_with =
        [&](const std::vector<std::vector<std::string>>& rows,
            SystemNormalization& norm,
            std::vector<PropertyRejection>& rejections) {
            const Snapshot snapshot = make_snapshot(rows);
            const SelectedSystem system =
                make_norm_system("NormHost", {"NormHost b", "NormHost c"});
            return normalize_system(system, snapshot, fixture_constants(),
                                    norm, rejections, norm_error_unused);
        };

    auto find_rejection = [](const std::vector<PropertyRejection>& rejections,
                             const std::string& pl_name,
                             const std::string& property,
                             const std::string& reason) {
        for (const PropertyRejection& rejection : rejections) {
            if (rejection.pl_name == pl_name &&
                rejection.property == property &&
                rejection.reason == reason) {
                return true;
            }
        }
        return false;
    };

    // Malformed planet radius ⇒ property rejected, body field stays NULL.
    {
        Overrides planet_b = shared_system_params();
        planet_b["pl_rade"] = "abc";
        std::vector<std::vector<std::string>> rows = {
            make_row("NormHost", "NormHost b", planet_b),
            make_row("NormHost", "NormHost c", shared_system_params())};
        SystemNormalization norm;
        std::vector<PropertyRejection> rejections;
        CHECK_MSG(normalize_with(rows, norm, rejections),
                  "malformed values do not fail the whole system");
        CHECK_MSG(find_rejection(rejections, "NormHost b", "pl_rade",
                                 "malformed_number"),
                  "malformed pl_rade is rejected as malformed_number");
        CHECK_MSG(norm.planets.size() == 2 &&
                      !norm.planets[0].radius_m.has_value(),
              "the rejected property leaves the body field NULL");
        CHECK_MSG(find_observation(norm, ObservationScope::Planet,
                                   "NormHost b", "pl_rade") == nullptr,
              "the rejected property produces no observation");
    }
    // Out-of-bounds system parameter (ra = 400) ⇒ detail names the parse
    // reason.
    {
        Overrides both = shared_system_params();
        both["ra"] = "400";
        std::vector<std::vector<std::string>> rows = {
            make_row("NormHost", "NormHost b", both),
            make_row("NormHost", "NormHost c", both)};
        SystemNormalization norm;
        std::vector<PropertyRejection> rejections;
        CHECK_MSG(normalize_with(rows, norm, rejections),
                  "out-of-bounds values do not fail the whole system");
        bool found = false;
        for (const PropertyRejection& rejection : rejections) {
            found = found ||
                    (rejection.property == "ra" &&
                     rejection.reason == "malformed_number" &&
                     rejection.detail == "out_of_bounds");
        }
        CHECK_MSG(found, "ra=400 is rejected with the out_of_bounds detail");
    }
    // D-ERRSIGN bound: negative err1 fails the uncertainty, not the value.
    {
        Overrides planet_b = shared_system_params();
        planet_b["pl_rade"] = "2.5";
        planet_b["pl_radeerr1"] = "-0.3";
        std::vector<std::vector<std::string>> rows = {
            make_row("NormHost", "NormHost b", planet_b),
            make_row("NormHost", "NormHost c", shared_system_params())};
        SystemNormalization norm;
        std::vector<PropertyRejection> rejections;
        CHECK_MSG(normalize_with(rows, norm, rejections),
                  "sign-violating err1 does not fail the system");
        CHECK_MSG(find_rejection(rejections, "NormHost b", "pl_rade_err1",
                                 "malformed_number"),
              "negative err1 is rejected (err1 must be ≥ 0)");
        const ObservationRecord* rade = find_observation(
            norm, ObservationScope::Planet, "NormHost b", "pl_rade");
        CHECK_MSG(rade != nullptr && rade->value_double.has_value() &&
                      !rade->uncertainty.has_value(),
              "the main value survives; only the uncertainty is dropped");
    }
    // Unexpected flag value.
    {
        Overrides planet_b = shared_system_params();
        planet_b["pl_controv_flag"] = "2";
        std::vector<std::vector<std::string>> rows = {
            make_row("NormHost", "NormHost b", planet_b),
            make_row("NormHost", "NormHost c", shared_system_params())};
        SystemNormalization norm;
        std::vector<PropertyRejection> rejections;
        CHECK_MSG(normalize_with(rows, norm, rejections),
                  "unexpected flag does not fail the system");
        CHECK_MSG(find_rejection(rejections, "NormHost b", "pl_controv_flag",
                                 "unexpected_flag_value"),
              "pl_controv_flag outside {0,1} is rejected");
    }
    // Over-long text.
    {
        Overrides both = shared_system_params();
        both["disc_facility"] = std::string(256, 'X');
        std::vector<std::vector<std::string>> rows = {
            make_row("NormHost", "NormHost b", both),
            make_row("NormHost", "NormHost c", both)};
        SystemNormalization norm;
        std::vector<PropertyRejection> rejections;
        CHECK_MSG(normalize_with(rows, norm, rejections),
                  "over-long text does not fail the system");
        CHECK_MSG(find_rejection(rejections, "", "disc_facility",
                                 "text_too_long"),
              "text beyond the 255-char target column is rejected");
    }
    // Oversized spectral class: body field NULL, observation preserved.
    {
        Overrides both = shared_system_params();
        both["st_spectype"] = std::string(17, 'G');
        std::vector<std::vector<std::string>> rows = {
            make_row("NormHost", "NormHost b", both),
            make_row("NormHost", "NormHost c", both)};
        SystemNormalization norm;
        std::vector<PropertyRejection> rejections;
        CHECK_MSG(normalize_with(rows, norm, rejections),
                  "oversized spectral class does not fail the system");
        CHECK_MSG(norm.star.spectral_class.empty(),
                  "spectral class > 16 chars is not stored on the body");
        const ObservationRecord* spectype = find_observation(
            norm, ObservationScope::Star, "NormHost", "st_spectype");
        CHECK_MSG(spectype != nullptr && spectype->value_text.has_value() &&
                      spectype->value_text->size() == 17,
              "the source spectral class is still preserved as an "
              "observation");
    }
    // Inconsistent system parameter across rows.
    {
        Overrides row_a = shared_system_params();
        Overrides row_b = shared_system_params();
        row_a["ra"] = "10.5";
        row_b["ra"] = "20.5";
        std::vector<std::vector<std::string>> rows = {
            make_row("NormHost", "NormHost b", row_a),
            make_row("NormHost", "NormHost c", row_b)};
        SystemNormalization norm;
        std::vector<PropertyRejection> rejections;
        CHECK_MSG(normalize_with(rows, norm, rejections),
                  "inconsistent system parameters do not fail the system");
        bool found = false;
        for (const PropertyRejection& rejection : rejections) {
            found = found ||
                    (rejection.property == "ra" &&
                     rejection.detail == "inconsistent_system_parameter");
        }
        CHECK_MSG(found,
                  "disagreeing system parameter is rejected, never guessed");
        bool reason_kept = false;
        for (const PropertyRejection& rejection : rejections) {
            reason_kept = reason_kept ||
                          (rejection.property == "ra" &&
                           rejection.reason == "inconsistent_system_parameter");
        }
        CHECK_MSG(reason_kept,
                  "the single inconsistency rejection keeps the accurate "
                  "reason (not 'malformed_number')");
        CHECK_MSG(find_observation(norm, ObservationScope::System, "NormHost",
                                   "ra") == nullptr,
              "the inconsistent value produces no observation");
    }

    // ── K1007-004 corrective review regressions ──────────────────────────

    // Negative st_lum (log10 units) is accepted, converted with 10^x, and
    // the raw source value is preserved in the observation.
    {
        Overrides o = shared_system_params();
        o["st_lum"] = "-0.56838"; // Kepler-1007's actual snapshot value
        std::vector<std::vector<std::string>> rows = {
            make_row("NormHost", "NormHost b", o),
            make_row("NormHost", "NormHost c", o)};
        SystemNormalization norm;
        std::vector<PropertyRejection> rejections;
        CHECK_MSG(normalize_with(rows, norm, rejections),
                  "negative log10 st_lum does not fail the system");
        CHECK_MSG(rejections.empty(),
                  "negative st_lum is a valid log10 value, not a rejection");
        CHECK_MSG(norm.star.luminosity_w.has_value() &&
                      std::abs(*norm.star.luminosity_w -
                               std::pow(10.0, -0.56838) * 3.828e26) <=
                          1e-9 * 3.828e26,
                  "negative st_lum converts to 10^st_lum × L☉ watts");
        const ObservationRecord* lum =
            find_observation(norm, ObservationScope::Star, "NormHost",
                             "st_lum");
        CHECK_MSG(lum != nullptr && lum->value_double.has_value() &&
                      *lum->value_double == -0.56838 &&
                      lum->unit.has_value() && *lum->unit == "solar_luminosity",
              "the raw log10 source value is preserved in the observation");
    }

    // Each bad property is rejected exactly once (the double-rejection
    // defect: an explicit pre-check plus emit_numeric rejected every bad
    // value twice, inflating the ledger and mislabelling reasons).
    {
        Overrides o = shared_system_params();
        o["st_lum"] = "abc"; // malformed
        Overrides row_b = o;
        row_b["ra"] = "20.5"; // row a keeps ra=10.5 → inconsistent
        std::vector<std::vector<std::string>> rows = {
            make_row("NormHost", "NormHost b", o),
            make_row("NormHost", "NormHost c", row_b)};
        SystemNormalization norm;
        std::vector<PropertyRejection> rejections;
        CHECK_MSG(normalize_with(rows, norm, rejections),
                  "malformed + inconsistent values do not fail the system");
        CHECK_MSG(rejections.size() == 2,
                  "each bad property is rejected exactly once "
                  "(st_lum malformed + ra inconsistent)");
        int st_lum_rejections = 0;
        int ra_rejections = 0;
        for (const PropertyRejection& rejection : rejections) {
            st_lum_rejections += rejection.property == "st_lum" ? 1 : 0;
            ra_rejections += rejection.property == "ra" ? 1 : 0;
        }
        CHECK_MSG(st_lum_rejections == 1 && ra_rejections == 1,
                  "exactly one st_lum and one ra rejection");
        CHECK_MSG(!norm.star.luminosity_w.has_value(),
                  "malformed st_lum leaves the body field NULL");
    }

    // A malformed planet property is likewise rejected exactly once.
    {
        Overrides planet_b = shared_system_params();
        planet_b["pl_rade"] = "abc";
        std::vector<std::vector<std::string>> rows = {
            make_row("NormHost", "NormHost b", planet_b),
            make_row("NormHost", "NormHost c", shared_system_params())};
        SystemNormalization norm;
        std::vector<PropertyRejection> rejections;
        CHECK_MSG(normalize_with(rows, norm, rejections),
                  "malformed planet radius does not fail the system");
        CHECK_MSG(rejections.size() == 1 &&
                      rejections[0].pl_name == "NormHost b" &&
                      rejections[0].property == "pl_rade" &&
                      rejections[0].reason == "malformed_number",
                  "the malformed planet property is rejected exactly once");
    }
}

void test_normalize_identity_fail_closed() {
    const Snapshot snapshot =
        make_snapshot({make_row("NormHost", "NormHost b")});
    std::vector<PropertyRejection> rejections;
    SystemNormalization norm;
    std::string error;

    // Non-ASCII pl_name aborts (identity-critical).
    {
        SelectedSystem system =
            make_norm_system("NormHost", {"NormH\xc3\xb6st b"});
        CHECK_MSG(!normalize_system(system, snapshot, fixture_constants(),
                                    norm, rejections, error),
              "non-ASCII pl_name fails normalization closed");
        CHECK_MSG(error.find("invalid pl_name") != std::string::npos,
              "the error names the identity violation");
    }
    // Duplicate pl_name aborts.
    {
        SelectedSystem system;
        system.hostname = "NormHost";
        system.planets.push_back({"NormHost b", 0});
        system.planets.push_back({"NormHost b", 0});
        system.row_indices = {0};
        CHECK_MSG(!normalize_system(system, snapshot, fixture_constants(),
                                    norm, rejections, error),
              "duplicate pl_name fails normalization closed");
        CHECK_MSG(error.find("duplicate pl_name") != std::string::npos,
              "the error names the duplicate");
    }
    // Over-length hostname aborts.
    {
        SelectedSystem system =
            make_norm_system(std::string(33, 'H'), {"NormHost b"});
        CHECK_MSG(!normalize_system(system, snapshot, fixture_constants(),
                                    norm, rejections, error),
              "33-char hostname fails normalization closed");
        CHECK_MSG(error.find("invalid hostname") != std::string::npos,
              "the error names the hostname violation");
    }
    // Non-ASCII hostname aborts.
    {
        SelectedSystem system =
            make_norm_system("N\xc3\xb6rmHost", {"NormHost b"});
        CHECK_MSG(!normalize_system(system, snapshot, fixture_constants(),
                                    norm, rejections, error),
              "non-ASCII hostname fails normalization closed");
    }
}// ── TST6/TST7: in-memory fake connection (no database, no network) ────────

DbValue fake_null() { return DbValue{}; }
DbValue fake_int(std::int64_t value) {
    DbValue result;
    result.kind = DbValue::Kind::Integer;
    result.integer = value;
    return result;
}
DbValue fake_double(double value) {
    DbValue result;
    result.kind = DbValue::Kind::Double;
    result.number = value;
    return result;
}
DbValue fake_text(std::string value) {
    DbValue result;
    result.kind = DbValue::Kind::Text;
    result.text = std::move(value);
    return result;
}

DbValue fake_param_to_value(const DbParam& param) {
    switch (param.kind) {
    case DbParam::Kind::Null:
        return fake_null();
    case DbParam::Kind::Integer:
        return fake_int(param.integer);
    case DbParam::Kind::Double:
        return fake_double(param.number);
    case DbParam::Kind::Text:
        return fake_text(param.text);
    }
    return fake_null();
}

std::string fake_table_name(std::string_view sql) {
    constexpr std::string_view kMarker = "INSERT INTO ";
    const std::size_t pos = sql.find(kMarker);
    if (pos == std::string_view::npos) {
        return std::string();
    }
    std::size_t begin = pos + kMarker.size();
    std::size_t end = begin;
    while (end < sql.size() &&
           ((sql[end] >= 'a' && sql[end] <= 'z') ||
            (sql[end] >= 'A' && sql[end] <= 'Z') ||
            (sql[end] >= '0' && sql[end] <= '9') || sql[end] == '_')) {
        ++end;
    }
    return std::string(sql.substr(begin, end - begin));
}

// A minimal in-memory stand-in for the MariaDB target. It answers exactly
// the statement shapes the initialization-only importer issues (dispatched
// by SQL substring) and records every write, so the whole pipeline —
// including the empty-catalog preflight, migration-validity verification,
// second-init refusal, rollback and fault injection — runs without a
// database. Read-phase lookups are gone (the importer never reads catalog
// content any more); the only SELECTs are the preflight verifications.
class FakeCatalogConnection : public ICatalogConnection {
public:
    // ── Preflight knobs ──
    std::string database_name = "kepler1007";
    long long table_count = 13;
    // schema_migrations rows (version, name, checksum_hex) the fake serves.
    // Defaults to the deterministic test migration set used by
    // make_options(); corrupt it to exercise migration-validity failures.
    std::vector<std::vector<DbValue>> migration_rows = {
        {fake_int(1), fake_text("foundation"),
         fake_text(std::string(64, '1'))},
        {fake_int(2), fake_text("bodies_and_orbits_core"),
         fake_text(std::string(64, '2'))},
        {fake_int(3), fake_text("provenance_and_clock"),
         fake_text(std::string(64, '3'))}};
    bool body_types_present = true;
    std::map<std::string, double> constants = {
        {"earth_mass_kg", 5.972e24},
        {"earth_radius_m", 6.371e6},
        {"solar_luminosity_w", 3.828e26},
        {"solar_mass_kg", 1.989e30},
        {"solar_radius_m", 6.957e8}};
    bool constants_text_value = false; // corrupt game_constants rendering
    // orbits is never written by the importer; the empty-catalog preflight
    // still counts it. Seed via this knob to test the refusal path.
    long long orbits_row_count = 0;

    // ── Failure injection ──
    bool fail_execute = false; // fails every write statement
    std::string execute_error = "fake execute failure";
    bool fail_commit = false;
    // Fails the Nth query (1-based; 0 = disabled). Used to exercise
    // preflight read failures BEFORE any transaction opens.
    std::size_t fail_query_after = 0;
    std::size_t query_count = 0;

    // ── Write log ──
    std::vector<std::string> statements;
    std::vector<std::string> param_texts;
    // Every SELECT seen by the importer (SQL contract regression guards;
    // bounded by the number of queries a run issues).
    std::vector<std::string> query_log;
    std::size_t insert_count = 0;
    int begin_count = 0;
    int commit_count = 0;
    int rollback_count = 0;

    // ── State tables (row layouts mirror the importer's INSERT shapes) ──
    // catalog_sources: source_id, source_key, display_name,
    //                  catalog_version, description
    std::vector<std::vector<DbValue>> sources;
    // systems: system_id, internal_designation, display_name
    std::vector<std::vector<DbValue>> systems;
    // system_catalog_ids: system_id, source_id, external_catalog_id
    std::vector<std::vector<DbValue>> catalog_ids;
    // celestial_bodies: body_id, type_key, local_designation,
    // display_name, mass_kg, mass_quality, radius_m, radius_quality,
    // luminosity_w, luminosity_quality, temperature_k, temperature_quality,
    // spectral_class
    std::vector<std::vector<DbValue>> bodies;
    // body_provenance: body_id, origin, source_id, external_object_id,
    // generation_run_id, body_seed, ingested_at, notes
    std::vector<std::vector<DbValue>> provenance;
    // catalog_observations: observation_id, external_object_id,
    // subject_system_id, subject_body_id, property_key, value_status,
    // value_double, value_text, unit, uncertainty_double, uncertainty_kind,
    // quality
    std::vector<std::vector<DbValue>> observations;
    // body_id -> system_id bookkeeping for the preflight body counts.
    std::map<std::int64_t, std::int64_t> body_system;
    std::vector<std::int64_t> obs_sources;

    std::int64_t source_seq = 0;
    std::int64_t system_seq = 0;
    std::int64_t body_seq = 0;
    std::int64_t observation_seq = 0;

    // ── Test seeding helpers (pre-populated catalog state; the empty-
    // catalog preflight must refuse any run over a non-empty table) ──
    void seed_system(const std::string& internal_designation,
                     const std::string& display_name) {
        systems.push_back({fake_int(++system_seq),
                           fake_text(internal_designation),
                           fake_text(display_name)});
    }
    void seed_source(const std::string& source_key,
                     const std::string& display_name,
                     const std::string& catalog_version,
                     const std::string& description) {
        sources.push_back({fake_int(++source_seq), fake_text(source_key),
                           fake_text(display_name), fake_text(catalog_version),
                           fake_text(description)});
    }

    // ── ICatalogConnection ──
    bool execute(std::string_view sql, const std::vector<DbParam>& params,
                 std::int64_t& last_insert_id_out,
                 std::string& error_out) override {
        statements.emplace_back(sql);
        for (const DbParam& param : params) {
            if (param.kind == DbParam::Kind::Text) {
                param_texts.push_back(param.text);
            }
        }
        last_insert_id_out = 0;
        if (fail_execute) {
            error_out = execute_error;
            return false;
        }
        const std::string table = fake_table_name(sql);
        ++insert_count;
        if (table == "catalog_sources") {
            sources.push_back({fake_int(++source_seq), fake_text(params[0].text),
                               fake_text(params[1].text),
                               fake_text(params[2].text),
                               fake_text(params[3].text)});
            last_insert_id_out = source_seq;
            return true;
        }
        if (table == "systems") {
            systems.push_back({fake_int(++system_seq),
                               fake_text(params[0].text),
                               fake_text(params[1].text)});
            last_insert_id_out = system_seq;
            return true;
        }
        if (table == "system_catalog_ids") {
            catalog_ids.push_back(
                {fake_int(params[0].integer), fake_int(params[1].integer),
                 fake_text(params[2].text)});
            return true;
        }
        if (table == "celestial_bodies") {
            const bool star = sql.find("'star'") != std::string::npos;
            std::vector<DbValue> row;
            row.push_back(fake_int(++body_seq));
            row.push_back(fake_text(star ? "star" : "planet"));
            std::size_t cursor = 0;
            if (star) {
                row.push_back(fake_null()); // local_designation
                cursor = 1;                 // params: system_id, display_name
            } else {
                row.push_back(fake_text(params[1].text));
                cursor = 2; // params: system_id, local_designation
            }
            row.push_back(fake_text(params[cursor].text)); // display_name
            for (std::size_t i = cursor + 1; i < params.size(); ++i) {
                row.push_back(fake_param_to_value(params[i]));
            }
            bodies.push_back(row);
            body_system[body_seq] = params[0].integer; // system_id
            last_insert_id_out = body_seq;
            return true;
        }
        if (table == "body_provenance") {
            provenance.push_back(
                {fake_int(params[0].integer), fake_text("catalog"),
                 fake_int(params[1].integer), fake_text(params[2].text),
                 fake_null(), fake_null(), fake_text(params[3].text),
                 fake_text(params[4].text)});
            return true;
        }
        if (table == "catalog_observations") {
            std::vector<DbValue> row;
            row.push_back(fake_int(++observation_seq));
            row.push_back(fake_text(params[1].text)); // external_object_id
            row.push_back(fake_int(params[2].integer)); // subject_system_id
            row.push_back(params[3].kind == DbParam::Kind::Null
                              ? fake_null()
                              : fake_int(params[3].integer));
            row.push_back(fake_text(params[4].text)); // property_key
            row.push_back(fake_text(params[5].text)); // value_status
            row.push_back(fake_param_to_value(params[6])); // value_double
            row.push_back(fake_param_to_value(params[7])); // value_text
            row.push_back(fake_param_to_value(params[8])); // unit
            row.push_back(fake_param_to_value(params[9])); // uncertainty
            row.push_back(fake_text(params[10].text));     // uncertainty_kind
            row.push_back(fake_text("reported"));          // quality
            observations.push_back(row);
            obs_sources.push_back(params[0].integer); // source_id
            return true;
        }
        error_out = "fake: unknown INSERT INTO '" + table + "'";
        return false;
    }

    bool query(std::string_view sql, const std::vector<DbParam>& params,
               std::vector<std::vector<DbValue>>& rows_out,
               std::string& error_out) override {
        rows_out.clear();
        query_log.emplace_back(sql);
        ++query_count;
        if (fail_query_after > 0 && query_count >= fail_query_after) {
            error_out = "fake query failure";
            return false;
        }
        if (sql.find("SELECT DATABASE()") != std::string::npos) {
            rows_out.push_back({fake_text(database_name)});
            return true;
        }
        if (sql.find("information_schema.tables") != std::string::npos) {
            rows_out.push_back({fake_int(table_count)});
            return true;
        }
        // The empty-catalog preflight's per-table COUNT(*). Dispatched
        // before any bare-table-name branch: the importer issues NO other
        // catalog reads, and the legacy resolve/compare lookups (which
        // indexed `params`) are gone.
        constexpr std::string_view kCountPrefix = "SELECT COUNT(*) FROM ";
        if (sql.rfind(kCountPrefix, 0) == 0) {
            std::size_t end = kCountPrefix.size();
            while (end < sql.size() && sql[end] != ' ' && sql[end] != ';' &&
                   sql[end] != '\n') {
                ++end;
            }
            const std::string table(std::string_view(sql).substr(
                kCountPrefix.size(), end - kCountPrefix.size()));
            long long count = -1;
            if (table == "catalog_sources") {
                count = static_cast<long long>(sources.size());
            } else if (table == "systems") {
                count = static_cast<long long>(systems.size());
            } else if (table == "system_catalog_ids") {
                count = static_cast<long long>(catalog_ids.size());
            } else if (table == "celestial_bodies") {
                count = static_cast<long long>(bodies.size());
            } else if (table == "catalog_observations") {
                count = static_cast<long long>(observations.size());
            } else if (table == "body_provenance") {
                count = static_cast<long long>(provenance.size());
            } else if (table == "orbits") {
                count = orbits_row_count;
            }
            if (count < 0) {
                error_out = "fake: unhandled COUNT(*) FROM '" + table + "'";
                return false;
            }
            rows_out.push_back({fake_int(count)});
            return true;
        }
        if (sql.find("FROM schema_migrations") != std::string::npos) {
            for (const auto& row : migration_rows) {
                rows_out.push_back(row);
            }
            return true;
        }
        if (sql.find("body_types") != std::string::npos) {
            if (body_types_present) {
                rows_out.push_back({fake_text("planet")});
                rows_out.push_back({fake_text("star")});
            }
            return true;
        }
        if (sql.find("game_constants") != std::string::npos) {
            for (const auto& [key, value] : constants) {
                rows_out.push_back({fake_text(key),
                                    constants_text_value
                                        ? fake_text(std::to_string(value))
                                        : fake_double(value)});
            }
            return true;
        }
        error_out = "fake: unhandled query: " + std::string(sql.substr(0, 60));
        return false;
    }

    bool begin(std::string& error_out) override {
        ++begin_count;
        error_out.clear();
        return true;
    }
    bool commit(std::string& error_out) override {
        ++commit_count;
        if (fail_commit) {
            error_out = "fake commit failure";
            return false;
        }
        return true;
    }
    bool rollback(std::string& error_out) override {
        ++rollback_count;
        error_out.clear();
        return true;
    }
};

// ── Importer fixture (2 systems × 1 planet each) ──────────────────────────

struct ImportFixture {
    Snapshot snapshot;
    SelectionResult selection;
    CacheMetadata meta;
};

ImportFixture make_import_fixture() {
    ImportFixture fixture;
    std::vector<HostSpec> hosts;
    hosts.push_back(HostSpec{"Kepler-1007", 1, 1, 1});
    hosts.push_back(HostSpec{"Host-001", 1, 1, 1});
    fixture.snapshot = build_fixture_snapshot(hosts);
    fixture.selection = select_systems(fixture.snapshot, 2);
    fixture.meta = fixture_meta();
    return fixture;
}

// Deterministic expected-migration set matching FakeCatalogConnection's
// default migration_rows (the importer compares version + name + checksum
// exactly; the tool layer normally computes these from the repo files).
std::vector<ExpectedMigration> test_expected_migrations() {
    return {{1, "foundation", std::string(64, '1')},
            {2, "bodies_and_orbits_core", std::string(64, '2')},
            {3, "provenance_and_clock", std::string(64, '3')}};
}

ImportOptions make_options(bool dry_run, std::size_t fault_after = 0) {
    ImportOptions options;
    options.ingest_batch = "k1007-004-test-batch";
    options.dry_run = dry_run;
    options.fault_after = fault_after;
    options.expected_migrations = test_expected_migrations();
    return options;
}

// ── TST6: dry run performs no writes; counts are "would" counts ───────────

void test_importer_dry_run() {
    const ImportFixture fixture = make_import_fixture();
    CHECK_MSG(fixture.selection.ok, "import fixture selection succeeds");
    FakeCatalogConnection fake;
    CatalogImporter importer(fake);
    ImportReport report;
    std::string error;
    CHECK_MSG(importer.run(fixture.snapshot, fixture.selection, fixture.meta,
                           make_options(true), report, error),
              "dry run succeeds");
    if (!error.empty()) {
        std::cerr << "  detail: " << error << '\n';
    }
    CHECK_MSG(report.dry_run && !report.committed,
              "dry run reports dry_run and no commit");
    CHECK_MSG(report.source_id == -1,
              "dry run with an absent source uses the -1 sentinel");
    CHECK_MSG(fake.insert_count == 0, "dry run executes zero writes");
    CHECK_MSG(fake.begin_count == 0 && fake.commit_count == 0 &&
                  fake.rollback_count == 0,
              "dry run opens no transaction");
    CHECK_MSG(!fake.query_log.empty(),
              "dry run still performs the preflight verifications");
    CHECK_MSG(report.counts.systems_created == 2 &&
                  report.counts.catalog_ids_created == 2 &&
                  report.counts.bodies_created == 4 &&
                  report.counts.provenance_created == 4,
              "dry run counts match the would-be writes");
    CHECK_MSG(report.counts.observations_created > 0,
              "dry run counts the would-be observations");
    CHECK_MSG(fake.systems.empty() && fake.bodies.empty() &&
                  fake.observations.empty(),
              "dry run leaves the fake state untouched");
}

// ── TST7: initialization, then second-init refusal (zero changes) ─────────

void test_importer_init_then_second_init_refused() {
    const ImportFixture fixture = make_import_fixture();
    FakeCatalogConnection fake;
    CatalogImporter importer(fake);

    ImportReport first;
    std::string error;
    CHECK_MSG(importer.run(fixture.snapshot, fixture.selection, fixture.meta,
                           make_options(false), first, error),
              "first initialization succeeds");
    if (!error.empty()) {
        std::cerr << "  detail: " << error << '\n';
    }
    CHECK_MSG(first.committed && !first.dry_run,
              "first initialization commits");
    CHECK_MSG(first.source_id >= 1, "source row created with a positive id");
    CHECK_MSG(first.counts.systems_created == 2 &&
                  first.counts.catalog_ids_created == 2 &&
                  first.counts.bodies_created == 4 &&
                  first.counts.provenance_created == 4 &&
                  first.counts.observations_created > 0,
              "first initialization creates everything once");
    const std::size_t inserts_after_first = fake.insert_count;
    CHECK_MSG(inserts_after_first ==
                  1 + first.counts.systems_created +
                      first.counts.catalog_ids_created +
                      first.counts.bodies_created +
                      first.counts.provenance_created +
                      first.counts.observations_created,
              "write count equals the statement identity (1 source + rows)");
    CHECK_MSG(fake.bodies.size() == 4 && fake.provenance.size() == 4 &&
                  fake.systems.size() == 2 && fake.catalog_ids.size() == 2,
              "fake state holds exactly one row per record");
    const std::size_t queries_after_first = fake.query_log.size();
    const int begins_after_first = fake.begin_count;

    // Second initialization over the now-initialized catalog: refused by
    // the empty-catalog preflight BEFORE any transaction opens, with the
    // explicit "already initialized" diagnostic naming the populated
    // tables, and zero changes anywhere.
    error.clear();
    ImportReport second;
    CHECK_MSG(!importer.run(fixture.snapshot, fixture.selection, fixture.meta,
                            make_options(false), second, error),
              "second initialization is refused");
    CHECK_MSG(error.find("already initialized") != std::string::npos,
              "the refusal diagnostic says 'already initialized'");
    CHECK_MSG(error.find("systems") != std::string::npos &&
                  error.find("catalog_sources") != std::string::npos,
              "the refusal names the populated catalog tables");
    CHECK_MSG(fake.insert_count == inserts_after_first,
              "the refused run executes zero insert statements");
    CHECK_MSG(fake.begin_count == begins_after_first &&
                  fake.commit_count == 1 && fake.rollback_count == 0,
              "the refused run opens no transaction at all");
    CHECK_MSG(fake.query_log.size() > queries_after_first,
              "the refused run still performs the preflight read verifications");
    CHECK_MSG(fake.observations.size() == first.counts.observations_created &&
                  fake.bodies.size() == 4 && fake.provenance.size() == 4,
              "the refused run creates no duplicate rows");
    CHECK_MSG(!second.committed, "the refused run is not committed");
}

// ── TST6: pre-populated catalog tables refuse the run (fail closed) ───────

void test_importer_populated_catalog_refusal() {
    const ImportFixture fixture = make_import_fixture();

    auto expect_refusal = [&](const char* what,
                              const std::string& expected_table,
                              std::function<void(FakeCatalogConnection&)>
                                  seed) {
        FakeCatalogConnection fake;
        seed(fake);
        CatalogImporter importer(fake);
        ImportReport report;
        std::string error;
        CHECK_MSG(!importer.run(fixture.snapshot, fixture.selection,
                                fixture.meta, make_options(false), report,
                                error),
                  std::string("populated catalog refuses: ") + what);
        CHECK_MSG(error.find("already initialized") != std::string::npos,
                  std::string("refusal says 'already initialized': ") + what);
        CHECK_MSG(error.find(expected_table) != std::string::npos,
                  std::string("refusal names the populated table: ") + what);
        CHECK_MSG(fake.insert_count == 0,
                  std::string("refused run writes nothing: ") + what);
        CHECK_MSG(fake.begin_count == 0 && fake.rollback_count == 0 &&
                      fake.commit_count == 0,
                  std::string("refused run opens no transaction: ") + what);
    };

    expect_refusal(
        "existing source row", "catalog_sources",
        [](FakeCatalogConnection& fake) {
            fake.seed_source("nasa-nexsci-pscomppars", "Other Catalog",
                             "20261214T101530Z", "irrelevant");
        });
    expect_refusal(
        "existing system row", "systems", [](FakeCatalogConnection& fake) {
            fake.seed_system("Host-001", "Someone Else");
        });
    expect_refusal("orphan orbit row", "orbits",
                   [](FakeCatalogConnection& fake) {
                       fake.orbits_row_count = 1;
                   });
}

// ── TST6: migration-validity preflight (version/name/checksum contract) ───

void test_importer_migration_guard() {
    const ImportFixture fixture = make_import_fixture();

    auto expect_refusal =
        [&](const char* what, const std::string& expected_fragment,
            std::function<void(FakeCatalogConnection&, ImportOptions&)>
                corrupt) {
            FakeCatalogConnection fake;
            ImportOptions options = make_options(false);
            corrupt(fake, options);
            CatalogImporter importer(fake);
            ImportReport report;
            std::string error;
            CHECK_MSG(!importer.run(fixture.snapshot, fixture.selection,
                                    fixture.meta, options, report, error),
                      std::string("migration deviation refuses: ") + what);
            CHECK_MSG(error.find(expected_fragment) != std::string::npos,
                      std::string("migration error names the deviation: ") +
                          what);
            CHECK_MSG(fake.insert_count == 0,
                      std::string("refused run writes nothing: ") + what);
            CHECK_MSG(fake.begin_count == 0 && fake.rollback_count == 0 &&
                          fake.commit_count == 0,
                      std::string("refused run opens no transaction: ") +
                          what);
        };

    expect_refusal(
        "no expected migrations provided", "no expected migrations",
        [](FakeCatalogConnection&, ImportOptions& options) {
            options.expected_migrations.clear();
        });
    expect_refusal(
        "no migrations installed", "schema_migrations has 0 row(s)",
        [](FakeCatalogConnection& fake, ImportOptions&) {
            fake.migration_rows.clear();
        });
    expect_refusal(
        "missing version row", "missing version 2",
        [](FakeCatalogConnection& fake, ImportOptions&) {
            // Keep the row count equal to the expected set so the
            // per-version lookup (not the count check) fails: remove
            // version 2 and add an unexpected version 4.
            fake.migration_rows.erase(fake.migration_rows.begin() + 1);
            fake.migration_rows.push_back(
                {fake_int(4), fake_text("surprise"),
                 fake_text(std::string(64, '4'))});
        });
    expect_refusal(
        "name mismatch", "different name",
        [](FakeCatalogConnection& fake, ImportOptions&) {
            fake.migration_rows[1][1] = fake_text("tampered_name");
        });
    expect_refusal(
        "checksum mismatch", "checksum does not match",
        [](FakeCatalogConnection& fake, ImportOptions&) {
            fake.migration_rows[2][2] = fake_text(std::string(64, '9'));
        });
    expect_refusal(
        "extra history row", "has 4 row(s), expected 3",
        [](FakeCatalogConnection& fake, ImportOptions&) {
            fake.migration_rows.push_back(
                {fake_int(4), fake_text("surprise"),
                 fake_text(std::string(64, '4'))});
        });
}

// ── TST7: fault injection, rollback, commit-final semantics ───────────────

void test_importer_fault_and_rollback() {
    const ImportFixture fixture = make_import_fixture();

    // Fault after 3 write statements: abort, rollback, no commit.
    {
        FakeCatalogConnection fake;
        CatalogImporter importer(fake);
        ImportReport report;
        std::string error;
        CHECK_MSG(!importer.run(fixture.snapshot, fixture.selection,
                                fixture.meta, make_options(false, 3), report,
                                error),
                  "fault injection fails the run");
        CHECK_MSG(error.find("fault injection") != std::string::npos &&
                      error.find("3 write statement") != std::string::npos,
                  "the fault error is explicit and bounded");
        CHECK_MSG(fake.insert_count == 3,
                  "exactly the configured number of writes landed");
        CHECK_MSG(fake.rollback_count == 1 && fake.commit_count == 0 &&
                      !report.committed,
                  "the aborted transaction is rolled back, never committed");
    }
    // Write failure inside the transaction: rollback, no commit.
    {
        FakeCatalogConnection fake;
        fake.fail_execute = true;
        CatalogImporter importer(fake);
        ImportReport report;
        std::string error;
        CHECK_MSG(!importer.run(fixture.snapshot, fixture.selection,
                                fixture.meta, make_options(false), report,
                                error),
                  "execute failure fails the run");
        CHECK_MSG(error == "fake execute failure",
                  "the connection error propagates verbatim");
        CHECK_MSG(fake.rollback_count == 1 && fake.commit_count == 0,
                  "execute failure rolls back");
    }
    // Preflight query failure: refused BEFORE any transaction opens.
    {
        FakeCatalogConnection fake;
        fake.fail_query_after = 1;
        CatalogImporter importer(fake);
        ImportReport report;
        std::string error;
        CHECK_MSG(!importer.run(fixture.snapshot, fixture.selection,
                                fixture.meta, make_options(false), report,
                                error),
                  "preflight query failure fails the run");
        CHECK_MSG(error == "fake query failure",
                  "the preflight query error propagates verbatim");
        CHECK_MSG(fake.insert_count == 0 && fake.begin_count == 0 &&
                      fake.rollback_count == 0 && fake.commit_count == 0,
                  "preflight failure performs no writes and no transaction");
    }
    // Commit failure is final: never rolled back after a commit attempt.
    {
        FakeCatalogConnection fake;
        fake.fail_commit = true;
        CatalogImporter importer(fake);
        ImportReport report;
        std::string error;
        CHECK_MSG(!importer.run(fixture.snapshot, fixture.selection,
                                fixture.meta, make_options(false), report,
                                error),
                  "commit failure fails the run");
        CHECK_MSG(error.rfind("commit failed", 0) == 0,
                  "the commit error is prefixed");
        CHECK_MSG(fake.rollback_count == 0,
                  "no rollback after a commit attempt (decision is final)");
        CHECK_MSG(!report.committed,
                  "failed commit is not reported committed");
    }
}

// ── TST6: preflight guard refuses wrong identity/schema/seeds ─────────────
//
// Every guard fires BEFORE a transaction opens: zero writes, zero
// transaction activity (owner decision 2026-12-14: preflight precedes
// begin()).

void test_importer_identity_guard() {
    const ImportFixture fixture = make_import_fixture();

    auto expect_guard = [&](const char* what,
                            const std::string& expected_fragment,
                            std::function<void(FakeCatalogConnection&)>
                                corrupt) {
        FakeCatalogConnection fake;
        corrupt(fake);
        CatalogImporter importer(fake);
        ImportReport report;
        std::string error;
        CHECK_MSG(!importer.run(fixture.snapshot, fixture.selection,
                                fixture.meta, make_options(false), report,
                                error),
                  std::string("guard refuses: ") + what);
        CHECK_MSG(error.find(expected_fragment) != std::string::npos,
                  std::string("guard error names the deviation: ") + what);
        CHECK_MSG(fake.insert_count == 0,
                  std::string("no writes before the guard passes: ") + what);
        CHECK_MSG(fake.begin_count == 0 && fake.rollback_count == 0 &&
                      fake.commit_count == 0,
                  std::string("guard fires before any transaction: ") + what);
    };

    expect_guard("wrong database", "not 'kepler1007'",
                 [](FakeCatalogConnection& fake) {
                     fake.database_name = "some_other_db";
                 });
    expect_guard("table count", "13 schema tables",
                 [](FakeCatalogConnection& fake) { fake.table_count = 12; });
    expect_guard("body types", "body_types",
                 [](FakeCatalogConnection& fake) {
                     fake.body_types_present = false;
                 });
    expect_guard("missing constant", "solar_mass_kg",
                 [](FakeCatalogConnection& fake) {
                     fake.constants.erase("solar_mass_kg");
                 });
    expect_guard("invalid constant", "invalid",
                 [](FakeCatalogConnection& fake) {
                     fake.constants["earth_radius_m"] = -1.0;
                 });
    expect_guard("non-numeric constant", "non-numeric",
                 [](FakeCatalogConnection& fake) {
                     fake.constants_text_value = true;
                 });
}

// ── TST6/TST7: write policy — no orbits, no updates, no secrets ───────────

void test_importer_write_policy() {
    const ImportFixture fixture = make_import_fixture();
    FakeCatalogConnection fake;
    CatalogImporter importer(fake);
    ImportReport report;
    std::string error;
    CHECK_MSG(importer.run(fixture.snapshot, fixture.selection, fixture.meta,
                           make_options(false), report, error),
              "write-policy run succeeds");

    bool saw_orbits = false;
    bool saw_update = false;
    bool saw_delete = false;
    bool saw_systems_insert = false;
    bool saw_observation_insert = false;
    for (const std::string& statement : fake.statements) {
        saw_orbits = saw_orbits || statement.find("orbits") != std::string::npos;
        saw_update = saw_update || statement.rfind("UPDATE", 0) == 0;
        saw_delete = saw_delete || statement.rfind("DELETE", 0) == 0;
        saw_systems_insert =
            saw_systems_insert || statement.find("INSERT INTO systems") !=
                                      std::string::npos;
        saw_observation_insert =
            saw_observation_insert ||
            statement.find("INSERT INTO catalog_observations") !=
                std::string::npos;
    }
    CHECK_MSG(!saw_orbits, "D-ORBITS: no orbits rows are ever written");
    CHECK_MSG(!saw_update && !saw_delete,
              "existing rows are never modified or deleted");
    CHECK_MSG(saw_systems_insert && saw_observation_insert,
              "systems and observation inserts were exercised");
    for (const std::string& statement : fake.statements) {
        if (statement.find("INSERT INTO systems") == std::string::npos) {
            continue;
        }
        CHECK_MSG(statement.find("'candidate'") != std::string::npos &&
                      statement.find("'kepler1007-inertial'") !=
                          std::string::npos,
              "systems rows use the pinned membership/frame literals");
        CHECK_MSG(statement.find("NULL, NULL, NULL, 'unknown'") !=
                      std::string::npos,
              "D-POSITION: positions stay NULL + 'unknown'");
    }
    for (const std::string& statement : fake.statements) {
        if (statement.find("INSERT INTO catalog_observations") ==
            std::string::npos) {
            continue;
        }
        CHECK_MSG(statement.find("NULL, 'reported', ?)") != std::string::npos,
              "observed_at is a NULL literal and quality is 'reported'");
    }
    // No credential-like material in any statement or bound parameter.
    for (const std::string& statement : fake.statements) {
        for (const char* forbidden :
             {"password", "PASSWORD", "://", "KEPLER", "mysql", "secret"}) {
            CHECK_MSG(statement.find(forbidden) == std::string::npos,
                      std::string("statement contains no '") + forbidden +
                          "'");
        }
    }
    for (const std::string& text : fake.param_texts) {
        CHECK_MSG(text.find("password") == std::string::npos &&
                      text.find("://") == std::string::npos,
              "bound parameter contains no credential-like material");
    }
}

// ── Pure helpers (no connection needed) ────────────────────────────────────

void test_importer_pure_helpers() {
    CHECK_MSG(derived_body_quality(std::nullopt) == "unknown" &&
                  derived_body_quality(1.0) == "measured",
              "body quality derives from value presence");

    CHECK_MSG(db_value_as_int64(fake_int(7)) == 7 &&
                  db_value_as_int64(fake_double(7.0)) == 7 &&
                  !db_value_as_int64(fake_double(7.5)) &&
                  !db_value_as_int64(fake_text("7")) &&
                  !db_value_as_int64(fake_null()),
              "int64 extraction is strict");

    ObservationRecord with_uncertainty;
    with_uncertainty.uncertainty = 0.5;
    ObservationRecord without_uncertainty;
    CHECK_MSG(planned_uncertainty_kind(with_uncertainty) == "sigma" &&
                  planned_uncertainty_kind(without_uncertainty) == "none",
              "uncertainty kind follows presence");

    // load_unit_constants against the fake.
    {
        FakeCatalogConnection fake;
        UnitConstants constants;
        std::string error;
        CHECK_MSG(load_unit_constants(fake, constants, error) &&
                      constants.solar_mass_kg == 1.989e30 &&
                      constants.earth_radius_m == 6.371e6,
              "unit constants load and validate from the fake");
        fake.constants_text_value = true;
        CHECK_MSG(!load_unit_constants(fake, constants, error) &&
                      error.find("non-numeric") != std::string::npos,
              "non-numeric constants fail closed");
    }
}

// ── TST4: fetch retry/backoff/Retry-After/size-cap policy (mocked
//            transport, deterministic sleeper/clock and jitter) ────────────

struct ScriptedOutcome {
    bool transport_ok{true};
    bool size_cap_exceeded{false};
    long status_code{200};
    std::string body;
    std::string retry_after;
    std::string transport_error;
};

ScriptedOutcome ok_response(long status, std::string body = std::string(),
                            std::string retry_after = std::string()) {
    ScriptedOutcome outcome;
    outcome.transport_ok = true;
    outcome.status_code = status;
    outcome.body = std::move(body);
    outcome.retry_after = std::move(retry_after);
    return outcome;
}

ScriptedOutcome transport_failure(std::string message) {
    ScriptedOutcome outcome;
    outcome.transport_ok = false;
    outcome.transport_error = std::move(message);
    return outcome;
}

ScriptedOutcome size_cap_abort() {
    ScriptedOutcome outcome;
    outcome.size_cap_exceeded = true;
    return outcome;
}

// Serves queued outcomes one per fetch call and records every URL.
class ScriptedTransport : public ITransport {
public:
    void queue(ScriptedOutcome outcome) {
        script_.push_back(std::move(outcome));
    }
    TransportOutcome fetch(const std::string& url) override {
        requested_urls_.push_back(url);
        if (script_.empty()) {
            // Never expected: the fetch loop is bounded by max_attempts and
            // every test queues exactly the outcomes its policy allows.
            TransportOutcome outcome;
            outcome.ok = false;
            outcome.error = "scripted transport: no queued outcome";
            return outcome;
        }
        const ScriptedOutcome scripted = script_.front();
        script_.erase(script_.begin());
        TransportOutcome outcome;
        outcome.ok = scripted.transport_ok;
        outcome.size_cap_exceeded = scripted.size_cap_exceeded;
        outcome.error = scripted.transport_error;
        outcome.response.status_code = scripted.status_code;
        outcome.response.body = scripted.body;
        outcome.response.retry_after = scripted.retry_after;
        return outcome;
    }
    const std::vector<std::string>& requested_urls() const {
        return requested_urls_;
    }

private:
    std::vector<ScriptedOutcome> script_;
    std::vector<std::string> requested_urls_;
};

// Records sleeps instead of performing them; `now` is pinned.
class RecordingSleeper : public ISleeper {
public:
    explicit RecordingSleeper(std::time_t fixed_now) : now_(fixed_now) {}
    void sleep_milliseconds(long long milliseconds) override {
        sleeps_.push_back(milliseconds);
    }
    std::time_t now() const override { return now_; }
    const std::vector<long long>& sleeps() const { return sleeps_; }

private:
    std::time_t now_;
    std::vector<long long> sleeps_;
};

// Fixed jitter draw (pinning the exact delay bounds).
class ConstantJitter : public JitterSource {
public:
    explicit ConstantJitter(double value) : value_(value) {}
    double uniform() override { return value_; }

private:
    double value_;
};

void test_fetch_retry_policy() {
    const std::string url =
        "https://provider.invalid/TAP/sync?query=pinned&format=csv";

    // 200 ⇒ success on the first attempt; no sleep; body passes through.
    {
        ScriptedTransport transport;
        transport.queue(ok_response(200, "body-bytes"));
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        const FetchPolicy policy; // defaults: 3 attempts, 2000ms base
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::Success &&
                      result.attempts == 1 && result.body == "body-bytes" &&
                      sleeper.sleeps().empty(),
                  "200 succeeds on the first attempt without sleeping");
        CHECK_MSG(transport.requested_urls().size() == 1 &&
                      transport.requested_urls()[0] == url,
                  "the transport received the exact request URL once");
    }

    // 503 then 200 ⇒ two attempts, one bounded sleep (base 2000, u=0.5).
    {
        ScriptedTransport transport;
        transport.queue(ok_response(503));
        transport.queue(ok_response(200, "ok"));
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        const FetchPolicy policy;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::Success &&
                      result.attempts == 2 && result.body == "ok",
              "a retryable 503 recovers on the second attempt");
        CHECK_MSG(sleeper.sleeps().size() == 1 && sleeper.sleeps()[0] == 1500,
              "the first backoff sleep is d/2 + u*d/2 = 1500ms");
    }

    // All attempts retryable ⇒ exhausted after exactly max_attempts.
    {
        ScriptedTransport transport;
        for (int i = 0; i < 3; ++i) {
            transport.queue(ok_response(503));
        }
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        const FetchPolicy policy;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::AbortedRetryExhausted &&
                      result.attempts == 3,
              "persistent 503 exhausts the attempt budget");
        CHECK_MSG(result.error.find("persisted after 3 attempt(s)") !=
                      std::string::npos,
              "the exhaustion error is explicit");
        CHECK_MSG(sleeper.sleeps().size() == 2 && sleeper.sleeps()[0] == 1500 &&
                      sleeper.sleeps()[1] == 3000,
              "backoff doubles: 1500ms then 3000ms");
        CHECK_MSG(transport.requested_urls().size() == 3,
              "exactly max_attempts requests were made");
    }

    // Every retryable status recovers.
    for (const long status : {429L, 500L, 502L, 504L}) {
        ScriptedTransport transport;
        transport.queue(ok_response(status));
        transport.queue(ok_response(200, "recovered"));
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        const FetchPolicy policy;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::Success &&
                      result.attempts == 2,
              std::string("HTTP ") + std::to_string(status) +
                  " is retryable and recovers");
    }

    // 403 ⇒ immediate block, no retry, no sleep (no evasion by design).
    {
        ScriptedTransport transport;
        transport.queue(ok_response(403));
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        const FetchPolicy policy;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::AbortedBlocked &&
                      result.attempts == 1 && sleeper.sleeps().empty(),
              "403 aborts immediately without retry or sleep");
        CHECK_MSG(result.error.find("403") != std::string::npos &&
                      result.error.find("without evasion") !=
                          std::string::npos,
              "the blocked error states the stop rule");
        CHECK_MSG(transport.requested_urls().size() == 1,
              "a blocked provider gets exactly one request");
    }

    // Non-retryable non-200 ⇒ abort without retry.
    {
        ScriptedTransport transport;
        transport.queue(ok_response(404));
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        const FetchPolicy policy;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::AbortedHttp &&
                      result.attempts == 1 && sleeper.sleeps().empty(),
              "404 is a non-retryable abort");
    }

    // Retry-After integer seconds overrides a shorter backoff.
    {
        ScriptedTransport transport;
        transport.queue(ok_response(503, std::string(), "7"));
        transport.queue(ok_response(200, "ok"));
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        const FetchPolicy policy;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::Success &&
                      sleeper.sleeps().size() == 1 &&
                      sleeper.sleeps()[0] == 7000,
              "Retry-After 7s is honored exactly (max of backoff and wait)");
    }

    // Retry-After at the ceiling is allowed; one second over aborts.
    {
        ScriptedTransport transport;
        transport.queue(ok_response(503, std::string(), "  300  "));
        transport.queue(ok_response(200, "ok"));
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        const FetchPolicy policy;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::Success &&
                      sleeper.sleeps().size() == 1 &&
                      sleeper.sleeps()[0] == 300000,
              "a Retry-After exactly at the ceiling is honored");
    }
    {
        ScriptedTransport transport;
        transport.queue(ok_response(503, std::string(), "301"));
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        const FetchPolicy policy;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::AbortedRetryAfterTooLong &&
                      result.attempts == 1 && sleeper.sleeps().empty(),
              "an over-ceiling Retry-After aborts without sleeping");
        CHECK_MSG(result.error.find("ceiling") != std::string::npos,
              "the over-ceiling error names the ceiling");
    }

    // Retry-After HTTP-date relative to the pinned clock.
    {
        ScriptedTransport transport;
        transport.queue(
            ok_response(503, std::string(), "Thu, 01 Jan 1970 00:00:30 GMT"));
        transport.queue(ok_response(200, "ok"));
        RecordingSleeper sleeper(0); // now = epoch
        ConstantJitter jitter(0.5);
        const FetchPolicy policy;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::Success &&
                      sleeper.sleeps().size() == 1 &&
                      sleeper.sleeps()[0] == 30000,
              "an HTTP-date Retry-After 30s out is honored");
    }
    {
        ScriptedTransport transport;
        transport.queue(
            ok_response(503, std::string(), "Thu, 01 Jan 1970 00:00:00 GMT"));
        transport.queue(ok_response(200, "ok"));
        RecordingSleeper sleeper(100); // now = epoch + 100s: date is past
        ConstantJitter jitter(0.5);
        const FetchPolicy policy;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::Success &&
                      sleeper.sleeps().size() == 1 &&
                      sleeper.sleeps()[0] == 1500,
              "a past HTTP-date clamps to zero and falls back to backoff");
    }

    // Unparseable Retry-After falls back to plain backoff.
    {
        ScriptedTransport transport;
        transport.queue(ok_response(503, std::string(), "abc"));
        transport.queue(ok_response(200, "ok"));
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        const FetchPolicy policy;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::Success &&
                      sleeper.sleeps().size() == 1 &&
                      sleeper.sleeps()[0] == 1500,
              "an unparseable Retry-After falls back to backoff");
    }

    // Transport-level failures retry until the budget is exhausted.
    {
        ScriptedTransport transport;
        for (int i = 0; i < 3; ++i) {
            transport.queue(transport_failure("network unreachable"));
        }
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        const FetchPolicy policy;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::AbortedRetryExhausted &&
                      result.attempts == 3,
              "transport failures consume the attempt budget");
        CHECK_MSG(result.error.find("transport failure after 3 attempt(s)") !=
                      std::string::npos,
              "the transport exhaustion error is explicit");
        CHECK_MSG(sleeper.sleeps().size() == 2 && sleeper.sleeps()[0] == 1500 &&
                      sleeper.sleeps()[1] == 3000,
              "transport failures back off identically");
    }
    {
        ScriptedTransport transport;
        transport.queue(transport_failure("timeout"));
        transport.queue(ok_response(200, "ok"));
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        const FetchPolicy policy;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::Success &&
                      result.attempts == 2 && sleeper.sleeps().size() == 1,
              "a transient transport failure recovers");
    }

    // Mid-download size cap abort ⇒ never retried.
    {
        ScriptedTransport transport;
        transport.queue(size_cap_abort());
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        const FetchPolicy policy;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::AbortedSizeCap &&
                      result.attempts == 1 && sleeper.sleeps().empty(),
              "a mid-download size cap abort is final");
    }
    // Defense in depth: a 200 whose body exceeds the cap also aborts.
    {
        ScriptedTransport transport;
        transport.queue(ok_response(200, std::string(13, 'x')));
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        FetchPolicy policy;
        policy.max_response_bytes = 10;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::AbortedSizeCap &&
                      result.attempts == 1,
              "an over-cap 200 body is rejected on inspection");
    }

    // max_delay ceiling: base 1000, ceiling 2500, u=0.5 ⇒ [750, 1500, 1875].
    {
        ScriptedTransport transport;
        for (int i = 0; i < 4; ++i) {
            transport.queue(ok_response(503));
        }
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        FetchPolicy policy;
        policy.max_attempts = 4;
        policy.base_delay = std::chrono::milliseconds(1000);
        policy.max_delay = std::chrono::milliseconds(2500);
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::AbortedRetryExhausted &&
                      result.attempts == 4,
              "the ceiling policy still terminates at max_attempts");
        CHECK_MSG(sleeper.sleeps().size() == 3 && sleeper.sleeps()[0] == 750 &&
                      sleeper.sleeps()[1] == 1500 && sleeper.sleeps()[2] ==
                          1875,
              "backoff is capped by max_delay: 750, 1500, 1875");
    }

    // Single-attempt policy never sleeps.
    {
        ScriptedTransport transport;
        transport.queue(ok_response(503));
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        FetchPolicy policy;
        policy.max_attempts = 1;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::AbortedRetryExhausted &&
                      result.attempts == 1 && sleeper.sleeps().empty(),
              "max_attempts=1 gives exactly one request and no sleep");
    }

    // Degenerate policy fails closed without touching the transport.
    {
        ScriptedTransport transport;
        RecordingSleeper sleeper(0);
        ConstantJitter jitter(0.5);
        FetchPolicy policy;
        policy.max_attempts = 0;
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(!result.error.empty() &&
                      result.error.find("max_attempts >= 1") !=
                          std::string::npos,
              "max_attempts=0 is refused with an explicit error");
        CHECK_MSG(result.attempts == 0 &&
                      transport.requested_urls().empty(),
              "a refused policy performs no requests");
    }

    // SeededJitter: deterministic and within [0,1); real backoff sleeps
    // stay inside the documented [d/2, d] bounds.
    {
        SeededJitter first(42);
        SeededJitter second(42);
        bool deterministic = true;
        for (int i = 0; i < 32; ++i) {
            const double a = first.uniform();
            const double b = second.uniform();
            deterministic = deterministic && a == b && a >= 0.0 && a < 1.0;
        }
        CHECK_MSG(deterministic,
              "SeededJitter is deterministic and confined to [0,1)");

        ScriptedTransport transport;
        for (int i = 0; i < 3; ++i) {
            transport.queue(ok_response(503));
        }
        RecordingSleeper sleeper(0);
        SeededJitter jitter(123);
        const FetchPolicy policy; // base 2000 ⇒ d = 2000 then 4000
        const FetchResult result =
            fetch_with_retries(transport, policy, url, sleeper, jitter);
        CHECK_MSG(result.status == FetchStatus::AbortedRetryExhausted &&
                      sleeper.sleeps().size() == 2 &&
                      sleeper.sleeps()[0] >= 1000 &&
                      sleeper.sleeps()[0] <= 2000 &&
                      sleeper.sleeps()[1] >= 2000 && sleeper.sleeps()[1] <=
                          4000,
              "seeded-jitter sleeps stay within the [d/2, d] bounds");
    }

    // Status texts exist for every status (logging contract).
    CHECK_MSG(fetch_status_text(FetchStatus::Success) != nullptr &&
                  fetch_status_text(FetchStatus::AbortedBlocked) != nullptr &&
                  fetch_status_text(FetchStatus::AbortedHttp) != nullptr &&
                  fetch_status_text(FetchStatus::AbortedRetryExhausted) !=
                      nullptr &&
                  fetch_status_text(FetchStatus::AbortedRetryAfterTooLong) !=
                      nullptr &&
                  fetch_status_text(FetchStatus::AbortedSizeCap) != nullptr,
              "every fetch status has a text");
}

// ── TST4: HTTP-date and Retry-After parsing units ─────────────────────────

void test_http_date_and_retry_after() {
    std::time_t epoch = -1;
    CHECK_MSG(parse_http_date("Sun, 06 Nov 1994 08:49:37 GMT", epoch) &&
                  epoch == 784111777,
              "IMF-fixdate parses to the canonical epoch");
    CHECK_MSG(parse_http_date("Thu, 01 Jan 1970 00:00:00 GMT", epoch) &&
                  epoch == 0,
              "the Unix epoch parses");
    CHECK_MSG(parse_http_date("Wed, 29 Feb 2024 00:00:00 GMT", epoch) &&
                  epoch == 1709164800,
              "a leap day in a leap year parses");
    CHECK_MSG(parse_http_date("29 Feb 2000 00:00:00 GMT", epoch) &&
                  epoch == 951782400,
              "the weekday prefix is optional; 2000 is a leap year");
    CHECK_MSG(!parse_http_date("Sun, 32 Nov 1994 08:49:37 GMT", epoch),
              "an out-of-range day fails");
    CHECK_MSG(!parse_http_date("Sun, 29 Feb 2023 00:00:00 GMT", epoch),
              "Feb 29 in a non-leap year fails");
    CHECK_MSG(!parse_http_date("Sun, 29 Feb 2100 00:00:00 GMT", epoch),
              "Feb 29 in century non-leap 2100 fails");
    CHECK_MSG(!parse_http_date("Sun, 06 Nov 1994 24:49:37 GMT", epoch),
              "hour 24 fails");
    CHECK_MSG(!parse_http_date("Sun, 06 Nov 1994 08:49:37", epoch),
              "a missing GMT suffix fails");
    CHECK_MSG(!parse_http_date("Sun, 06 Nov 1994 08:49:37 GMTX", epoch),
              "trailing garbage fails");
    CHECK_MSG(!parse_http_date("Thu, 01 Jan 1969 00:00:00 GMT", epoch),
              "years before 1970 fail");
    CHECK_MSG(!parse_http_date("garbage", epoch) &&
                  !parse_http_date("", epoch),
              "non-date input fails");

    long long wait = -1;
    CHECK_MSG(parse_retry_after("7", 0, wait) && wait == 7000,
              "integer Retry-After becomes milliseconds");
    CHECK_MSG(parse_retry_after("  12  ", 0, wait) && wait == 12000,
              "surrounding whitespace is trimmed");
    CHECK_MSG(parse_retry_after("0", 0, wait) && wait == 0,
              "zero Retry-After is valid");
    CHECK_MSG(parse_retry_after("Thu, 01 Jan 1970 00:00:30 GMT", 0, wait) &&
                  wait == 30000,
              "HTTP-date Retry-After is relative to now");
    CHECK_MSG(parse_retry_after("Thu, 01 Jan 1970 00:00:00 GMT", 100, wait) &&
                  wait == 0,
              "a past HTTP-date clamps to zero");
    CHECK_MSG(!parse_retry_after("", 0, wait), "an empty header fails");
    CHECK_MSG(!parse_retry_after("abc", 0, wait), "non-date text fails");
    CHECK_MSG(!parse_retry_after("1234567890123456", 0, wait),
              "an overlong digit string is not accepted as seconds");
}

// ── TST5: durable snapshot cache (checksums, atomic writes, resume) ───────

// Fresh test directory under the system temp dir; callers remove it.
std::filesystem::path make_test_dir(const std::string& label) {
    static int seq = 0;
    namespace fs = std::filesystem;
    fs::path dir = fs::temp_directory_path() /
                   ("k1007-catalog-test-" + label + "-" + std::to_string(++seq));
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    return dir;
}

void write_test_file(const std::filesystem::path& path,
                     const std::string& content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

void test_snapshot_cache() {
    // Name validation (path-traversal defense).
    CHECK_MSG(valid_snapshot_name("k1007-20261214T101530Z.snap") &&
                  valid_snapshot_name("a_b-c.0") &&
                  !valid_snapshot_name("") &&
                  !valid_snapshot_name("bad/name") &&
                  !valid_snapshot_name("bad\\name") &&
                  !valid_snapshot_name("bad name") &&
                  !valid_snapshot_name("bad:name") &&
                  !valid_snapshot_name("../escape"),
              "snapshot names are restricted to [A-Za-z0-9._-]");

    // Timestamp format.
    const std::string stamp = utc_timestamp_now();
    bool stamp_ok = stamp.size() == 16 && stamp[8] == 'T' && stamp[15] == 'Z';
    for (std::size_t i = 0; stamp_ok && i < stamp.size(); ++i) {
        if (i == 8 || i == 15) {
            continue;
        }
        stamp_ok = stamp[i] >= '0' && stamp[i] <= '9';
    }
    CHECK_MSG(stamp_ok, "utc_timestamp_now renders YYYYMMDDTHHMMSSZ");

    const std::string body =
        "hostname,pl_name\nKepler-1007,Kepler-1007 b\nKepler-1007,Kepler-1007 c\n";
    CacheMetadata meta;
    meta.endpoint = std::string(kTapSyncEndpoint);
    meta.url = std::string(kTapSyncEndpoint) + "?query=pinned&format=csv";
    meta.query = "select hostname, pl_name from pscomppars";
    meta.retrieved_utc = "20261214T101530Z";
    meta.sha256 = Sha256::hex_of(body);
    meta.byte_count = body.size();
    meta.row_count = 2;
    meta.precount = 42;

    const std::string name = "k1007-cache-test";
    const std::filesystem::path dir = make_test_dir("cache");
    const std::filesystem::path csv_path = dir / (name + ".csv");
    const std::filesystem::path meta_path = dir / (name + ".meta");
    std::string error;

    // Round trip.
    CHECK_MSG(save_snapshot(dir.string(), name, body, meta, error),
              "save_snapshot succeeds");
    if (!error.empty()) {
        std::cerr << "  detail: " << error << '\n';
    }
    CHECK_MSG(has_snapshot(dir.string(), name),
              "a saved snapshot is a cache-hit candidate");
    // Atomic write leaves no .part remnants.
    bool clean = true;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        clean = clean && entry.path().filename().string().find(".part") ==
                             std::string::npos;
    }
    CHECK_MSG(clean, "no .part remnants after a completed save");

    std::string loaded_body;
    CacheMetadata loaded_meta;
    CHECK_MSG(load_snapshot(dir.string(), name, loaded_body, loaded_meta,
                            error),
              "load_snapshot succeeds");
    if (!error.empty()) {
        std::cerr << "  detail: " << error << '\n';
    }
    CHECK_MSG(loaded_body == body, "the body round-trips byte-exactly");
    CHECK_MSG(loaded_meta.endpoint == meta.endpoint &&
                  loaded_meta.url == meta.url &&
                  loaded_meta.query == meta.query &&
                  loaded_meta.retrieved_utc == meta.retrieved_utc &&
                  loaded_meta.sha256 == meta.sha256 &&
                  loaded_meta.byte_count == meta.byte_count &&
                  loaded_meta.row_count == meta.row_count &&
                  loaded_meta.precount == meta.precount,
              "every metadata field round-trips");

    // Tampering: same-length body edit ⇒ checksum mismatch.
    std::string tampered = body;
    tampered[10] = tampered[10] == 'x' ? 'y' : 'x';
    CHECK_MSG(tampered.size() == body.size(),
              "the tamper fixture preserves the byte count");
    write_test_file(csv_path, tampered);
    CHECK_MSG(!load_snapshot(dir.string(), name, loaded_body, loaded_meta,
                             error) &&
                  error.find("checksum mismatch") != std::string::npos,
              "a same-length body tamper fails the checksum");
    write_test_file(csv_path, body); // restore

    // Tampering: recorded sha256 edited ⇒ mismatch.
    CacheMetadata sha_tampered = meta;
    sha_tampered.sha256 = std::string(64, sha_tampered.sha256[0] == '0'
                                             ? '1'
                                             : '0');
    write_test_file(meta_path, serialize_cache_metadata(sha_tampered));
    CHECK_MSG(!load_snapshot(dir.string(), name, loaded_body, loaded_meta,
                             error) &&
                  error.find("checksum mismatch") != std::string::npos,
              "a tampered recorded checksum fails closed");

    // Tampering: byte_count edited ⇒ size mismatch.
    CacheMetadata size_tampered = meta;
    size_tampered.byte_count = meta.byte_count + 1;
    write_test_file(meta_path, serialize_cache_metadata(size_tampered));
    CHECK_MSG(!load_snapshot(dir.string(), name, loaded_body, loaded_meta,
                             error) &&
                  error.find("byte_count") != std::string::npos,
              "a tampered byte_count fails closed");
    write_test_file(meta_path, serialize_cache_metadata(meta)); // restore

    // Missing body ⇒ cache miss, load fails closed.
    std::error_code ec;
    std::filesystem::remove(csv_path, ec);
    CHECK_MSG(!has_snapshot(dir.string(), name),
              "a missing body is not a cache hit");
    CHECK_MSG(!load_snapshot(dir.string(), name, loaded_body, loaded_meta,
                             error),
              "loading an incomplete snapshot fails");

    // Partial-download handling: .part files are invisible to readers and
    // removable; a .part-only directory is never a cache hit.
    const std::filesystem::path fresh = make_test_dir("partial");
    write_test_file(fresh / (name + ".csv.part"), "partial-bytes");
    write_test_file(fresh / (name + ".meta.part"), "endpoint=x\n");
    CHECK_MSG(!has_snapshot(fresh.string(), name),
              "a .part-only directory is not a cache hit");
    CHECK_MSG(remove_partial_snapshot(fresh.string(), name, error),
              "remove_partial_snapshot succeeds");
    CHECK_MSG(!std::filesystem::exists(fresh / (name + ".csv.part")) &&
                  !std::filesystem::exists(fresh / (name + ".meta.part")),
              "both .part files are gone");
    CHECK_MSG(remove_partial_snapshot(fresh.string(), name, error),
              "removing absent .part files is a no-op success");

    // Refusals: empty body, invalid names.
    CHECK_MSG(!save_snapshot(dir.string(), name, std::string(), meta, error) &&
                  error.find("empty") != std::string::npos,
              "an empty snapshot body is refused");
    CHECK_MSG(!save_snapshot(dir.string(), "bad/name", body, meta, error),
              "an invalid snapshot name is refused");
    CHECK_MSG(!has_snapshot(dir.string(), "bad/name") &&
                  !load_snapshot(dir.string(), "bad/name", loaded_body,
                                 loaded_meta, error) &&
                  !remove_partial_snapshot(dir.string(), "bad/name", error),
              "every cache operation rejects an invalid name");

    // Newline injection into metadata is refused at save time.
    CacheMetadata injected = meta;
    injected.query = "select 1\nsha256=forged";
    CHECK_MSG(!save_snapshot(dir.string(), "injected-name", body, injected,
                             error) &&
                  error.find("newline") != std::string::npos,
              "a metadata value with a newline is refused");

    // Metadata parsing contract.
    CacheMetadata parsed;
    CHECK_MSG(parse_cache_metadata(serialize_cache_metadata(meta), parsed,
                                   error) &&
                  parsed.sha256 == meta.sha256 &&
                  parsed.precount == meta.precount,
              "serialize/parse round-trips");
    const std::string base = serialize_cache_metadata(meta);
    CHECK_MSG(!parse_cache_metadata(base + "endpoint=INJECTED\n", parsed,
                                    error) &&
                  error.find("repeats key") != std::string::npos,
              "a repeated metadata key (newline-injection vector) fails");
    CHECK_MSG(!parse_cache_metadata(base + "unknown_key=x\n", parsed, error),
              "an unknown metadata key fails");
    CHECK_MSG(!parse_cache_metadata("garbage-line\n", parsed, error),
              "a line without '=' fails");
    // A valid metadata set with the sha256 line stripped out.
    std::string no_sha;
    {
        std::istringstream stream(serialize_cache_metadata(meta));
        std::string line;
        while (std::getline(stream, line)) {
            if (line.rfind("sha256=", 0) != 0) {
                no_sha += line;
                no_sha += '\n';
            }
        }
    }
    CHECK_MSG(!parse_cache_metadata(no_sha, parsed, error) &&
                  error.find("missing key") != std::string::npos,
              "a missing metadata key fails");
    std::string bad_count = base;
    {
        // byte_count=<n> ⇒ make it non-decimal.
        const std::size_t pos = bad_count.find("byte_count=");
        bad_count = bad_count.substr(0, pos + 11) + "abc\n" +
                    bad_count.substr(bad_count.find('\n', pos + 11) + 1);
    }
    CHECK_MSG(!parse_cache_metadata(bad_count, parsed, error),
              "a non-decimal metadata number fails");

    std::filesystem::remove_all(dir, ec);
    std::filesystem::remove_all(fresh, ec);
}

} // namespace

int main() {
    test_sha256_nist_vectors();
    test_tap_query_construction();
    test_csv_contract();
    test_selection_101_reproducible();
    test_selection_tiers();
    test_selection_rejections();
    test_parse_double_strict_bounds();
    test_unit_conversions();
    test_utc_timestamp_helper();
    test_normalize_system_happy_path();
    test_normalize_rejections();
    test_normalize_identity_fail_closed();
    test_importer_dry_run();
    test_importer_init_then_second_init_refused();
    test_importer_populated_catalog_refusal();
    test_importer_migration_guard();
    test_importer_fault_and_rollback();
    test_importer_identity_guard();
    test_importer_write_policy();
    test_importer_pure_helpers();
    test_fetch_retry_policy();
    test_http_date_and_retry_after();
    test_snapshot_cache();

    std::cout << (g_checks - g_failures) << "/" << g_checks
              << " checks passed\n";
    if (g_failures != 0) {
        std::cerr << g_failures << " check(s) FAILED\n";
        return 1;
    }
    std::cout << "ALL CATALOG CHECKS PASSED\n";
    return 0;
}