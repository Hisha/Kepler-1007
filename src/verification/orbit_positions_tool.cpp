// K1007-012 Phase 4: read-only orbit-position vehicle for the reconstruction
// comparison (REQ-012-008). Pure/offline — NO SDK, NO database, NO network:
// it reads an explicitly provided TSV dump of the `orbits` table and
// propagates every row with the production two-body Keplerian propagator
// (src/sim/kepler_propagation.hpp, the K1007-008 §3 reference operation
// order). It exists solely to turn "stable scientific content" into
// "stable propagated positions" across two clean rebuilds: identical orbit
// rows must yield bit-identical positions. K1007-013 Phase 3 (REQ-013-006)
// adds --hierarchical: positions composed through the parent hierarchy
// (moon -> planet -> star) instead of per-row focus-relative offsets.
//
// Input TSV (one row per active orbit, tab-separated, no header when the
// dump is produced with `mariadb --batch --skip-column-names`), columns in
// this exact order:
//   body_id  parent_body_id  semi_major_axis_m  eccentricity
//   inclination_deg  lon_asc_node_deg  arg_periapsis_deg
//   mean_anomaly_at_epoch_deg  epoch_game_us  mu_m3_s2
//
// Usage:
//   kepler1007-orbit-positions --orbits <tsv> --game-time-us <int64>
//     [--hierarchical]
//
// Two output modes:
//   default:            one line per orbit row, position RELATIVE TO THE
//                       ORBITAL FOCUS (the parent body) — the K1007-012
//                       mode, unchanged;
//   --hierarchical:     one line per orbit row, position RELATIVE TO THE
//                       CHAIN ANCHOR (K1007-013 Phase 3, REQ-013-006): the
//                       tool walks each row's parent_body_id chain through
//                       the dump itself (a parent with no orbit row in the
//                       dump is the anchor — for the full catalog dump that
//                       is the system's star) and composes the per-link
//                       two-body offsets bottom-up with the production
//                       propagator (sim/hierarchical_positions contract).
//                       Moon positions therefore include the parent
//                       planet's motion; planet rows are unchanged in
//                       value (single-link chains; the +0.0 accumulation is
//                       exact). The dump must contain the whole hierarchy
//                       (every planet AND every moon row); a dump missing
//                       intermediate parents silently shortens chains, so
//                       hierarchical mode is for complete dumps only (the
//                       server loader is the validating read path).
//
// Output: one line per orbit, sorted by body_id (the dump order is already
// body_id-ascending; the tool preserves input order and does not re-sort):
//   body_id \t x \t y \t z
// with x/y/z in scientific notation at full double precision (byte-stable,
// round-trip safe), in meters, on the inertial frame of the 3-1-3
// construction. Positions are relative to the orbital focus (default) or to
// the chain anchor (--hierarchical), never to the system's galactic origin
// (catalog system positions are unknown — all 101 systems are
// position_quality 'unknown').
//
// Exit codes: 0 success; 2 usage; 3 input/parse/propagation failure (any
// single bad row fails the whole run — fail closed, never a partial dump).

#include "sim/hierarchical_positions.hpp" // kMaxOrbitChainDepth (contract constant)
#include "sim/kepler_propagation.hpp"

#include <cmath>
#include <cstdint>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

constexpr int kExitUsage = 2;
constexpr int kExitInput = 3;

struct Args {
    std::filesystem::path orbits_path;
    bool have_game_time = false;
    std::int64_t game_time_us = 0;
    bool hierarchical = false;
};

// One parsed dump row (hierarchical mode only). The body_id text is kept
// verbatim for byte-faithful output; the integer form is used for parent
// matching.
struct DumpRow {
    std::size_t line_number = 0;
    std::string body_id_text;
    std::int64_t body_id = 0;
    std::int64_t parent_body_id = 0;
    kepler::sim::KeplerElements elements;
};

