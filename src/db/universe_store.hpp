#pragma once

// K1007-003 Phase B: transactional orbital hierarchy store (plan §6.1).
//
// Locking protocol (proposal §6.6, plan §6.1) — every hierarchy write runs
// inside ONE explicit transaction:
//   1. lock the affected system rows:
//        SELECT system_id FROM systems WHERE system_id IN (...)
//        ORDER BY system_id FOR UPDATE
//   2. lock all body rows of those systems in ascending body_id order:
//        SELECT ... FROM celestial_bodies WHERE system_id IN (...)
//        ORDER BY body_id FOR UPDATE
//   3. load the current hierarchy view (bodies + orbits) under those locks
//      and validate it with the pure orbit_rules validator;
//   4. validate the pending changes (element ranges, R1 parent-type matrix,
//      same-system, count limits) against the locked view;
//   5. on any violation: ROLLBACK and report (no writes);
//   6. otherwise INSERT the bodies and orbits and COMMIT.
//
// Deadlock handling: SQLSTATE 40001 / MariaDB error 1213 triggers a bounded
// retry — at most 3 attempts total with small fixed backoff — then the
// write fails closed. All retries are deterministic and bounded.
//
// This layer is exercised live only in the (separately authorized)
// integration tests; the deterministic default suite covers orbit_rules.

#include "db/orbit_rules.hpp"

#include <hisha/database/Database.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace kepler::db {

struct BodyChange {
    std::uint64_t system_id{0};
    std::string type_key;
    std::string local_designation; // empty → SQL NULL
    std::string display_name;      // empty → SQL NULL
    std::optional<double> mass_kg;
    std::optional<double> radius_m;
};

struct OrbitChange {
    std::size_t body_index{0};    // index into the BodyChange vector
    std::size_t parent_index{0};  // index into the BodyChange vector OR an
                                  // existing body id when body_is_existing
    bool parent_is_existing{false};
    std::uint64_t existing_parent_body_id{0};
    double semi_major_axis_m{0};
    double eccentricity{0};
    double inclination_deg{0};
    double lon_asc_node_deg{0};
    double arg_periapsis_deg{0};
    double mean_anomaly_at_epoch_deg{0};
    std::int64_t epoch_game_us{0};
    double mu_m3_s2{0};
    std::string mu_source{"generated"};
    std::string orbit_provenance{"generated"};
};

struct HierarchyApplyReport {
    bool success{false};
    std::vector<orbit_rules::Violation> violations;
    std::string error; // infrastructure failure text (no credentials)
    std::vector<std::uint64_t> inserted_body_ids;
    int attempts{0};
    bool rolled_back{false};
    bool deadlock{false}; // last attempt ended in a deadlock (retryable)
};

class UniverseStore {
public:
    explicit UniverseStore(hisha::database::IConnection& connection)
        : connection_(&connection) {}

    // Applies a hierarchy change under the locking protocol. Bounded
    // deadlock retry (max 3 attempts). Never throws.
    HierarchyApplyReport apply(const std::vector<BodyChange>& bodies,
                               const std::vector<OrbitChange>& orbits,
                               const orbit_rules::Limits& limits =
                                   orbit_rules::Limits{}) noexcept;

    // Loads the current hierarchy view for the given systems (no locking;
    // read-only). Returns false with error_out on query failure.
    bool load_hierarchy_view(
        const std::vector<std::uint64_t>& system_ids,
        std::unordered_map<std::uint64_t, orbit_rules::BodyView>& bodies_out,
        std::vector<orbit_rules::OrbitView>& orbits_out,
        std::string& error_out) noexcept;

    static constexpr int kMaxAttempts = 3;

private:
    HierarchyApplyReport attempt_once(
        const std::vector<BodyChange>& bodies,
        const std::vector<OrbitChange>& orbits,
        const orbit_rules::Limits& limits) noexcept;

    hisha::database::IConnection* connection_;
};

// True when an SDK error represents a deadlock (SQLSTATE 40001 or native
// error 1213). Exposed for deterministic tests of the retry predicate.
bool is_deadlock_error(const hisha::database::Error& error) noexcept;

} // namespace kepler::db
