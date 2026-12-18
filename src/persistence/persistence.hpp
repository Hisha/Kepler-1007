#pragma once

// K1007-010: orbital persistence foundation — row DTOs, fail-closed mapping
// and deterministic identity (persistence-contracts.md §12–§15,
// migration-proposal.md §2–§6).
//
// Pure computation: NO database, NO SDK, NO wall clock, NO locale. This
// module maps the K1007-007 generation DTOs (OrbitDraft / ElementProvenance /
// EligibilityRecord) onto the V004–V008 row shapes and content-addresses
// them. The apply engine (apply_engine.hpp) consumes the result over the
// narrow ICatalogConnection interface (fake-connection testable).
//
// Determinism contract (REQ-010-004a):
//   - every hash is sha256 over a canonical fixed-order text rendering;
//   - the run identity excludes DB-assigned ids and any timestamp, so the
//     same (snapshot, config, seed, algorithm) always yields the same
//     canonical_hash and batch_hash;
//   - changed inputs produce a different batch identity by construction —
//     a changed batch is a new reviewable apply, never a silent replacement
//     (REQ-010-004b).
//
// Data-preservation contract (REQ-010-003):
//   - element values are carried VERBATIM; no reference-frame conversion
//     ever happens here (sky inclination stays sky inclination, OD-5);
//   - provenance classes, source observation keys, formula ids and the
//     mu_source vocabulary are preserved exactly; anything unmapped,
//     non-finite, out-of-range or shape-invalid is rejected fail-closed
//     BEFORE any apply (no row is ever written for invalid input).

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "generation/completion.hpp"
#include "generation/eligibility.hpp"

namespace kepler::persistence {

// ── Run identity (logical; the generation_runs unique triple + pins) ───────

struct RunIdentity {
    // generation_runs unique triple: (generator_key, generator_version,
    // seed). generator_version is the algorithm version.
    std::string generator_key;
    std::string generator_version;
    std::uint64_t seed{0};
    // Run provenance pins (generation_runs.parameters JSON + manifest).
    std::string config_identity;      // sha256 of the config rendering
    std::string snapshot_sha256;      // pinned input artifact sha256
    std::uint64_t snapshot_bytes{0};  // pinned input artifact size
    std::string catalog_version;      // catalog_sources.catalog_version
                                      // (the pinned snapshot's retrieved_utc)
    std::string source_key;           // catalog_sources.source_key
                                      // ("nasa-nexsci-pscomppars")
    std::string solution_namespace;   // solution_key prefix naming the
                                      // snapshot release (contract §12.4:
                                      // "pscomppars:k1007-004"); the
                                      // solution_key is
                                      // <namespace>:<subject_key>

    bool valid() const;