bool parse_args(int argc, char** argv, Args& out) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto next_value = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "kepler1007-orbit-positions: " << name
                          << " requires a value\n";
                std::exit(kExitUsage);
            }
            return argv[++i];
        };
        if (arg == "--orbits") {
            out.orbits_path = next_value("--orbits");
        } else if (arg == "--game-time-us") {
            const char* value = next_value("--game-time-us");
            errno = 0;
            char* end = nullptr;
            const long long parsed = std::strtoll(value, &end, 10);
            if (errno != 0 || end == value || *end != '\0') {
                std::cerr << "kepler1007-orbit-positions: --game-time-us "
                          << "must be a valid 64-bit integer\n";
                std::exit(kExitUsage);
            }
            out.game_time_us = static_cast<std::int64_t>(parsed);
            out.have_game_time = true;
        } else if (arg == "--hierarchical") {
            out.hierarchical = true;
        } else {
            std::cerr << "kepler1007-orbit-positions: unknown argument '"
                      << arg << "'\n";
            std::exit(kExitUsage);
        }
    }
    if (out.orbits_path.empty()) {
        std::cerr << "kepler1007-orbit-positions: --orbits <tsv> is required\n";
        std::exit(kExitUsage);
    }
    if (!out.have_game_time) {
        std::cerr << "kepler1007-orbit-positions: --game-time-us <int64> is "
                     "required\n";
        std::exit(kExitUsage);
    }
    return true;
}

// Splits a TSV line on tabs. Returns false when the line does not have
// exactly `expected` fields.
bool split_tsv(std::string_view line, std::size_t expected,
               std::vector<std::string_view>& fields_out) {
    fields_out.clear();
    std::size_t start = 0;
    while (true) {
        const std::size_t tab = line.find('\t', start);
        if (tab == std::string_view::npos) {
            fields_out.push_back(line.substr(start));
            break;
        }
        fields_out.push_back(line.substr(start, tab - start));
        start = tab + 1;
    }
    // A trailing '\n' (if the caller did not strip it) would land in the
    // last field; trim a single trailing carriage return defensively.
    if (!fields_out.empty()) {
        std::string_view& last = fields_out.back();
        if (!last.empty() && last.back() == '\r') {
            last.remove_suffix(1);
        }
    }
    return fields_out.size() == expected;
}

bool parse_double(std::string_view text, double& out) {
    if (text.empty()) {
        return false;
    }
    char* end = nullptr;
    const double parsed = std::strtod(std::string(text).c_str(), &end);
    if (end == nullptr || *end != '\0') {
        return false;
    }
    out = parsed;
    return true;
}

bool parse_int64(std::string_view text, std::int64_t& out) {
    if (text.empty()) {
        return false;
    }
    char* end = nullptr;
    const long long parsed = std::strtoll(std::string(text).c_str(), &end, 10);
    if (end == nullptr || *end != '\0') {
        return false;
    }
    out = static_cast<std::int64_t>(parsed);
    return true;
}

} // namespace

