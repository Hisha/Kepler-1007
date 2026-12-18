# K1007-010 — Assignment progress and requirements register

Assignment: `assignments/K1007-010-assignment.md` (installed copy:
`assignments/K1007-010/assignment.md`, sha256
`36821bf16d806d01372d453fb3f359455f7f9c93f0a06dacfa736da1d745a9a3`,
verified identical).

Naming note: the kickoff text refers to `K1007-010-assignment-progress.md`;
the assignment's §3 deliverable list names `assignments/K1007-010/
assignment-progress.md`. The deliverable-list location is used (this file).

Boundary status (binding for the whole assignment):

- (A) Design approved → authoring V004–V008 migration files and implementing
  code is authorized.
- (B) Database execution NOT approved → **no SQL is executed anywhere, no
  MariaDB database is accessed or modified** (including disposable/
  development). All DB-required cases are NOT RUN / BLOCKED, never PASS.
- No V009 (asteroid deferred). No staging/commits. No importer/server/
  simulation/snapshot changes. No new NASA download.

## Phase log

### Phase 0 — Preflight and contract freeze

- [done] Read all authorities: AGENTS.md, K1007-010 assignment, K1007-009
  design set (migration-proposal, persistence-contracts, verification-plan,
  hybrid-observation-policy, frame-epoch-compatibility, current-state-
  inventory, final-report, evidence/preflight), K1007-007 contracts, K1007-008
  preview contract, repo sources (src/generation/*, src/preview/*,
  src/db/migration_runner, src/db/orbit_rules, src/catalog/importer,
  src/catalog/sdk_connection), migrations V001–V003, CMakeLists (root/src/
  tests).
- [done] Git baseline recorded (see `evidence/preflight.md` §1): branch
  `master`, HEAD `616b7709fda144c2c52ceeb2c93fca7deebf8fd2`, pre-existing
  K1007-006…009 tracked-modified/untracked work preserved.
- [done] Migration checksums recorded: V001 `1fd74db2…f2f`, V002
  `94994b67…62`, V003 `3994a817…d` (full values in evidence/preflight.md §2).
  No V004+ exists before this assignment.
- [done] Snapshot pin verified: gz sha256
  `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3`,
  1,085,150 bytes, matches sidecar; uncompressed pin
  `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`
  (re-verified on every acceptance CTest run).
- [done] Toolchain/SDK: cmake 4.2.3, g++ 15.2.0 (GCC 15.2.0), ctest 4.2.3;
  SDK `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb`; MariaDB Connector/C
  3.4.11; both build dirs configured with KEPLER_ENABLE_LIVE_DB_TESTS=OFF
  and KEPLER_ENABLE_SCHEMA_TESTS=OFF (no live-DB test registered).
- [done] Safe offline Debug+Release CTest baseline (11/11 both configs;
  result recorded in evidence/preflight.md §6).

### Phase 1 — Migration and DTO implementation

- [done] V004–V008 authored under `migrations/` exactly per K1007-009
  migration-proposal.md §2–§6 (DDL byte-identical to the fenced blocks;
  headers adapted to repo convention); checksums pinned; no V009.
- [done] `tests/test_orbit_rules.cpp` updated additively (3→8 versions,
  checksum map, skip counts); no assertion removed/weakened; rebuilt and
  passed in Debug.
- [done] Reconciliation against V001–V003 + data dictionary recorded in
  `schema-implementation-notes.md` (zero deviations; FK targets verified
  present; mu_source ENUM matches V003/V004 exactly; R6 ranges mirrored by
  ck_sol_*).
- [done] DTOs + mapping implemented in `src/persistence/persistence.hpp/
  .cpp` (fail-closed validation; deterministic identities; M1–M6
  dispositions carried per persistence-implementation-contract.md §3).

### Phase 2 — Offline preview and gated apply engine

- [done] `src/persistence/apply_engine.hpp/.cpp`: authorization gate
  (refusal BEFORE any connection use), one transaction with rollback on
  every failure path, statement whitelist (sole UPDATE = batch state),
  recovery classification (skip/absent/different-conflict), lifecycle
  'draft', audit log.
- [done] `src/persistence/apply_tool.cpp` CLI `kepler1007-orbit-apply`:
  default preview pure offline (pin verify → K1007-007/008 core → manifest
  → golden counts + identities, zero DB access); `--apply` requires
  `--approved-batch`, refuses before env/connection otherwise; KEPLER_DB_*
  env (names only); connected-DB verification; exit-code contract.
- [done] Additive CMake targets in `src/CMakeLists.txt` and
  `tests/CMakeLists.txt`.

### Phase 3 — Permanent regression tests

- [done] `tests/test_persistence.cpp` (CTest `kepler_validation_persistence`,
  always registered, TIMEOUT 60, fake ICatalogConnection, no SDK linkage):
  127 checks — mapping negatives, P3 nullity, determinism, authorization
  refusal (zero statements), happy path, fault injection at every
  execute/query/commit boundary (rollback ⇒ zero state), recovery
  classification, protected-table statement audit.
- [done] One production defect found and fixed: `finite_in()` ignored
  `hi_inclusive` (would accept e=1.0 / angle=360); fixed + negative-covered;
  golden identities unchanged.
- [done] `persistence-implementation-contract.md` written.

### Phase 4 — Independent offline verification

- [done] Clean from-scratch Debug + Release builds (external SDK prefix;
  LIVE_DB/SCHEMA flags OFF): both exit 0.
- [done] Full CTest both configs: 12/12 passed (baseline 11/11 + new
  persistence suite); snapshot/generation baselines unchanged.
- [done] CLI preview golden counts exact on Debug + Release
  (213/1,704/22/101); determinism verified; `--apply`-without-approval
  refusal re-proven (exit 6, no DB access).
- [done] `evidence/verification.md` written; `git diff --check` exit 0;
  protected hashes re-verified unchanged.

### Phase 5 — Owner handoff

- [done] `database-acceptance-plan.md` authored (NOT EXECUTED; includes
  the test_schema_live.cpp P1-count follow-up and the full authorization
  list).
- [done] `final-report.md` written with the required terminal statement.
- [done] This register updated; repository audited (nothing staged or
  committed; all pre-existing work preserved).
- STOP — awaiting owner approval for disposable-DB verification.

## Requirements register

One row per independently verifiable requirement (plus negative cases).
Status values: PENDING / IN PROGRESS / DONE / BLOCKED (DB execution, by
assignment §0B). "Evidence" points at files/commands recorded below.

| ID | Requirement (assignment §1) | Negative case | Expected result | Actual result | Evidence | Status |
|---|---|---|---|---|---|---|
| REQ-010-001a | Preflight: git baseline, migration list+checksums, toolchain/SDK, test-suite config, snapshot identity, DB safety config, protected inventory | — | all recorded before any change | recorded | evidence/preflight.md §1–§5 | DONE |
| REQ-010-001b | Safe offline Debug+Release CTest baseline, only after confirming no live-DB tests enabled | live/schema tests accidentally registered | 11/11 both configs, no DB test present | 11/11 Debug (39.37 s) + 11/11 Release (5.53 s); no DB test registered | evidence/preflight.md §6 | DONE |
| REQ-010-001c | assignment-progress.md register (this file) | — | one row per requirement + negative case | this file | this file | DONE |
| REQ-010-002a | V004–V008 authored under migrations/ exactly per K1007-009 migration-proposal.md; runner grammar (V(\d{3})__name.sql, ';' split, no procedural SQL); checksum-compatible | unsupported construct / illegal FK order / destructive DDL | 5 files authored; static inspection clean; V001–V003 bytes unchanged | 5 files authored, DDL byte-identical to proposal (diff-verified); checksums pinned in test_orbit_rules.cpp; V001–V003 hashes unchanged | migrations/V004…V008, schema-implementation-notes.md | DONE |
| REQ-010-002b | Reconcile every FK/enum/check/key/index/type/nullability/lifecycle/dependency against V001–V003 + data dictionary; document deviations | silent redesign | documented reconciliation; deviations listed (expect: none beyond proposal) | reconciliation complete; zero deviations (FK targets present, mu_source ENUM exact match, R6 mirrored by ck_sol_*) | schema-implementation-notes.md | DONE |
| REQ-010-002c | NO SQL executed anywhere; no DB accessed (incl. disposable); no V009 | any migration run / any DB connection | zero DB access this assignment; all DB cases NOT RUN/BLOCKED | enforced throughout; no connection ever opened in any run; all DB cases NOT RUN/BLOCKED in every deliverable | final-report.md §3; database-acceptance-plan.md header | DONE |
| REQ-010-003a | Persistence DTOs + mapping preserve 8 element keys, provenance classes, source observation/solution identity, run identity (generator key/version, seed, config identity, snapshot hash), frame + time scale, warnings, eligibility, lifecycle | malformed/missing/contradictory/non-finite/out-of-range data | fail-closed rejection before any apply; documented mismatch map (M1…M6) | mapping fail-closed with actionable diagnostics; M1–M6 dispositions documented and carried | src/persistence/persistence.*, contract §3; tests | DONE |
| REQ-010-003b | P3 deferred records can never become active orbits | P3 row carrying values; apply of P3 | rejected by mapping validation (and DDL ck_sol_p3_null) | Uncompleted ⇒ P3 with ALL elements NULL + no provenance (mapping gate + DDL); negative tests cover P3-with-values shapes | tests/test_persistence.cpp; V004 ck_sol_p3_null | DONE |
| REQ-010-003c | Sky inclination never converted to synthetic orientation; generated Ω never treated as observed (OD-5 sky-i CHECK) | sky frame on non-inclination element; frame conversion path | rejected / no such path (grep-enforced) | sky frame legal only on inclination_deg (mapping error otherwise; V005 ck_oep_sky_i mirror); no conversion path exists in persistence code; negative test covers it | tests/test_persistence.cpp; contract §3.5 | DONE |
| REQ-010-003d | μ source vocabulary preserved; R6 constraints preserved | unmapped mu_source string | fail closed, no row written (T-12) | closed vocabulary = exact V003/V004 ENUM (5 values); unmapped strings rejected; R6 ranges mirrored + boundary-fixed (finite_in hi bound) | tests/test_persistence.cpp | DONE |
| REQ-010-004a | Deterministic draft identity: same snapshot/config/seed/algorithm ⇒ identical canonical identities; no wall-clock in identity | — | identical canonical_hash on repeated runs | identical batch/manifest hashes across runs (test + two live preview runs byte-identical); no wall-clock input anywhere | tests/test_persistence.cpp; evidence/verification.md §4 | DONE |
| REQ-010-004b | Changed inputs ⇒ new reviewable revision, never silent replacement; collision/duplicate-key/conflict detection; idempotent retry distinguished from overwrite | same (run,subject) different hash; duplicate hostname | conflict reported, zero writes; retry classified skip | changed content ⇒ changed identities (test); batch-manifest mismatch / solution-hash drift / stale ledger hash all ⇒ Conflict + rollback; identical ⇒ skip (idempotent re-apply test) | tests/test_persistence.cpp §6 | DONE |
| REQ-010-005a | Offline preview/validate path using K1007-007/008 core; no DB connection required | preview attempting DB | preview never opens a connection; default command path non-mutating | preview path returns before any env/connection code; golden counts exact (213/1,704/22/101) | src/persistence/apply_tool.cpp; evidence/verification.md §4 | DONE |
| REQ-010-005b | Apply path separately invoked; requires explicit operator flag AND approved batch identity; absent authorization ⇒ refuse BEFORE connecting | missing flag / missing batch identity | refusal with diagnostic, no connection opened | engine gate refuses with zero statements (test); CLI refuses with exit 6 before env/connection (live negative run) | tests §3; evidence/verification.md §4 | DONE |
| REQ-010-005c | No server startup hook / auto-apply; no credentials in logs | server wiring; credential logging | server untouched (git diff proves); log strings contain no credential material | git status: no server source modified; tool prints env NAMES only; secret review clean | final-report.md §2; evidence/verification.md §6 | DONE |
| REQ-010-006a | Transactional apply engine over the real HishaFramework connection contract (thread-bound); fake-connection-testable interface | — | one transaction: batch → solutions/provenance/warnings/eligibility → ledger → commit; rollback on any failure | engine runs over ICatalogConnection (the SDK adapter's interface), single transaction, rollback on every failure path (fault-injection tested); thread-bound usage documented (plan §13) | src/persistence/apply_engine.*; tests §5 | DONE |
| REQ-010-006b | Recovery: entry+hash equal ⇒ skip; absent ⇒ write; different ⇒ conflict stop; interrupted-batch classification | injected failure at every write boundary | correct classification; zero partial state after rollback | fault injection at every execute/query/commit boundary ⇒ rollback with zero partial state; classification tests cover skip/absent/different + stale ledger | tests/test_persistence.cpp §5–§6 | DONE |
| REQ-010-006c | Engine never UPDATE/DELETE catalog_observations/catalog_sources; never silently replaces reviewed/approved rows; orbits unchanged | attempted NASA-row write; re-run over reviewed row | statement-level assertion: no UPDATE/DELETE on those tables; locked rows untouched (new draft + conflict report) | statement audit test: no DELETE/DDL/REPLACE, no catalog_observations/orbits access, catalog_sources SELECT-only, sole UPDATE = batch state; locked-row conflict test | tests/test_persistence.cpp §4, §6 | DONE |
| REQ-010-007a | Permanent offline tests mapped to verification-plan (offline subset: T-01…T-08, T-10, T-12, T-27 E1, T-30) + new fake-connection apply tests | — | all pass in Debug AND Release; DB-required cases NOT RUN | new suite 127/127 checks in BOTH configs (full suite 12/12 both); offline core subset already covered by the existing green K1007-007/008 suites; DB cases NOT RUN | tests/test_persistence.cpp; evidence/verification.md §2–§3 | DONE |
| REQ-010-007b | Existing tests not weakened; fake-connection verification distinguished from MariaDB integration | — | existing suites unchanged + green | all baseline tests green (12/12 both configs); fake-connection vs MariaDB distinction explicit in contract §7, plan header, final report §3 | evidence/verification.md §2 | DONE |
| REQ-010-008 | Clean Debug/Release builds, full offline CTest, diff/status audit, protected hashes, snapshot baselines preserved (101/215/218/99/2/213/21/1) | changed draft counts silently | exact commands/results recorded; baselines identical | clean from-scratch builds both configs; 12/12 CTest both; baselines identical; git diff --check exit 0; protected hashes unchanged | evidence/verification.md §1–§2, §6 | DONE |
| REQ-010-009 | Unexecuted disposable-DB acceptance plan (naming/isolation, credentials scope, backup, V001–V003 baseline, exact V004–V008 commands, introspection, FK/CHECK tests, rollback/fault injection, concurrency/idempotence, originals protection, teardown, expected evidence, thread-bound note, authorization list) | executing any of it | plan produced; nothing executed | plan produced with all required sections + authorization list + P1 follow-up; nothing executed | database-acceptance-plan.md | DONE |
| REQ-010-010 | Final audit: git diff --check, inventory, protected hashes, secret review, final report separating implemented/tested/authored-not-executed/NOT-RUN | — | report + STOP for owner approval | report written with the four-way separation; audit commands run (diff --check exit 0; hashes verified; secret review clean); STOP recorded | final-report.md; evidence/verification.md §6 | DONE |

## Decisions recorded

- D1: Progress-file location = `assignments/K1007-010/assignment-progress.md`
  (deliverable-list name), as noted above.
- D2: Migration files are authored as real `.sql` files under `migrations/`
  (the K1007-009 proposal's fenced blocks were documentation text; the
  K1007-010 assignment explicitly authorizes creating the files). DDL content
  is copied exactly from `migration-proposal.md` §2–§6 (header comments
  adapted to repo migration-file convention); they are NOT executed.
- D3: New production code lives in `src/persistence/` (DTOs/mapping/
  validation/identity + gated apply engine) plus one new CLI target; CMake
  changes are additive only. No existing source file is modified except
  additive CMake registration.

## Command log (actual)

All commands were run from the repository root; full transcripts live in
`evidence/preflight.md` (baseline) and `evidence/verification.md` (final
verification). Key commands of this session:

```
# Phase 1 (migration count test update)
cmake --build build/debug --target kepler_validation_orbit_rules -j4
cd build/debug && ctest -R kepler_validation_orbit_rules     → passed

