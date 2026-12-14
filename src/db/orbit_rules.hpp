#pragma once

// K1007-003 Phase B: orbital hierarchy rules validator (plan §6.1,
// proposal §6). Pure and database-independent: it validates an in-memory
// view of the hierarchy, so the full rule matrix is deterministically
// testable without a database. The live integration path (Checkpoint 3)
// feeds this validator a locked view obtained under the locking protocol.
//
// Rules (proposal §6):
//   R1  Type matrix — a body's orbit parent type must be allowed for the
//       body's type:
//         star          → barycenter
//         planet        → star, barycenter
//         moon          → planet, barycenter
//         asteroid_field→ star, barycenter
//         barycenter    → (no orbit allowed; root only)
//   R2  Root rule — a body with no orbit must be a star or a barycenter.
//   R3  Same system — body and parent must belong to the same system.
//   R4  Cycle — the parent chain must terminate (no cycles); depth-bounded.
//   R5  Count limits — per system: 0..12 planets, 0..20 moons,
//       0..15 asteroid fields (limits are explicit parameters here).
//   R6  Element ranges — inclination in [0, 180]; Ω, ω, M0 in [0, 360);
//       epoch >= 0; semi-major axis > 0; eccentricity in [0, 1); mu > 0.

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace kepler::db::orbit_rules {

struct BodyView {
    std::uint64_t body_id{0};
    std::string type_key;
    std::uint64_t system_id{0};
};

struct OrbitView {
    std::uint64_t body_id{0};
    std::uint64_t parent_body_id{0};
    double semi_major_axis_m{0};
    double eccentricity{0};
    double inclination_deg{0};
    double lon_asc_node_deg{0};
    double arg_periapsis_deg{0};
    double mean_anomaly_at_epoch_deg{0};
    std::int64_t epoch_game_us{0};
    double mu_m3_s2{0};
};

struct Limits {
    std::size_t max_planets{12};
    std::size_t max_moons{20};
    std::size_t max_asteroid_fields{15};
};

enum class ViolationCode {
    None,
    UnknownBodyType,
    DisallowedParentType,
    OrbitOnBarycenter,
    NonRootWithoutOrbit,
    CrossSystemParent,
    CycleDetected,
    PlanetCountExceeded,
    MoonCountExceeded,
    AsteroidFieldCountExceeded,
    InvalidElementRange,
    DuplicateOrbit,
};

struct Violation {
    ViolationCode code{ViolationCode::None};
    std::string detail;
};

// Validates orbital element ranges and canonicalization for one orbit.
// Angles must already be canonical OR are accepted here only within the
// legal ranges: inclination [0,180], Omega/omega/M0 [0,360), epoch >= 0,
// a > 0, e in [0,1), mu > 0.
bool validate_orbit_elements(const OrbitView& orbit,
                             std::vector<Violation>& out_violations);

// Canonicalizes an angle into [0, 360) (used by the live store path and
// tests; the DB CHECK constraints require stored values already canonical).
double canonicalize_angle_deg(double degrees);

// Full hierarchy validation over the supplied body/orbit views.
// `bodies` maps body_id → BodyView. `orbits` lists every orbit row.
// Every body must have exactly one orbit at most (duplicate orbits fail).
// Returns the complete violation list (empty = valid).
std::vector<Violation> validate_hierarchy(
    const std::unordered_map<std::uint64_t, BodyView>& bodies,
    const std::vector<OrbitView>& orbits,
    const Limits& limits = Limits{});

// True when `type_key` is one of the seeded body types.
bool is_known_body_type(std::string_view type_key);

// R1 type matrix: true when a body of `body_type` may orbit a parent of
// `parent_type`. Exposed for the live store path validating pending changes
// before they enter a locked view.
bool parent_type_allowed(std::string_view body_type,
                         std::string_view parent_type);

// R2: true when a body type may exist without an orbit (root types).
bool is_root_body_type(std::string_view body_type);

} // namespace kepler::db::orbit_rules