int main(int argc, char** argv) {
    Args args;
    parse_args(argc, argv, args);

    std::ifstream input(args.orbits_path);
    if (!input) {
        std::cerr << "kepler1007-orbit-positions: cannot open orbits dump '"
                  << args.orbits_path.string() << "'\n";
        return kExitInput;
    }

    std::string line;
    std::size_t line_number = 0;
    std::size_t orbit_count = 0;
    std::vector<std::string_view> fields;
    std::vector<DumpRow> rows; // hierarchical mode: buffered for chain walks

    // Fixed, byte-stable formatting: scientific notation, full double
    // precision (max_digits10), so two runs over identical rows produce
    // identical bytes.
    std::cout << std::scientific << std::setprecision(
                      std::numeric_limits<double>::max_digits10);

    while (std::getline(input, line)) {
        ++line_number;
        if (line.empty()) {
            continue; // tolerate blank separator lines
        }
        if (!split_tsv(line, 10, fields)) {
            std::cerr << "kepler1007-orbit-positions: line " << line_number
                      << " does not have 10 tab-separated fields\n";
            return kExitInput;
        }
        kepler::sim::KeplerElements elements;
        if (!parse_double(fields[2], elements.semi_major_axis_m) ||
            !parse_double(fields[3], elements.eccentricity) ||
            !parse_double(fields[4], elements.inclination_deg) ||
            !parse_double(fields[5], elements.lon_asc_node_deg) ||
            !parse_double(fields[6], elements.arg_periapsis_deg) ||
            !parse_double(fields[7], elements.mean_anomaly_at_epoch_deg) ||
            !parse_int64(fields[8], elements.epoch_game_us) ||
            !parse_double(fields[9], elements.mu_m3_s2)) {
            std::cerr << "kepler1007-orbit-positions: line " << line_number
                      << " has an unreadable element value\n";
            return kExitInput;
        }
        if (!args.hierarchical) {
            // Default mode: focus-relative propagation, row by row (the
            // K1007-012 behaviour, unchanged).
            kepler::sim::Vec3d position;
            std::string error;
            if (!kepler::sim::propagate_position(elements, args.game_time_us,
                                                 position, error)) {
                std::cerr << "kepler1007-orbit-positions: line " << line_number
                          << " (body_id " << fields[0]
                          << ") failed to propagate: " << error << '\n';
                return kExitInput;
            }
            std::cout << fields[0] << '\t' << position.x << '\t' << position.y
                      << '\t' << position.z << '\n';
            ++orbit_count;
            continue;
        }
        // Hierarchical mode: buffer the row for the chain-walk pass.
        DumpRow row;
        row.line_number = line_number;
        row.body_id_text = std::string(fields[0]);
        row.elements = elements;
        if (!parse_int64(fields[0], row.body_id) || row.body_id <= 0) {
            std::cerr << "kepler1007-orbit-positions: line " << line_number
                      << " has an unreadable or non-positive body_id\n";
            return kExitInput;
        }
        if (!parse_int64(fields[1], row.parent_body_id) ||
            row.parent_body_id <= 0) {
            std::cerr << "kepler1007-orbit-positions: line " << line_number
                      << " has an unreadable or non-positive parent_body_id\n";
            return kExitInput;
        }
        rows.push_back(std::move(row));
    }

    if (args.hierarchical) {
        // Index by body_id. Duplicate ids fail closed (the schema's
        // UNIQUE(body_id) on `orbits` makes them a malformed dump).
        std::unordered_map<std::int64_t, std::size_t> index;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            if (!index.emplace(rows[i].body_id, i).second) {
                std::cerr << "kepler1007-orbit-positions: duplicate body_id "
                          << rows[i].body_id << " in the orbits dump\n";
                return kExitInput;
            }
        }

        for (std::size_t i = 0; i < rows.size(); ++i) {
            // Walk the parent chain bottom-up (own elements first, then each
            // parent's). A parent with no orbit row in the dump is the chain
            // anchor — for the full catalog dump, the system's star. Cycles
            // and runaway chains fail closed (the loader is the validating
            // read path; this walk is the offline verification equivalent).
            std::vector<kepler::sim::KeplerElements> chain;
            std::unordered_set<std::int64_t> visited;
            std::size_t cursor = i;
            while (true) {
                const DumpRow& row = rows[cursor];
                if (!visited.insert(row.body_id).second) {
                    std::cerr << "kepler1007-orbit-positions: line "
                              << row.line_number << " (body_id "
                              << row.body_id << ") parent chain contains a "
                              << "cycle\n";
                    return kExitInput;
                }
                chain.push_back(row.elements);
                if (chain.size() > kepler::sim::kMaxOrbitChainDepth) {
                    std::cerr << "kepler1007-orbit-positions: line "
                              << row.line_number << " (body_id "
                              << row.body_id << ") parent chain exceeds "
                              << "depth cap "
                              << kepler::sim::kMaxOrbitChainDepth << '\n';
                    return kExitInput;
                }
                const auto parent = index.find(row.parent_body_id);
                if (parent == index.end()) {
                    break; // anchor reached
                }
                cursor = parent->second;
            }
            kepler::sim::Vec3d position;
            std::string error;
            if (!kepler::sim::hierarchical_position(
                    chain, args.game_time_us, position, error)) {
                std::cerr << "kepler1007-orbit-positions: line "
                          << rows[i].line_number << " (body_id "
                          << rows[i].body_id << ") failed to compose: "
                          << error << '\n';
                return kExitInput;
            }
            std::cout << rows[i].body_id_text << '\t' << position.x << '\t'
                      << position.y << '\t' << position.z << '\n';
            ++orbit_count;
        }
    }

    if (orbit_count == 0) {
        std::cerr << "kepler1007-orbit-positions: orbits dump is empty\n";
        return kExitInput;
    }
    std::cerr << "kepler1007-orbit-positions: propagated " << orbit_count
              << " orbits at game-time " << args.game_time_us << " us"
              << (args.hierarchical ? " (hierarchical)" : "") << '\n';
    return 0;
}