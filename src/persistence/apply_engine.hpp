#pragma once

// K1007-010: the owner-gated, transactional apply engine (persistence-
// contracts.md §13–§15, REQ-010-005b/006).
//
// Privilege separation:
//   - the engine NEVER opens a connection itself: it runs over the narrow
//     `catalog::ICatalogConnection` interface (the K1007-004 importer
//     pattern), so the whole apply path is testable with a fake connection
//     and no database;
//   - the production vehicle injects a `catalog::SdkCatalogConnection`
//     (HishaFramework adapter) ONLY after the authorization gate passed;
//   - the gate (REQ-010-005b): apply requires BOTH the explicit operator
//     flag AND the owner-approved batch identity. Absent/mismatched
//     authorization is refused BEFORE any connection use — zero statements
//     are issued.
//
// Transaction discipline (§13): ONE explicit transaction per apply —
//   begin → resolve/insert generation_runs row → resolve catalog source →
//   INSERT batch row → INSERT solutions/provenance/warnings/eligibility +
//   ledger entries → UPDATE batch state 'committed' → commit.
//   ANY failure ⇒ ROLLBACK, zero rows, diagnostic report (no partial
//   solution layer). DDL never occurs inside apply.
//
// Idempotence / recovery (§14–§15):
//   - per target, the ledger entry hash is the recovery unit: entry present
//     + hash equal ⇒ skip; entry absent ⇒ write; entry present + hash
//     different ⇒ CONFLICT, stop, owner review;
//   - a batch row reused with a different manifest hash ⇒ CONFLICT (tamper/
//     drift signal), rollback;
//   - solution rows with lifecycle reviewed/approved/applied/superseded are
//     NEVER overwritten: a differing canonical_hash on a protected row is
//     a conflict; identical content is an idempotent skip. Changed inputs
//     produce a new run identity (new generation_runs row) — a new
//     reviewable apply, never a silent replacement (REQ-010-004b).
//
// Protected tables (REQ-010-006c): the engine issues INSERT/SELECT against
// the draft-layer tables and SELECT-only against catalog_sources /
// generation_runs; it NEVER issues UPDATE or DELETE against
// catalog_observations, catalog_sources, orbits, celestial_bodies or
// systems, and never writes `orbits` (apply-to-orbits is a later,
// separately gated phase, §13 stage 4). An internal statement guard fails
// closed if any other statement shape is attempted; tests audit the
// statement log.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "catalog/importer.hpp"
#include "persistence/persistence.hpp"

namespace kepler::persistence {

struct ApplyAuthorization {
    // The explicit operator flag (--apply). Without it the engine refuses
    // before touching the connection.
    bool apply_authorized{false};
    // The owner-approved batch identity (--approved-batch): the batch_hash
    // printed by the preview stage. Must match the manifest exactly.
    std::string approved_batch_hash;
};

enum class ApplyStatus {
    Committed,            // batch committed / verified-complete (idempotent)
    AuthorizationRefused, // gate refused BEFORE any connection use
    Conflict,             // hash/lifecycle conflict — rolled back, owner review
    Failed,               // statement/transaction failure — rolled back
};

std::string_view to_string(ApplyStatus status);

struct ApplyReport {
    ApplyStatus status{ApplyStatus::Failed};
    std::size_t written{0}; // ledger entries written this run
    std::size_t skipped{0}; // targets skipped (entry/row hash equal)
    std::vector<std::string> conflicts; // one line per conflict (both hashes)
    std::string error;      // diagnostic (never contains credentials)
    std::string batch_hash; // computed batch identity (empty when refused
                            // before the manifest was accepted)
};

class OrbitApplyEngine {
public:
    explicit OrbitApplyEngine(catalog::ICatalogConnection& connection);

    // Runs the gated apply. Never opens or closes connections (the caller
    // owns the connection lifecycle); never issues DDL.
    ApplyReport apply(const ApplyManifest& manifest,
                      const ApplyAuthorization& authorization);

    // Audit surface: every SQL statement the engine issued, in order.
    // Tests assert the protected-table contract against this log.
    const std::vector<std::string>& statements_executed() const noexcept {
        return statements_;
    }

private:
    // Internal helpers (all funnel through the audit + guard).
    bool exec(const std::string& sql,
              const std::vector<catalog::DbParam>& params,
              std::int64_t& last_insert_id_out, std::string& error_out);
    bool query(const std::string& sql,
               const std::vector<catalog::DbParam>& params,
               std::vector<std::vector<catalog::DbValue>>& rows_out,
               std::string& error_out);
    // Defense in depth: the statement whitelist (see header). Unknown or
    // prohibited shapes fail the apply closed.
    static bool statement_allowed(std::string_view sql);

    catalog::ICatalogConnection* connection_;
    std::vector<std::string> statements_;
};

} // namespace kepler::persistence
