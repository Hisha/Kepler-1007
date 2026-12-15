#pragma once

// K1007-004 Phase B: deterministic 101-system selection
// (catalog-mapping-and-selection.md §4, decision register D-IDENTITY).
//
// Pure computation over a validated snapshot: no I/O, no clock, no
// randomness. Same snapshot bytes ⇒ byte-identical selection (TST1
// reproducibility).
//
// Identity model (§4.1):
//   - a host system = one distinct raw `hostname` class; systems are
//     counted, never planets or aliases;
//   - slot 0 is reserved for `Kepler-1007`; the class must exist in the
//     snapshot and pass every rejection rule, else the run fails closed;
//   - planet membership of a selected system = all snapshot rows with that
//     hostname (pscomppars is confirmed-only).
//
// Rejection rules (§4.2, every rejection recorded with its reason):
//   R1 missing_identity              (row-level: empty hostname/pl_name)
//   R2 non_ascii_designation         (class-level)
//   R3 identity_collision            (both classes; lowercase+trim equal)
//   R4 planet_suffix_as_hostname     (last token is a single letter b–z
//       AND there is planet-designation evidence: the hostname appears as
//       a pl_name somewhere, or the final token is lower-case; an
//       upper-case final token alone is the stellar-component convention
//       and is accepted — corrective review K1007-004)
//   R5 alias_collision               (both classes; pl_name base is a
//                                     distinct hostname)
//   R6 inconsistent_system_composition (sy_snum byte-inconsistent)
//   R7 inconsistent_host_parameters  (st_teff/st_mass/st_rad/st_lum/
//                                     st_spectype byte-inconsistent;
//                                     all-empty counts as consistent)
//
// Selection order (§4.3): tiers are processed in order A→B→C; each tier
// takes eligible unassigned hosts sorted by hostname byte-ascending, up to
// its cap (A=10: sy_snum>=2; B=20: sy_pnum>=5; C=10: ≥1 planet row with
// empty pl_rade or pl_bmasse). Hosts not taken by a full tier are NOT
// reconsidered by later tiers — they fall into the D pool (recorded Phase
// B decision). D = all remaining eligible hosts, sorted byte-ascending,
// taking exactly the remaining slots (101 total − reserved − A − B − C).
// Fewer than `target_system_count - 1` eligible hosts ⇒ fail closed.

#include <cstddef>
#include <string>
#include <vector>

#include "catalog/csv_parser.hpp"

namespace kepler::catalog {

// The reserved host system of this application (assignment §3).
inline constexpr const char* kReservedHostname = "Kepler-1007";

struct Rejection {
    std::string reason;   // rule reason string (§4.2), e.g. "alias_collision"
    std::string hostname; // affected host class (empty for row-level R1)
    std::string pl_name;  // affected row (empty when class-level)
    std::string detail;   // human-readable context (safe: no raw dumps)
};

struct SelectedPlanet {
    std::string pl_name;      // full official designation (D-IDENTITY)
    std::size_t row_index{0}; // index into the snapshot row vector
};

struct SelectedSystem {
    std::string hostname;
    std::string tier; // "reserved", "A", "B", "C", "D"
    long long sy_snum{0};
    long long sy_pnum{0};
    bool sy_snum_valid{false}; // sy_snum parsed as an integer
    bool sy_pnum_valid{false};
    std::vector<SelectedPlanet> planets; // sorted by pl_name ascending
    std::vector<std::size_t> row_indices; // snapshot rows of this class
    std::vector<std::string> notes;       // manifest annotations
};

struct SelectionResult {
    bool ok{false};
    std::string error; // fail-closed reason (empty when ok)
    std::vector<SelectedSystem> systems; // slot 0 = reserved Kepler-1007
    std::vector<Rejection> rejections;   // deterministic order
};

// Runs the full §4 pipeline over a validated snapshot.
// `target_system_count` is the total number of systems to select
// (101 = reserved Kepler-1007 + 100 others).
SelectionResult select_systems(const Snapshot& snapshot,
                               std::size_t target_system_count = 101);

} // namespace kepler::catalog
