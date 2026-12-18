# K1007-010 — Persistence implementation contract

Status: IMPLEMENTED (offline only — no database was accessed or modified by
this assignment; §0B of `assignment.md`). This document is the normative
record of the persistence contracts as built in `src/persistence/`, and the
authority for `tests/test_persistence.cpp` and the `database-acceptance-
plan.md`. It operationalizes K1007-009 `persistence-contracts.md`
(§5/§6/§12/§13/§14/§15) and `migration-proposal.md` §2–§6 for the V004–V008
layer only. V001–V003 objects (`catalog_observations`, `catalog_sources`,
`orbits`, …) are NOT modified by anything in this module.

## 1. Module layout

| File | Role |
|---|---|
| `src/persistence/persistence.hpp/.cpp` | DTOs (V004–V008 logical row shapes), fail-closed draft→row mapping, deterministic canonical identities, manifest build |
| `src/persistence/apply_engine.hpp/.cpp` | Gated, transactional apply engine over `catalog::ICatalogConnection` (the real SDK connection contract); statement whitelist; recovery classification |
| `src/persistence/apply_tool.cpp` | CLI `kepler1007-orbit-apply`: offline preview (default) + owner-gated apply |

CMake: one new executable target (`kepler1007-orbit-apply`, links
`HishaFramework::DatabaseHost` + `HishaFramework::MariaDB`) and one new test
target (`kepler_validation_persistence`, no SDK linkage). Both additive; no
existing target changed.

## 2. Run identity and deterministic hashes (REQ-010-004a)

`RunIdentity` carries:

- the `generation_runs` unique triple `(generator_key, generator_version,
  seed)`;
- provenance pins: `config_identity` (sha256 of the canonical config
  rendering), `snapshot_sha256`, `snapshot_bytes`, `catalog_version`
  (= the pinned snapshot's `retrieved_utc`, i.e. the `catalog_sources`
  row the K1007-004 importer recorded), `source_key`
  (`nasa-nexsci-pscomppars`, `catalog::kSourceKey`);
- `solution_namespace` — the solution-key prefix naming the snapshot
  release (`pscomppars:k1007-004`, contract §12.4). The `solution_key` of a
  solution is `<solution_namespace>:<subject_key>`; this is DISTINCT from
  the `catalog_sources` resolution key (which is `source_key` +
  `catalog_version`). Conflating the two was a pre-implementation hazard;
  the separation is enforced by construction (two fields, two uses).

Hash rules (all sha256 hex, canonical fixed-order text, binary64 rendered
shortest-round-trip; no wall-clock input anywhere):

- `canonical_hash` (solution row) — sha256 of the canonical row text over
  subject/solution key, coherence status, rung, all element values, μ
  source, dominant observation key.
- entry hashes (provenance/warning/eligibility/solution) — sha256 of each
  row's canonical text, prefixed by the target kind; used as ledger
  `entry_hash` values for recovery classification.
- `manifest_hash` — sha256 of the canonical manifest text (run identity +
  every bundle + every eligibility row, canonical order).
- `batch_hash` — sha256 of `"k1007-batch-v1\n" + manifest text`. This is
  the identity the owner approves and the tool requires with `--apply`.

Determinism is verified by test (`identical inputs produce identical
batch/manifest hashes`; changed content ⇒ changed identity — never a silent
replacement). The pinned K1007-004 snapshot yields, on both Debug and
Release:

```
manifest_hash: ef2c9f63f59c81fd929d2156edbf88198ba9b2b54ed52eb570b87e55f210d3bf
batch_hash:    bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a
213 solutions, 1704 provenance rows, 22 warnings,
101 eligibility rows (99 eligible + 2 excluded)   [T-26 golden counts]
```

## 3. Draft → row mapping (fail closed; REQ-010-003a…d)

`map_draft_to_bundle` validates every field BEFORE any row is produced; the
first violation is reported with an actionable diagnostic and nothing is
written. Rules:

1. **State gate**: `Blocked` drafts are rejected outright (stage-2 gate —
   they never persist). `Completed` ⇒ real rungs; `Uncompleted` ⇒
   `P3_deferred` with ALL element values NULL and no provenance
   (`ck_sol_p3_null`; a P3 row can never carry values, so it can never be
   promoted to an active orbit — REQ-010-003b).
2. **Rung selection** (K1007-009 COH rules): all-observed elements ⇒
   `P0_observed`; any derived element ⇒ `P1_derived`; otherwise
   `P2_fallback`.
