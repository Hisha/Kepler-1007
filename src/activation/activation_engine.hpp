#pragma once

// K1007-012 Phase 2: the owner-gated, transactional ACTIVATION engine
// (activation-contract.md). Promotes approved orbit drafts from
// `orbit_solutions` (lifecycle 'draft') into `orbits` + the V008 ledger,
// under the REQ-012-004 gate.
//
// Privilege separation (apply-engine pattern):
//   - the engine NEVER opens a connection itself: it runs over the narrow
//     `catalog::ICatalogConnection` interface, so the whole activation path
//     is testable with a fake connection and no database;
//   - the production vehicle injects a `catalog::SdkCatalogConnection`
//     (HishaFramework adapter) ONLY after the CLI gate passed;
//   - the gate: activation requires BOTH the explicit operator flag AND the
//     owner-approved decisions identity (sha256 of the decisions file
//     bytes). Absent/mismatched authorization is refused BEFORE any
//     connection use — zero statements are issued.
//
// Transaction discipline (activation-contract.md §3): ONE explicit
// transaction per activation, at READ COMMITTED (one-shot session setting
// before begin):
//   SET TRANSACTION → begin → resolve generation run → resolve/insert the
//   activation batch row → per approved candidate: lock the solution
//   (SELECT ... FOR UPDATE), verify lifecycle/hash/binding/elements,
//   INSERT the orbit + flip the solution draft→applied + write both ledger
//   entries → UPDATE batch state 'committed' → commit.
//   ANY failure ⇒ ROLLBACK, zero partial state.
//
// Idempotence / reconciliation (contract §3.3):
//   - solution 'draft' + matching canonical_hash ⇒ activate;
//   - solution 'applied' + matching applied_body_id + orbit content equal +
//     both ledger entries present with matching hashes ⇒ skip (already
//     applied); any divergence ⇒ CONFLICT, rolled back;
//   - lifecycle reviewed/approved/superseded/rejected ⇒ CONFLICT (never
//     overwritten);
//   - deferred/rejected decisions touch NOTHING (solution stays draft);
//     the blocker lives in the decisions artifact and the report.
//
// Protected tables (REQ-012-004): the engine NEVER writes
// catalog_observations, catalog_sources, orbit_element_provenance,
// orbit_scientific_warnings, celestial_bodies, systems or generation_runs.
// A fail-closed exact-match statement whitelist enforces this; tests audit
// the statement log.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "catalog/importer.hpp"

