#pragma once

// K1007-005 Phase 3: read-only universe loader (approved plan §5,
// assignment R-005-07..09).
//
// Loads systems, host stars, and confirmed planets (every celestial body the
// catalog contains) from the K1007-003 schema — the authoritative contract —
// into an in-memory kepler::sim::Universe. Only SELECT statements are
// issued, ordered by primary key for deterministic load order.
//
// Validation (fail closed with actionable errors):
//   - system rows: readable system_id > 0, non-empty unique
//     internal_designation, known position_quality;
//   - body rows: readable body_id > 0, unique; type_key present and known
//     (loaded from body_types); system_id references a loaded system
//     (R-005-08: invalid required relationships are rejected, naming the
//     offending body_id);
//   - unknown/missing values (NULL mass/radius/positions/designations) are
//     preserved as absent values with their quality columns; NULL is never
//     coerced to zero (R-005-08);
//   - orbit rows (K1007-012 Phase 3): every row must reference a loaded
//     body and a loaded parent in the same system; no self-orbits; parent
//     chains must terminate (no cycles); element values must be readable,
//     finite, and within the V003 CHECK-contract ranges. The orbits table
//     may be EMPTY (zero active orbits before activation) and PARTIAL
//     (some bodies without orbits); both load successfully. The loader
//     never activates, writes, or repairs anything (SELECT-only).
//
// Counts are reported from the actual load; nothing assumes 101 systems
// (R-005-09). Kepler-1007 / Kepler-1007 b accessibility is a caller concern
// via the Universe lookups (verified in live acceptance).
//
// Pure logic over IQuerySource: deterministic tests use a fake source.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "server/query_source.hpp"
#include "sim/universe.hpp"

namespace kepler::server {

struct UniverseLoadReport final {
    bool success{false};
    std::string error; // actionable diagnostic (no credentials)
    sim::UniverseCounts counts;
};

struct UniverseLoadOptions final {
    std::optional<std::size_t> max_systems;
};

// Loads the universe into `universe`. On any validation or query failure,
// returns success = false with an actionable error; `universe` is only
// populated (and finalized) on success.
UniverseLoadReport load_universe(IQuerySource& source,
                                 sim::Universe& universe,
                                 UniverseLoadOptions options = {}) noexcept;

} // namespace kepler::server