3. **Element ranges mirror the V004 `ck_sol_*` family and the R6 set**
   (`finite_in`, both bounds honored): `a > 0`, `0 ≤ e < 1`,
   `0 ≤ i ≤ 180`, angles `[0, 360)`, `epoch ≥ 0`, `μ > 0`; every value
   finite. Non-finite/out-of-range ⇒ rejection (T-12 class).
4. **μ source vocabulary** (M2 disposition): the DTO string must be one of
   the existing ENUM values `catalog_gm`, `derived_from_parent_mass`,
   `derived_from_relative_orbit`, `generated`, `estimated` — identical to
   the V004/V003 DDL ENUMs. Unmapped strings are rejected (fail closed, no
   row written). Surplus ENUM values stay legal-but-unused.
5. **Frame contract** (M1/OD-5): `reference_frame` uses the extended V005
   ENUM (`n/a`, `sky`, `system_plane`, `unspecified-completion`). Sky frame
   is legal ONLY on `inclination_deg`; sky frame on any other element is a
   mapping error (the DDL `ck_oep_sky_i` mirror). No code path converts a
   sky inclination into a synthetic orientation; generated Ω is recorded
   with its generated provenance and never as observed (REQ-010-003c).
6. **Provenance shape**: observed class requires a source observation key;
   the 8 `element_key` tokens match `kElementKeys` exactly (no mismatch
   found, per K1007-009 §8 closing note).
7. **Warnings**: flag tokens map to the documented W-vocabulary —
   `mu_crosscheck_mismatch` ⇒ `W-01`/`warn`, `low_quality_tperi` ⇒
   `W-06`/`warn`, `normalization_guard*` ⇒ severity `error`. Unknown tokens
   are rejected (never silently dropped). Coherence status: no flags ⇒
   `coherent`; `mu_crosscheck_mismatch` ⇒ `mixed_source`; other flags ⇒
   `incomplete`.
8. **Length caps** mirror the DDL (subject ≤ 128, solution_key ≤ 255,
   assumption_note ≤ 255, inputs_summary ≤ 512, policy_version ≤ 32, …).
9. `map_eligibility_record` enforces `ck_elig_excluded_shape` (excluded ⇒
   `reason_code` required), 64-hex `basis_hash`, policy version.
10. `build_manifest` additionally enforces: strictly ascending unique
    subject order, ascending unique eligibility order, and valid run
    identity; then computes manifest/batch hashes.

### M1–M6 disposition carried into this implementation

| ID | Disposition as implemented |
|---|---|
| M1 | V005 `reference_frame` ENUM extended with `'n/a'`; mapping emits it for NotApplicable scalar elements |
| M2 | Existing `mu_source` ENUM reused verbatim; DTO string mapped 1:1, unmapped rejected (test-covered) |
| M3 | `orbits` untouched by this module; P3 rows carry NULL elements (DDL + mapping double gate); no apply path writes `orbits` |
| M4 | `orbit_element_provenance` keyed by `solution_id` (engine resolves it from the bundle); drafts predate orbits rows |
| M5 | No period column added; out of scope (documented consequence unchanged) |
| M6 | Inclination CHECK `0 ≤ i ≤ 180` covers the observed range (max 164.5°); frame semantics unchanged |

## 4. Gated apply engine (REQ-010-005b, REQ-010-006a…c)

`OrbitApplyEngine::apply(manifest, authorization)`:

1. **Authorization gate FIRST**: refuses (`AuthorizationRefused`) unless
   `apply_authorized` is true AND `approved_batch_hash` equals the
   manifest's `batch_hash`. Refusal happens BEFORE any connection use —
   zero statements, zero transactions (test-asserted). The tool additionally
   refuses before reading environment or connecting.
2. **One transaction** (contract §13): begin → resolve/insert
   `generation_runs` (parameters JSON pins config identity + snapshot
   identity) → resolve `catalog_sources` by `(source_key, catalog_version)`
   (absent ⇒ fail closed, zero state) → insert batch row (state `writing`)
   → load existing ledger entries → per-target classify (§5) → INSERT
   solution/provenance/warning/eligibility + ledger entries → UPDATE batch
   `SET state = 'committed'` → commit. ANY failure ⇒ ROLLBACK, zero partial
   state (fake-connection fault injection at every execute/query/commit
   boundary verifies this).