    // Canonical fixed-order text (part of the algorithm version; changing
    // the field order changes every identity by construction).
    std::string canonical_text() const;
};

// ── Row DTOs (V004–V008 column shapes; logical keys, not DB ids) ──────────

// One orbit_solutions row (persistence-contracts §12.1). Element fields are
// nullopt exactly for P3_deferred rows (ck_sol_p3_null); non-deferred rows
// carry at least the scale element and mu (ck_sol_complete).
struct SolutionRow {
    std::string subject_key; // catalog pl_name identity (<= 128)
    std::string solution_key; // coherence identity (<= 255)
    std::string coherence_status; // coherent | mixed_source | incomplete
    std::string selected_rung;    // P0_observed | P1_derived | P2_fallback
                                  // | P3_deferred
    std::optional<double> semi_major_axis_m;
    std::optional<double> eccentricity;
    std::optional<double> inclination_deg;
    std::optional<double> lon_asc_node_deg;
    std::optional<double> arg_periapsis_deg;
    std::optional<double> mean_anomaly_at_epoch_deg;
    std::optional<std::int64_t> epoch_game_us;
    std::optional<double> mu_m3_s2;
    std::optional<std::string> mu_source; // orbits.mu_source vocabulary
    std::optional<std::string> dominant_observation_key; // pre-binding; the
        // engine resolves dominant_observation_id when the observation is
        // bound (nullopt until then — the column is nullable)
    std::string canonical_hash; // sha256 canonical draft identity (64 hex)
};

// One orbit_element_provenance row (§12.2). solution_id is resolved by the
// engine; the logical link is the subject key.
struct ProvenanceRow {
    std::string subject_key;
    std::string element_key; // one of the 8 kElementKeys
    std::string provenance_class; // observed | derived | estimated | generated
    std::optional<std::string> source_observation_key;
    std::optional<std::string> formula_id;
    std::string reference_frame; // n/a | sky | system_plane
                                 // | unspecified-completion
    std::optional<std::string> assumption_note; // <= 255
    std::optional<double> uncertainty;
    std::optional<std::string> uncertainty_kind; // <= 32
};

// One orbit_scientific_warnings row (V006).
struct WarningRow {
    std::string subject_key;
    std::string warning_code; // <= 64 (W-01…W-06 vocabulary or explicit)
    std::string severity;     // info | warn | error
    std::optional<std::string> inputs_summary; // <= 512
};

// One catalog_eligibility row (V007).
struct EligibilityRow {
    std::string hostname; // <= 128
    std::string decision; // eligible | excluded
    std::optional<std::string> reason_code; // required when excluded
    std::optional<std::string> reason_detail; // <= 255
    std::string basis_hash; // 64 hex
    std::string policy_version; // <= 32
};

// One solution and its dependent rows, written as a unit.
struct SolutionBundle {
    SolutionRow solution;
    std::vector<ProvenanceRow> provenance; // kElementKeys order, <= 8
    std::vector<WarningRow> warnings;
};

// The full apply unit (one owner-approved batch).
struct ApplyManifest {
    RunIdentity run;
    std::vector<SolutionBundle> bundles;     // subject_key ascending, unique
    std::vector<EligibilityRow> eligibility; // hostname ascending, unique
    std::string manifest_hash; // sha256 of the canonical manifest text
    std::string batch_hash;    // sha256("k1007-batch-v1\n" + manifest text);
                               // the identity the owner approves
};

// ── Mapping (fail closed; every violation is reported, nothing written) ────

struct MapResult {
    bool ok{false};
    std::string error; // first violation diagnostic (actionable)
};

// The orbits.mu_source vocabulary (V003 orbits + V004 orbit_solutions share
// exactly one vocabulary). Anything else is rejected (T-12).
bool known_mu_source(std::string_view value);

// Maps ONE generation draft onto its bundle. Rules (documented decisions):
//   - Completed  -> rung from the provenance classes: all observed =>
//     P0_observed; else any derived => P1_derived; else => P2_fallback.
//     coherence_status: no flags => coherent; mu_crosscheck_mismatch flag
//     => mixed_source; any other flag => incomplete.
//   - Uncompleted -> P3_deferred with NO element values (never fabricated;
//     ck_sol_p3_null), coherence incomplete, no provenance rows.
//   - Blocked    -> mapping error (stage-2 gate: zero Blocked, §13).
//   - Element values are copied VERBATIM (no frame conversion, OD-5);
//     every value is range/finite validated (R6 mirror of the V004 CHECKs);
//     mu_source must be in the vocabulary; provenance shapes must satisfy
//     valid_shape() AND the OD-5 sky-inclination-only CHECK; unknown flag
//     tokens are rejected (never silently dropped).
MapResult map_draft_to_bundle(const generation::OrbitDraft& draft,
                              const RunIdentity& run, SolutionBundle& out,
                              std::string& error_out);

// Maps one eligibility decision record; excluded without a reason code and
// every length/vocabulary violation is rejected (ck_elig_excluded_shape).
MapResult map_eligibility_record(const generation::EligibilityRecord& record,
                                 EligibilityRow& out, std::string& error_out);

// Builds and validates the whole manifest: run identity valid, every draft
// mapped, subjects unique + ascending, eligibility unique + ascending,
// then computes manifest_hash + batch_hash. Any violation fails the whole
// manifest (fail closed; stage-2 validate gate, §13).
MapResult build_manifest(const RunIdentity& run,
                         const std::vector<generation::OrbitDraft>& drafts,
                         const generation::EligibilityResult& eligibility,
                         ApplyManifest& out, std::string& error_out);

// Canonical text of one row kind (fixed field order; part of the identity
// algorithm — order changes are new identities by construction).
std::string canonical_text(const SolutionRow& row);
std::string canonical_text(const ProvenanceRow& row);
std::string canonical_text(const WarningRow& row);
std::string canonical_text(const EligibilityRow& row);

// Ledger entry hash for one logical target (the recovery contract §15
// compares these): sha256 of the canonical row text.
std::string solution_entry_hash(const SolutionRow& row);
std::string provenance_entry_hash(const ProvenanceRow& row);
std::string warning_entry_hash(const WarningRow& row);
std::string eligibility_entry_hash(const EligibilityRow& row);
std::string run_entry_hash(const RunIdentity& run);

} // namespace kepler::persistence
