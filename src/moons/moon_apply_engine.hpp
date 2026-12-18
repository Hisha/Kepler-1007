#pragma once

// K1007-013 Phase 2: the owner-gated, transactional moon-population apply
// engine (REQ-013-005; schema-and-identity-contract.md §4).
//
// Privilege separation (K1007-010 apply-engine pattern):
//   - the engine NEVER opens a connection itself: it runs over the narrow
//     `catalog::ICatalogConnection` interface, so the whole apply path is
//     testable with a fake connection and no database;
//   - the production vehicle (src/moons/moon_apply_tool.cpp) injects a
//     `catalog::SdkCatalogConnection` (HishaFramework adapter) ONLY after
//     the target guard passed (connected database == `kepler1007`,
//     configured host == the authorized local host);
//   - the gate: apply requires the owner-approved batch identity
//     (`approved_batch_hash`, the sha256 the offline/DB preview printed).
//     Absent/mismatched authorization — or a result whose internal
//     identities disagree with the pinned config — is refused BEFORE any
//     connection use: zero statements are issued.
//
// Write surface (schema-and-identity-contract.md §4, fail-closed statement
// guard):
//   - INSERT-only against: celestial_bodies (moon rows), orbits (moon
//     rows), body_provenance, moon_population_entries,
//     moon_population_outcomes, moon_population_warnings;
//   - SELECT-only against: generation_runs, celestial_bodies, systems,
//     moon_population_entries, moon_population_outcomes;
//   - NEVER UPDATE/DELETE anything; NEVER touch NASA source tables
//     (catalog_observations, catalog_sources, systems writes,
//     system_catalog_ids, catalog_eligibility), orbit_solutions, or any
//     existing planet row. Any other statement shape fails closed.
//
// Transaction discipline: ONE explicit transaction per apply —
//   begin → resolve/create generation_runs row → per outcome (sorted by
//   (system, planet)): resolve parent body → upsert outcome row → per
//   moon: entry/body classification → insert bundle → commit.
//   ANY failure ⇒ ROLLBACK; zero partial state is ever committed.
//
// Idempotence and conflict (schema-and-identity-contract.md §2.1/§3):
//   - run identity is the generation_runs triple
//     ('moon-populate', '0.1.0', seed); an existing run row whose
//     parameters JSON differs from the pinned one is a CONFLICT;
//   - per-moon recovery unit (run, moon_seed): entry present with equal
//     canonical_hash and a consistent body ⇒ idempotent skip; entry
//     present with a different hash/parent ⇒ CONFLICT (a changed policy
//     or seed is a NEW run identity, never a silent overwrite);
//   - a body row existing under the moon designation WITHOUT an entry is
//     a CONFLICT (never overwritten); an outcome row present with
//     different decision/reason/count/inputs/notes is a CONFLICT.

#include "catalog/importer.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "moons/config.hpp"
#include "moons/moon_plan.hpp"

namespace kepler::moons {

struct MoonApplyRequest {
    // The pinned config that produced `result` (its config_identity() and
    // seed must agree with the result; disagreement is refused).
    MoonConfig config;
    // Pure generation output to apply (outcomes sorted by
    // (system_designation, planet_designation) ascending — the core's
    // canonical order; the engine does not reorder).
    MoonPopulationResult result;
    // Owner-approved batch identity (REQ-013-005). Empty or unequal to
    // result.batch_hash ⇒ authorization refused, zero statements.
    std::string approved_batch_hash;
};

struct MoonApplyReport {
    enum class Status {
        Committed,           // transaction committed
        AuthorizationRefused, // gate failed BEFORE any statement
        Conflict,            // existing state disagrees; nothing overwritten
        Failed,              // infrastructure/consistency failure (rolled back)
    };
    Status status{Status::Failed};
    std::int64_t run_id = 0;      // resolved/created generation_runs row
    std::string batch_hash;       // echo of the applied batch identity
    std::size_t bodies_written = 0;    // new moon celestial_bodies rows
    std::size_t orbits_written = 0;    // new moon orbit rows
    std::size_t provenance_written = 0; // new body_provenance rows
    std::size_t entries_written = 0;    // new moon_population_entries rows
    std::size_t outcomes_written = 0;   // new moon_population_outcomes rows
    std::size_t warnings_written = 0;   // new moon_population_warnings rows
    std::size_t moons_skipped = 0;      // fully idempotent moon skips
    std::size_t outcomes_skipped = 0;   // idempotent outcome skips
    std::vector<std::string> conflicts; // deterministic conflict messages
    std::string error;                  // failure diagnostic (no credentials)
};

std::string_view to_string(MoonApplyReport::Status status);

class MoonApplyEngine {
public:
    explicit MoonApplyEngine(catalog::ICatalogConnection& connection);

    // Runs the gated transactional apply. Never throws; every outcome is
    // reported through MoonApplyReport.
    MoonApplyReport apply(const MoonApplyRequest& request);

private:
    // Fail-closed statement guard: only the documented read/insert shapes
    // above are allowed. UPDATE/DELETE/DDL and any other target are
    // refused without touching the connection.
    bool statement_allowed(std::string_view sql) const;

    catalog::ICatalogConnection* connection_;
};

} // namespace kepler::moons