3. **Statement whitelist** (defense in depth): only SELECT/INSERT on the
   draft-layer tables and the single UPDATE
   `orbit_apply_batches SET state = 'committed'` are permitted; every
   DELETE, DDL, REPLACE, and any access to `catalog_observations`,
   `orbits`, `celestial_bodies`, `systems` fails closed. The audit log
   (`statements_executed()`) is asserted by the statement-audit test
   (REQ-010-006c).
4. Solutions insert with lifecycle `'draft'` — never auto-approved;
   reviewed/approved rows are never overwritten (a locked row with drifted
   content is a Conflict).
5. No server startup hook or auto-apply exists: the engine is referenced
   only by the CLI tool and tests (git-diff-audited: no server source
   touched). Credentials come only from `KEPLER_DB_*` environment; the tool
   prints variable NAMES only, never values (K1007-002/003 pattern).
6. The engine never opens/closes connections (caller owns the lifecycle)
   and never issues DDL (migration runner's job only).

## 5. Recovery classification (contract §14–§15; REQ-010-006b)

Per ledger target, against existing `orbit_apply_entries` for the batch:

- entry present, hash EQUAL ⇒ **skip** (idempotent retry; counted, not
  rewritten);
- entry ABSENT ⇒ **write**;
- entry present, hash DIFFERENT ⇒ **Conflict**: stop, roll back, report
  both hashes for owner review (never silent replacement);
- existing solution row with identical `canonical_hash` ⇒ reuse (skip);
  with different hash ⇒ Conflict; locked lifecycle rows are never touched;
- existing batch row with a DIFFERENT `manifest_hash` ⇒ Conflict.

Interrupted-batch state is therefore always classifiable: the ledger is the
recovery unit, and re-running a committed batch is a no-op that stays
`Committed`.

## 6. CLI tool (REQ-010-005a/b/c)

`kepler1007-orbit-apply --snapshot <path> --metadata <path> [--apply
--approved-batch <hash>]`

- **Preview (default)**: pure offline. Verifies snapshot bytes + sha256
  against the K1007-004 pin, cross-checks the evidence metadata sha256,
  reads `retrieved_utc` as `catalog_version`, runs the K1007-007/008 core
  (parse → select → adapter → eligibility → completion), sorts drafts by
  planet (the completion core orders by hostname first; the manifest
  canonicalizes by subject — content unchanged, order canonicalized), builds
  the manifest, prints counts + identities. ZERO database access — no
  connection is opened on this path (non-mutating by construction).
- **Apply (opt-in)**: requires BOTH `--apply` and `--approved-batch`;
  refusal before any database access otherwise (exit 6). Then:
  `KEPLER_DB_*` env (names reported, values never printed) → SDK connect →
  connected-database-name verification (must equal the configured
  development database) → `OrbitApplyEngine::apply`. Exit 0 only on
  `Committed`; non-zero on refusal/conflict/failure with nothing partially
  applied.
- Exit codes: 0 success, 2 usage, 3 input/pin violation, 4 pipeline hard
  failure, 6 apply refused/conflict/failed.

## 7. Offline test surface (REQ-010-007a)

`tests/test_persistence.cpp` (CTest `kepler_validation_persistence`, always
registered, TIMEOUT 60, no SDK linkage, no environment dependency) covers:
mapping negatives (range/vocabulary/frame/shape/token/state), P3 nullity,
determinism + change-sensitivity, authorization refusal with zero statements
on a fake connection, happy-path apply over an in-memory fake
`ICatalogConnection` (row/entry counts, batch lifecycle, `'draft'`
lifecycle), fault injection at EVERY execute/query/commit boundary
(rollback ⇒ zero partial state), recovery classification (skip/absent/
different, batch-manifest conflict, solution-hash drift, stale ledger hash),
and the protected-table statement audit. This is FAKE-CONNECTION
verification; it is explicitly NOT MariaDB integration verification (that
is the owner-gated `database-acceptance-plan.md`, not executed here).

## 8. Known deviations / follow-ups

- None against the K1007-009 proposal (see
  `schema-implementation-notes.md`). One production defect found and fixed
  during testing: `finite_in` ignored its `hi_inclusive` bound (would have
  accepted `e = 1.0` and `angle = 360`); fixed and covered by negatives.
- `tests/test_schema_live.cpp` still asserts the pre-V004 "exactly three
  migration versions" (P1). It is gated OFF by default and is NOT part of
  any run here; the required follow-up is recorded in
  `database-acceptance-plan.md` §Follow-ups for the owner-authorized
  acceptance run.
