# K1007-009 — Final report: Orbital Persistence Architecture and Provenance Contracts

**Status: DESIGN ONLY. Nothing implemented, no migration executed, no
database touched, no bodies generated.** This report is the owner-approval
gate (REQ-009-010). Binding authority throughout: owner decision —
**Hybrid orbital-data policy C** (assignment §0).

## 1. Recommendation

Adopt the proposed **draft/solution persistence layer** as the next
implementation phase, under the conditions in §6–§7:

- **Do not repurpose the existing `orbits` table** as the draft carrier. It
  stays the applied-state game table (one row per body, all elements NOT
  NULL, coarse `orbit_provenance` ENUM, single observation FK). All new
  persistence is additive, append-only, and keyed to `generation_runs`.
- **Introduce five new tables via proposed migrations V004–V008:**
  `orbit_solutions` (per-run, per-planet solution with policy-C rung,
  coherence status, full element set, canonical hash, lifecycle status,
  supersession chain), `orbit_element_provenance` (8 per-element
  observed/derived/estimated/generated records with frame, formula,
  uncertainty, reproducible inputs), `orbit_scientific_warnings` (W-code,
  severity, reproducible diagnostics), `catalog_eligibility` (revised:
  hostname-keyed per-run decisions), and the apply ledger
  (`orbit_apply_batches`/`orbit_apply_entries`) for idempotent, recoverable,
  owner-gated application.
- **Keep the asteroid phase deferred** (V009): the design is generic enough
  for individual asteroid Keplerian orbits without change, but asteroid
  generation, the `asteroid` body_types seed, and `belt_members` belong to
  their own future authorized slice.
- **Keep the apply workflow strictly staged:** offline preview (no DB
  credentials) → pure validation → owner-gated privileged apply, with NASA
  observations INSERT-only forever and reviewed/applied rows never
  overwritten by re-runs.

## 2. Alternatives considered and tradeoffs

| Alternative | Why not chosen |
|---|---|
| Extend `orbits` with per-element provenance columns or a mixed-source ENUM value | Would mutate the applied-state table's contract, break K1007-003 store semantics and the importer's D-ORBITS policy, and cannot represent drafts that predate any `orbits` row. K1007-006 R10 already concluded the single ENUM is insufficient; the separate table is the less invasive fix. |
| Key provenance by `orbit_id` (K1007-006 §6.3 verbatim) | Drafts exist before apply; an `orbit_id`-keyed table cannot exist pre-apply. Re-keyed to `solution_id` with `applied_body_id` linking post-apply (mismatch M4). |
| `catalog_eligibility` with `PRIMARY KEY (system_id)` (K1007-006 §6.4 verbatim) | Eligibility is evaluated on hostnames before internal systems exist, and one row per system cannot retain per-run history. Revised to surrogate PK + `UNIQUE (generation_run_id, hostname)`. |
| Store snapshot hash as a first-class column on `catalog_sources` | Would ALTER a table holding imported, FK-referenced rows. Stored in `generation_runs.parameters` JSON instead (validated by existing `ck_gen_params_json`); risk RK-3 recorded, optional future ALTER. |
| Add a period column to the solution/orbit layer | Out of scope and unnecessary: P is derivable as 2π√(a³/μ) from stored (a, μ) under the same two-body semantics the μ cross-check uses; adding a redundant period column would create a second source of truth (mismatch M5, documented consequence). |
| Immediate refuse-on-mixed-source at ingestion | Scientifically cleaner but breaks continuity with the tested K1007-007/008 behavior (persist + flag, values preserved) and would discard usable observed elements. Left as owner decision OD-1 with the persist+flag default. |

## 3. Exact proposed migration order (proposal — NOT approved, NOT executed)

Full non-executed DDL in `migration-proposal.md` §2–§6:

1. **V004** `orbit_solutions` — solution/draft layer (FK targets all exist:
   generation_runs, systems, catalog_sources, catalog_observations,
   celestial_bodies).
2. **V005** `orbit_element_provenance` — per-element provenance (refined
   §6.3: `solution_id` key, `'n/a'` frame enum, string source key,
   `inputs_json`; optional sky-i strictness per OD-5).
3. **V006** `orbit_scientific_warnings`.
4. **V007** `catalog_eligibility` (revised §6.4).
5. **V008** `orbit_apply_batches` + `orbit_apply_entries`.
6. **V009 (DEFERRED)** `asteroid` seed + `belt_members` — only with the
   asteroid-phase assignment.

All five slice migrations are pure CREATE TABLE additions: no ALTER, no
change to any V001–V003 object, no backfill (nothing to backfill — `orbits`
has never been written by any catalog pipeline). Estimated growth ≈
0.6–0.7 MB per generation run at current scale (213 solutions, 1,704
provenance rows, ≥22 warnings, 101 eligibility rows). Rollback: additive
tables are harmless if unused; removal would be a new owner-approved
forward migration; git-revert of an applied migration file is a hard fail by
design (checksum history).

## 4. Hybrid policy C contract (summary)

Full contract in `hybrid-observation-policy.md`:

- **Coherence predicate COH-1…COH-6** (source identity, solution identity,
  uncertainty consistency, parameter dependency, central-mass validity,
  epoch/time scale) defines when an element set may be treated as one
  observational solution.
- **Deterministic ladder P0→P3:** coherent observed solution → justified
  derivation (Kepler III / Tperi→M0 only) → explicitly flagged approximate
  fallback → defer (no fabricated scale/mu/phase). Strict order; the chosen
  rung is recorded per solution.
