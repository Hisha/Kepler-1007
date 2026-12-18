# K1007-010 — Final report (owner-facing)

Assignment: `assignments/K1007-010-assignment.md` (frozen copy
`assignments/K1007-010/assignment.md`, sha256 verified identical).
Date: 2026-12-16.

**K1007-010 OFFLINE PERSISTENCE FOUNDATION DELIVERED — AWAITING OWNER
APPROVAL FOR DATABASE VERIFICATION. NO DATABASE MIGRATIONS EXECUTED.**

## 1. What was delivered

### 1.1 Migrations (AUTHORED, NOT EXECUTED)

`migrations/V004__orbit_solutions.sql` … `V008__orbit_apply_ledger.sql` —
DDL byte-identical to the K1007-009 `migration-proposal.md` §2–§6 fenced
blocks (diff-verified; header comments adapted to repo convention), single
trailing newline each. Checksums pinned in `tests/test_orbit_rules.cpp`:

| File | sha256 (prefix) |
|---|---|
| V004__orbit_solutions.sql | `ca63e515…caed` |
| V005__orbit_element_provenance.sql | `8960b82c…4cb0` |
| V006__orbit_scientific_warnings.sql | `0a8f4b7b…544a` |
| V007__catalog_eligibility.sql | `3a63e283…d980` |
| V008__orbit_apply_ledger.sql | `3c2f86a6…f5fa6` |

No V009 (asteroid deferred). No destructive DDL, no procedural SQL, no
ALTER of V001–V003 objects. **No SQL of any kind was executed by this
assignment; no MariaDB database (including disposable/development) was
accessed or modified.**

### 1.2 Production code (IMPLEMENTED)

New module `src/persistence/` (additive; no existing source modified except
additive CMake registration):

- `persistence.hpp/.cpp` — V004–V008 row DTOs, fail-closed draft→row
  mapping (range/vocabulary/frame/shape validation mirroring the DDL
  CHECKs), deterministic canonical identities (run identity, per-row
  canonical/entry hashes, manifest_hash, batch_hash), manifest build with
  ordering/uniqueness enforcement. `solution_key` =
  `<solution_namespace>:<subject_key>` (`pscomppars:k1007-004:<pl_name>`,
  contract §12.4), kept strictly separate from `catalog_sources`
  resolution.
- `apply_engine.hpp/.cpp` — gated transactional apply over
  `catalog::ICatalogConnection`: authorization gate enforced BEFORE any
  connection use; one transaction with rollback on every failure path;
  statement whitelist (sole UPDATE = batch state transition); recovery
  classification (skip/absent-write/different-hash-conflict); solutions
  inserted as lifecycle `draft`; audit log of every statement.
- `apply_tool.cpp` — CLI `kepler1007-orbit-apply`: default preview is pure
  offline (pin verification + K1007-007/008 core + manifest, zero DB
  access); `--apply` additionally requires `--approved-batch <hash>` and
  refuses before any environment/connection access otherwise; DB
  configuration via `KEPLER_DB_*` env only (names reported, values never
  printed); connected-database verification before any statement.

CMake: one new executable target and one new test target, both additive.

### 1.3 Tests (IMPLEMENTED AND RUN — offline)

- `tests/test_persistence.cpp` — new always-on CTest
  `kepler_validation_persistence` (TIMEOUT 60, no SDK linkage, no
  environment dependency): 127 checks covering mapping negatives, P3
  nullity, determinism/change-sensitivity, authorization refusal with zero
  statements, happy-path apply over an in-memory fake connection, fault
  injection at every execute/query/commit boundary (rollback ⇒ zero
  partial state), recovery classification, protected-table statement audit.
- `tests/test_orbit_rules.cpp` — authorized additive update (migration
  discovery 3→8, checksum map, skip counts); no assertion removed or
  weakened.
- `tests/test_schema_live.cpp` — deliberately NOT modified (gated live-DB
  test); its stale "exactly three versions" P1 assertion is recorded as a
  required follow-up in `database-acceptance-plan.md` §14.

## 2. Verification actually performed (offline)

Full details: `evidence/verification.md`. Summary:

- Clean from-scratch Debug and Release builds (external SDK prefix,
  LIVE_DB/SCHEMA test flags OFF): both exit 0.
- Full CTest, both configurations: **12/12 passed** (baseline was 11/11;
  the addition is the new persistence suite). Every preflight baseline test
  still passes; snapshot/generation baselines (101/215/218/99/2/213/21/1)
  unchanged.
- CLI preview on the pinned snapshot (Debug + Release): golden T-26 counts
  exact — 213 solutions, 1,704 provenance rows, 22 warnings, 101
  eligibility rows (99 eligible + 2 excluded);
  `manifest_hash ef2c9f63…0d3bf`,
  `batch_hash bbf4fdda…9e4a`; two consecutive runs byte-identical
  (determinism).
- Negative gate re-proven offline: `--apply` without `--approved-batch`
  exits 6 with refusal BEFORE any database access.
- One production defect found and fixed during testing: `finite_in()`
  ignored its `hi_inclusive` bound (would have accepted `e = 1.0`,
  `angle = 360`); fixed, covered by negatives, golden identities unchanged.
- Final audit: `git diff --check` exit 0; tracked modifications are exactly
  the three authorized files; protected hashes re-verified unchanged
  (V001 `1fd74db2…`, V002 `94994b67…`, V003 `3994a817…`, snapshot gz
  `6a049dd7…`); nothing staged or committed; `build/integration`,
  `build/live-db`, `build/test-db` untouched; no credential material in any
  output or document.

## 3. Authoring not executed / NOT RUN (blocked by assignment §0B)

- Migration execution of V001–V008 against any real database: NOT RUN.
- Real-MariaDB apply (happy path, idempotent re-apply, fault injection,
  concurrency): NOT RUN.
- CHECK/FK/ENUM enforcement under real InnoDB (T-09, T-11, T-13…T-28
  E3/E4 subset): NOT RUN.
- Live schema-integration test: NOT RUN (gated OFF; also requires the
  P1-count follow-up first).

The complete, unexecuted procedure — naming/isolation, credentials scope,
backup, V001–V003 baseline, exact commands, introspection, FK/CHECK tests,
rollback/fault injection, concurrency/idempotence, originals protection,
teardown, expected evidence, thread-bound note, authorization list — is
`database-acceptance-plan.md`.

## 4. Deviations and unresolved issues

- Schema deviations from the K1007-009 proposal: **none** (see
  `schema-implementation-notes.md`). M1–M6 dispositions carried into the
  implementation as documented in `persistence-implementation-contract.md`
  §3.
- Scientific deviations: none. No value generated, altered, or reinterpreted
  by the persistence layer; sky inclinations never converted; generated Ω
  never recorded as observed (OD-5).
- Unresolved: the `test_schema_live.cpp` P1 count (follow-up recorded);
  all §3 items above (owner-gated).
- No BLOCKED/FAILED requirement in the offline register: every REQ-010-*
  row is DONE except the DB-execution subcases, which are BLOCKED by
  assignment §0B by design (see the register in `assignment-progress.md`).

## 5. STOP

Per the assignment: **STOP — AWAITING OWNER APPROVAL FOR DISPOSABLE-DB
VERIFICATION.** No DB execution, server integration, asteroid generation,
staging, or commits will be performed without separate owner authorization.
