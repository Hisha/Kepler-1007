# K1007-009 — Verification and acceptance specification (REQ-009-008)

**All tests in this document are future tests. Every row is marked NOT RUN.
No result in this document is an execution result; nothing was invented.**
Existing tests cited as precedent (kepler_validation_generation,
kepler_snapshot_generation_acceptance, kepler_orbit_preview_acceptance,
kepler_schema_live_integration) were run only in their existing form during
preflight (11/11 Debug, 11/11 Release, offline — `evidence/preflight.md` §6);
they do **not** exercise any persistence capability proposed here.

## 1. Evidence classes and authorization boundaries

| Class | Means | Authorization needed |
|---|---|---|
| **E1 offline-pure** | deterministic tests over in-memory fixtures + the pure core (no DB, no network, no environment) | none beyond a normal build/assignment |
| **E2 offline-fake** | tests against fake `ICatalogConnection` (K1007-004 pattern) — validates tool logic, **cannot** validate DB-enforced CHECKs/UNIQUEs | none |
| **E3 live-schema** | tests against the owner-authorized development database via `KEPLER_ENABLE_SCHEMA_TESTS` / `KEPLER_DB_*` (existing `kepler_schema_live_integration` pattern) | **explicit owner DB authorization per run** |
| **E4 privileged-apply** | tests exercising the future apply tool's write path | explicit owner authorization **and** a dedicated test dataset/database; never the NASA observation layer |

DB-level guarantees (CHECK constraints, UNIQUE keys, FK CASCADE/SET NULL,
transaction rollback) are only observable in E3/E4; E2 tests the tool's
*logic* around them.

## 2. Future test matrix

Pass/fail gate convention: a case PASSES only if the stated observable
outcome occurs exactly; any deviation (including "close" values) FAILS.
Fail-closed everywhere: unexpected conditions produce explicit errors, never
silent acceptance.

### 2.1 Policy-C selection and provenance (mostly E1; shape logic E2)

| ID | Case | Expected observable outcome | Class | Status |
|---|---|---|---|---|
| T-01 | Coherent vs mixed-source selection: fixture with a/P from two different solution keys | `coherence_status='mixed_source'`, W-01 recorded with both solution keys; COH-complete fixture → `coherent`, no W-01; rung ladder P0→P3 deterministic on repeated runs | E1 | NOT RUN |
| T-02 | Uncertainty and μ-mismatch preservation: the 21 real flags from the pinned snapshot | every flag preserved verbatim; rel-diff strings match K1007-008 golden values (0.1012–3.4111 band); **no value ever altered by a flag** | E1 | NOT RUN |
| T-03 | Per-element provenance completeness | exactly 8 provenance rows per completed solution; observed⇒source present; derived⇒formula present; generated⇒neither; a mixed-source solution is never wholly `observed` | E1 (+E2 shape) | NOT RUN |
| T-04 | Missing host mass: the 2 known hosts (`2MASS J11011926-7732383`, `2MASS J16262785-2625152`) | `excluded` / `host_mass_unavailable`; observations untouched; no 1 M☉ substitution anywhere (grep-enforced pattern from K1007-007) | E1 | NOT RUN |
| T-05 | Missing phase: planets without Tperi | M0 class `generated` with seeded value; planets with Tperi → M0 `derived` (formula `R-CMP-M0-1`) with inputs recorded; **period alone never yields a phase** (negative fixture: P-only input produces no M0 derivation) | E1 | NOT RUN |
| T-06 | Transit inclination vs synthetic plane | observed i (89.94°; the 6 values > 90° up to 164.5°) stored verbatim with frame `sky`; generated i frame `system_plane`; no code path converts frames (grep assertion); Kepler-1007 b i never relabeled polar | E1 | NOT RUN |
| T-07 | Deterministic re-runs | byte-identical canonical text across double-run and shuffled inputs (extends the existing K1007-007 contract to the store write contract) | E1 | NOT RUN |
| T-08 | Invalid units | `unexpected_unit` flagged rejection; value never reinterpreted; original cell preserved in rejection record | E1 | NOT RUN |
| T-09 | Invalid units and epochs (storage) | negative `epoch_game_us`, e outside [0,1), μ ≤ 0, a ≤ 0 rejected by CHECKs; epoch round-trip ≤ 1e-9 with shortest-round-trip serialization | E3 | NOT RUN |
| T-10 | Duplicate/conflicting identities | duplicate hostname → `duplicate_hostname` record, catalog continues; two conflicting candidate observations for one property → both retained, W-02 with both observation ids | E1 (+E3 unique keys) | NOT RUN |
| T-11 | Frame-token storage parity | every DTO `ReferenceFrame` token (incl. `n/a`) insertable into `reference_frame`; the K1007-006 §6.3 three-value enum alone would reject `n/a` (documents mismatch M1 resolution) | E3 | NOT RUN |
| T-12 | mu_source vocabulary mapping | DTO `mu_source` strings map onto the existing ENUM; an unmapped string fails closed (apply rejects, no row written) | E2 | NOT RUN |

### 2.2 Schema, lifecycle, idempotence, safety (E3/E4 — DB authorization required)