namespace kepler::activation {

// ── Review manifest view (the gate's staleness/coverage input) ─────────────

struct ReviewManifestCandidate {
    std::string solution_key;
    std::string subject_key;
    std::string expected_canonical_hash;
    std::string classification;
    std::vector<std::string> reason_codes;
};

struct ReviewManifest {
    std::int64_t manifest_version{0};
    std::string assignment;
    std::string status;
    std::string state_hash;
    std::string database_name;
    bool apply_batch_found{false};
    std::string apply_batch_hash;
    std::string generator_key;
    std::string generator_version;
    std::int64_t seed{0};
    std::vector<ReviewManifestCandidate> candidates;
};

// Strict schema validation of the Phase 1 review manifest (exact key sets,
// required fields, hex identities, `decision == "pending"` for every
// candidate). Any deviation returns false with a bounded diagnostic.
bool parse_review_manifest(std::string_view text, ReviewManifest& out,
                           std::string& error_out);

// Recomputes the deterministic state identity: sha256 over the per-candidate
// `solution_key|canonical_hash|classification|reason_codes_csv` lines in
// file order (identical construction to the review tool).
std::string compute_manifest_state_hash(const ReviewManifest& manifest);

// ── The approved decisions artifact ────────────────────────────────────────

struct ActivationCandidate {
    std::string solution_key;
    std::string subject_key;
    std::string expected_canonical_hash;
    std::string classification;
    std::vector<std::string> reason_codes;
    std::string decision; // approve | defer | reject
    std::string decision_note;
};

struct ActivationDecisions {
    std::int64_t version{0};
    std::string assignment;
    std::string status; // must be APPROVED for activation
    std::string authority;
    std::string review_manifest_path;
    std::string review_manifest_sha256;
    std::string review_manifest_state_hash;
    std::string generator_key;
    std::string generator_version;
    std::int64_t seed{0};
    std::int64_t count_total{0};
    std::int64_t count_approve{0};
    std::int64_t count_defer{0};
    std::int64_t count_reject{0};
    std::vector<ActivationCandidate> candidates;
};

// Strict schema validation of the decisions artifact (activation-contract.md
// §1.1): exact key sets, decisions_version 1, assignment K1007-012,
// status APPROVED, 64-hex identities, sorted unique solution keys,
// decision vocabulary, defer/reject notes required, counts consistent with
// the candidate list.
bool parse_activation_decisions(std::string_view text,
                                ActivationDecisions& out,
                                std::string& error_out);

// Gate cross-checks (contract §2 item 3): the recomputed state hash must
// equal BOTH the manifest's own state_hash and the decisions artifact's
// pinned value; candidates must agree in both directions on
// solution_key/expected_canonical_hash/classification/reason_codes; the
// decisions target run must equal the manifest apply-batch generator triple.
bool cross_check_decisions_manifest(const ActivationDecisions& decisions,
                                    const ReviewManifest& manifest,
                                    std::string& error_out);

// ── Engine ─────────────────────────────────────────────────────────────────

struct ActivationAuthorization {
    // The explicit operator flag (--apply). Without it the engine refuses
    // before touching the connection.
    bool apply_authorized{false};
    // The owner-approved decisions identity (--approved-decisions): sha256
    // of the decisions file bytes. Must equal sha256(decisions_text).
    std::string approved_decisions_sha256;
};

enum class ActivationStatus {
    Committed,            // batch committed / verified-complete (idempotent)
    AuthorizationRefused, // gate refused BEFORE any connection use
    Conflict,             // hash/lifecycle/binding conflict — rolled back
    Failed,               // statement/transaction failure — rolled back
};

std::string_view to_string(ActivationStatus status);

// The batch identity (activation-contract.md §5): sha256 over the
// "k1007-activation-v1\n" domain separator + the decisions file bytes. The
// CLI preview prints it; the engine derives the same value from the exact
// bytes it was given (one definition, two callers).
std::string activation_batch_hash(std::string_view decisions_text);

struct ActivationReport {
    ActivationStatus status{ActivationStatus::Failed};
    std::size_t activated{0}; // orbits newly written this run
    std::size_t already_applied{0}; // solutions skipped (verified-complete)
    std::size_t deferred{0}; // decisions 'defer' (no DB change)
    std::size_t rejected{0}; // decisions 'reject' (no DB change)
    std::size_t ledger_entries_written{0}; // orbit + solution entries
    std::vector<std::string> conflicts; // one line per conflict
    std::string error;      // diagnostic (never contains credentials)
    std::string batch_hash; // computed batch identity (empty when refused
                            // before the decisions were accepted)
    std::string manifest_hash; // sha256 of the decisions file bytes
};

class OrbitActivationEngine {
public:
    explicit OrbitActivationEngine(catalog::ICatalogConnection& connection);

    // Runs the gated activation over ONE transaction. Never opens or closes
    // connections (the caller owns the connection lifecycle); never issues
    // DDL. `decisions_text` must be the exact bytes of the decisions file
    // (the engine derives manifest_hash/batch_hash from them and checks the
    // approved identity against them).
    ActivationReport activate(const ActivationDecisions& decisions,
                              std::string_view decisions_text,
                              const ActivationAuthorization& authorization);

    // Audit surface: every SQL statement the engine issued, in order.
    // Tests assert the protected-table contract against this log.
    const std::vector<std::string>& statements_executed() const noexcept {
        return statements_;
    }

    // Defense in depth: the fail-closed exact-match statement whitelist
    // (contract §3.2). Public for the offline test suite; the engine itself
    // is the only production caller.
    static bool statement_allowed(std::string_view sql);

private:
    bool exec(std::string_view sql,
              const std::vector<catalog::DbParam>& params,
              std::int64_t& last_insert_id_out, std::string& error_out);
    bool query(std::string_view sql,
               const std::vector<catalog::DbParam>& params,
               std::vector<std::vector<catalog::DbValue>>& rows_out,
               std::string& error_out);

    catalog::ICatalogConnection* connection_;
    std::vector<std::string> statements_;
};

} // namespace kepler::activation