- **Mixed-source handling:** never average, never silently prefer; conflicts
  retained as observations, recorded as warnings W-01/W-02 with both
  solution keys; dependent derivations not performed on incoherent inputs.
- **Real diagnostics from K1007-008 (no invented values):** Kepler-1007 b
  (a from KOI-table solution, P from Morton 2016; rel-diff 0.2482 > 0.1
  tolerance; persisted + flagged, never relabeled); unresolved cases BD-10
  3166 b (3.2σ, zero-uncertainty a), Kepler-32 b (2.1σ), Kepler-32 c
  (13.8σ) — all persisted with warnings, none a gameplay blocker; excluded
  hosts `2MASS J11011926-7732383` / `2MASS J16262785-2625152`
  (`host_mass_unavailable`, no 1 M☉ substitution).
- **Warnings are separate from eligibility:** eligibility depends only on
  observed host mass (R-ELIG-01); W-01…W-06 attach to solutions with
  severity and reproducible diagnostics.

## 5. Compatibility findings

- Frame/epoch conventions carried forward exactly from K1007-008/K1007-006:
  right-handed 3-1-3, sky vs system-plane never converted, E0 = 2450000.0
  BJD (config, part of `config_identity`), `epoch_game_us` =
  llround((t_BJD−E0)·86400·10⁶), all current drafts epoch 0, angles
  normalized [0,360), phase never inferred from period alone
  (`frame-epoch-compatibility.md`).
- **Six DTO↔storage mismatches flagged, none silently redefined** (M1–M6):
  `'n/a'` frame enum gap (resolved in proposal), `mu_source` surplus ENUM
  values (existing vocabulary reused, unmapped strings fail closed), coarse
  `orbit_provenance` ENUM (per-element table is the durable record; P3 rows
  can never reach `orbits`), `orbit_id` keying (re-keyed), no period column
  (derivation documented), >90° inclinations (CHECK-compatible, frame-
  tagged).
- Timescale ambiguity (TDB/barycentric correction ignored by the linear
  game-time map) is stated, not hidden; benign today, material only if a
  future slice introduces absolute dating.
- Storage precision: binary64 end-to-end, shortest-round-trip serialization
  required both directions; epoch round-trip ≤ 1e-9 (existing golden tests
  become permanent acceptance, T-28).

## 6. Unresolved choices (owner decisions — gate the implementation slice, not this design)

| ID | Decision | Default if no preference stated |
|---|---|---|
| OD-1 | Mixed-source policy: persist+flag (continuity) vs defer vs re-source per solution | persist+flag |
| OD-2 | Follow-up observation for the 3 unresolved μ cases | record-only |
| OD-3 | Confirm record-only flag semantics match owner scientific intent | confirmed-as-documented |
| OD-4 | Whether P2 approximate fallback is config-disableable per run | enabled, flagged |
| OD-5 | DB-enforced strictness `sky` frame only on `inclination_deg` (honesty-by-construction; reversible) | yes |

Plus RK-3 (snapshot hash in run JSON vs first-class column — optional future
ALTER) recorded in `persistence-contracts.md` §16.

## 7. Evidence and scope audit

- Baseline: `master` @ `616b770` unchanged; full git status, protected-file
  inventory, snapshot pin re-verification (`6a049dd7…3ea49e3`), and offline
  CTest runs in `evidence/preflight.md` — **Debug 11/11 passed (42.32 s),
  Release 11/11 passed (5.90 s)**, both offline-configured (LIVE_DB/SCHEMA
  tests OFF); these exercise existing capabilities only and are not
  acceptance of this design.
- Phase 4 review in `evidence/design-review.md`: DDL-vs-source cross-checks
  (element vocabulary, mu_source ENUM, frame enum, FK targets, CHECK
  parity), internal consistency, scope audit, `git diff --check` clean,
  no secret leakage, zero `.sql` files created.
- **Scope compliance:** design/investigation/documentation only; all
  artifacts inside `assignments/K1007-009/`; no migrations executed; no DB
  writes or reads; no source/test/CMake/migration/snapshot edits; no body
  generation; no network access; nothing staged or committed. Every future
  DB-touching test in `verification-plan.md` is marked NOT RUN with its
  authorization boundary stated (E1–E4 classes; §4).

## 8. Recommended next implementation slice and exact authorization needed

**Slice (proposed, not started):** implement the read-only draft-apply tool
for stages 3–4 of `persistence-contracts.md` §13 — migrations V004–V008
(authored per the approved DDL), a fake-connection-tested apply engine
(K1007-004 `ICatalogConnection` pattern), owner-gated privileged apply, and
the E1/E2 test tier (T-01…T-08, T-10, T-12, T-27, T-30) plus disposable-DB
migration tests (T-13).

**Authorization required before that slice begins:**

1. Owner approval of this design document set (including the V004–V008 DDL
   as authored, and the OD-1…OD-5 dispositions in §6);
2. A new owner-approved implementation assignment referencing K1007-009
   (this assignment does not create it);
3. For E3/E4 tests only, per-run explicit DB authorization using the
   existing opt-in pattern (dedicated test database; the NASA observation
   layer is never a write target — T-23 is a non-waivable gate).

## 9. Terminal state

No persistence implementation, migration execution, database change, or body
generation is authorized by this assignment. The design, contracts,
proposals, and verification plan above are delivered for owner review.

**STOP — AWAITING OWNER APPROVAL**

K1007-009 DESIGN DELIVERED — AWAITING OWNER REVIEW. NO PERSISTENCE
IMPLEMENTATION OR DATABASE CHANGES AUTHORIZED.