| ID | Case | Expected observable outcome | Class | Status |
|---|---|---|---|---|
| T-13 | Migration apply V004–V008 | idempotent second run (checksum-skip); tampered file → hard fail with version + statement index, no skips reported (existing runner semantics) | E3 | NOT RUN |
| T-14 | Provenance shape CHECKs | inserting observed-without-source, derived-without-formula, generated-with-source each rejected by the DB (errno/CHECK violation), nothing written | E3 | NOT RUN |
| T-15 | Sky-frame strictness (OD-5, if approved) | `reference_frame='sky'` on `lon_asc_node_deg` rejected; on `inclination_deg` accepted | E3 | NOT RUN |
| T-16 | Rung shape CHECKs | P3 row carrying any element value rejected; non-P3 row without a/μ rejected | E3 | NOT RUN |
| T-17 | Identity uniqueness + hash conflict | same `(generation_run_id, subject_key)` twice → duplicate-key error; same key with different `canonical_hash` → conflict report, zero writes | E3 (+E2 tool logic) | NOT RUN |
| T-18 | Multi-star parent hierarchy | binary-host planets (BD-14 3065 b, BEBOP-3 b, BEBOP-4 AB b) apply with R1 matrix respected and `binary_host` warning preserved; hierarchy validation via `orbit_rules` under locks | E3/E4 | NOT RUN |
| T-19 | Snapshot/version drift | new snapshot hash ⇒ new `generation_runs` row + new solutions; previous-run solutions byte-unchanged; approved→superseded chain queryable | E3 | NOT RUN |
| T-20 | Partial failure / rollback | fault injection mid-apply-transaction ⇒ ROLLBACK, zero solution rows, ledger `failed`; recovery run classifies every target skip/write/conflict correctly | E3/E4 | NOT RUN |
| T-21 | Concurrent writers | two apply processes contend: ordered FOR UPDATE locking serializes; deadlock (40001/1213) retried ≤ 3 then fail-closed; no partial hierarchy | E3 | NOT RUN |
| T-22 | Idempotent re-apply | identical batch re-run ⇒ no-op (`verified` ledger states, zero new rows, zero status changes) | E3/E4 | NOT RUN |
| T-23 | NASA original preservation | statement-level assertion: the apply path emits no UPDATE/DELETE against `catalog_observations`/`catalog_sources`; observation row count + checksums unchanged before/after any apply | E3/E4 | NOT RUN |
| T-24 | Deferred rows never reach gameplay | P3 solution cannot be applied to `orbits` (tool refuses; `orbits` NOT NULL CHECKs would reject anyway); no fabricated scale in any applied row | E2+E3 | NOT RUN |
| T-25 | Lifecycle write-lock | re-run against a `reviewed`/`approved`/`applied` solution produces a new draft + conflict report, never overwrites the locked row (element values byte-identical after re-run) | E3 | NOT RUN |
| T-26 | Golden counts on the real snapshot | after a full apply-dry-run: 213 solution rows, 1,704 provenance rows, ≥ 22 warning rows (21 μ + 1 Tperi), 101 eligibility rows (99+2) for the current pin | E3 | NOT RUN |
| T-27 | Warning diagnostic fidelity | `diagnostics_json` for each W-01 contains the exact rel-diff/tolerance strings the core emits (byte comparison against core output) | E1+E3 | NOT RUN |
| T-28 | Epoch precision after persistence | persisted `epoch_game_us` → inverse BJD round-trip ≤ 1e-9 (golden exact-integer + quarter-day cases, K1007-008 pattern) | E3 | NOT RUN |
| T-29 | Future asteroid phase (out of scope here) | `belt_members` slot/uniqueness checks; asteroid seed FK prerequisite; R1 matrix extension — **only when that phase is authorized** | E3 | NOT RUN (deferred) |
| T-30 | Negative configuration checks | existing T3-style negative CMake discovery check remains green after any CMake additions (regression guard) | E1 | NOT RUN |

## 3. Pass/fail gates (acceptance)

1. **G-A (design→code entry):** owner approval of this design AND of owner
   decisions OD-1…OD-5 (`hybrid-observation-policy.md` §8,
   `persistence-contracts.md` §16) before any implementation assignment.
2. **G-B (E1/E2 gate):** T-01…T-08, T-10, T-12, T-27(E1 part), T-30 all
   pass in Debug **and** Release; any failure blocks migration authoring.
3. **G-C (migration gate):** T-13 passes on a disposable database;
   checksum semantics verified; `git diff --check` clean; no executable
   `.sql` outside owner-approved migration files.
4. **G-D (apply gate):** T-14…T-26, T-28 pass under explicit DB
   authorization; T-23 (NASA preservation) is a hard, non-waivable gate.
5. No gate may be waived by weakening an assertion (repo testing rules);
   a failed gate stops the slice.

## 4. Tests requiring explicit DB authorization

T-09, T-11, T-13, T-14, T-15, T-16, T-17, T-18, T-19, T-20, T-21, T-22,
T-23, T-24 (E3 part), T-25, T-26, T-28 — i.e. everything touching a real
database. These follow the existing opt-in pattern (`KEPLER_ENABLE_SCHEMA_TESTS`
/ `KEPLER_DB_*`, dedicated build directory, `kepler1007` database guards)
and require per-run owner authorization; the default suite stays
DB-free. T-29 additionally requires the asteroid-phase assignment.

## 5. Explicit non-claims

- No test above has been run; no PASS result is claimed or implied.
- The preflight CTest runs (11/11, both configs) exercised only the
  **existing** K1007-002…K1007-008 capabilities; they are baseline evidence,
  not acceptance of this design.
- No propagation, body generation, or server integration is tested or
  implied anywhere in this plan.