# Phase 2/3 (new targets)
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH=/home/smithkt/.local/hisha-sdk/0.2.1-mariadb \
  -DMariaDBConnectorC_ROOT=/home/smithkt/.local/mariadb-connector-c/3.4.11 \
  -DKEPLER_ENABLE_LIVE_DB_TESTS=OFF -DKEPLER_ENABLE_SCHEMA_TESTS=OFF
cmake --build build/debug --target kepler_validation_persistence -j4
cd build/debug/tests && timeout --kill-after=5s 60s ./kepler_validation_persistence
→ 127 checks, 0 failures (after the finite_in hi_inclusive fix + fake
  rollback semantics fix)

# Phase 4 (clean from-scratch builds + full suites)
rm -rf build/debug build/release   # then reconfigure as above (Debug + Release)
cmake --build build/debug -j4    && (cd build/debug   && timeout --kill-after=5s 300s ctest --output-on-failure)
→ 12/12 passed, total 39.39 s
cmake --build build/release -j4 && (cd build/release && timeout --kill-after=5s 300s ctest --output-on-failure)
→ 12/12 passed, total 5.67 s

# Tool golden preview + negative gate (Debug and Release trees)
cd build/debug/src && timeout --kill-after=5s 120s ./kepler1007-orbit-apply \
  --snapshot ../tests/pscomppars-k1007-004.csv \
  --metadata ../../../assignments/K1007-004/evidence/pscomppars-k1007-004.meta
→ 213 solutions / 1704 provenance / 22 warnings / 101 eligibility (99+2);
  manifest_hash ef2c9f63…0d3bf; batch_hash bbf4fdda…9e4a; exit 0
./kepler1007-orbit-apply … --apply            (no --approved-batch)
→ exit 6, refusal before any database access

# Final audit
git diff --check                                → exit 0
sha256sum migrations/V001…V003 + snapshot gz   → unchanged vs preflight
```

No command in this log opened a database connection or executed SQL.
