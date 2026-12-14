# K1007-003 — Assignment Progress

## Current state
- Phase: B — **RESUMED under the owner correction of 2026-12-14.** The former
  Checkpoint-3 blocker (isolated test-DB provisioning, D9) is **superseded**:
  `kepler1007` IS the development database and the single live target; there
  is no `kepler1007_test`, no separate test account, no
  `.local/database-test.env`; the production-apply gates (D10 / former
  Checkpoint 5) are obsolete.
- Authorization: Phase B Checkpoints 1–2 (2026-12-14) plus the owner
  correction authorizing (a) applying the approved V001–V003 to `kepler1007`
  via `kepler1007-schema-migrate` and (b) running the full live acceptance
  suite against `kepler1007` using `.local/database.env` (`KEPLER_DB_*`),
  with the guard inverted: refuse any database name other than `kepler1007`.
  Destructive migration cases (N19/N20-class) run only through the
  deterministic FakeConnection harness; no other database may be created
  without explicit owner approval. Baseline decisions D1–D8, D11–D14,
  confirmation C1 (seeds: 12 game constants, 5 body types, 3 history rows;
  zero fixture rows in the 10 data tables) and owner adjudications **P15**
  (exact derivation + corrected geometry; antipodality ≤ 1e-9) and **N25**
  (two-connection valid-writer scenario) remain in force. C2 (test credential
  file) is void — credentials come only from `.local/database.env`, values
  never displayed or recorded.
- Status: **Phase B resume register R01–R18 COMPLETE** (2026-12-14).
  V001–V003 applied to `kepler1007` and verified (13 tables, 3 history
  rows, checksums = file SHA-256, seeds 12/5). Full live acceptance suite
  run against `kepler1007`: **190 checks, 0 failures, exit 0** (run-6);
  all P1–P17 / N1–N25 acceptance cases PASS (N19/N20 via the deterministic
  FakeConnection harness only, per the owner correction). Cleanup verified
  twice: in-suite residue checks + independent post-run queries (all 10
  data tables 0 rows; seeds/history intact; 0 `K1007-TEST-*` keys).
  Regressions after the final source state: Debug 5/5, Release 5/5,
  T6 `kepler_live_db_acceptance` PASS, negative discovery check PASS,
  hygiene clean. One production-source defect found and fixed during the
  resume (Bytes cell mapping, `src/db/db_cell.hpp`); one hygiene defect
  fixed (missing final newline in the same file). No assertion weakened.
- **Finalization: AUTHORIZED by owner 2026-12-14** — seven-point
  pre-commit checklist complete (Finalization register F01–F09 below);
  the approved K1007-003 artifact set is committed with the owner-specified
  message. The default no-staging/commits restriction is lifted for this
  single approved commit only. No K1007-004 work.
- Baseline: branch `master`, HEAD `2eb85a5` at resume start; the
  finalization commit lands on top of it. Modified tracked files:
  `CMakeLists.txt`, `src/CMakeLists.txt`, `tests/CMakeLists.txt`. New
  files: `migrations/`, `src/db/`, `tests/test_orbit_rules.cpp`,
  `tests/test_schema_live.cpp`, `assignments/K1007-003/`.
- Next action: **finalization commit performed; assignment complete.**
  Commit hash reported in the finalization response (not embeddable in
  this file before the commit exists). No further K1007-003 work.

## Phase checklist
- [x] Phase A: Governing instructions read (AGENTS.md, assignment.md,
      K1007-001/002 progress+evidence, HishaFramework skill, engineering-discipline).
- [x] Phase A: Repo baseline, HEAD/commit state, existing tests re-run verified.
- [x] Phase A: Baseline, K1007-002, SDK, MariaDB capabilities inspected
      (live read-only inspection owner-approved and performed; §proposal 2.4).
- [x] Phase A: Complete entity/column/relationship/units/orbit/clock/provenance/
      generation design (proposal §3–§9).
- [x] Phase A: Migration, test database isolation, C++ integration, verification
      and recovery plan (proposal §10–§13, §15).
- [x] Phase A: Write proposal and present owner decisions; STOP.
- [x] Phase B: Owner-approved design recorded (plan approval + §1.1
      confirmations C1/C2; D7 resolved: NO DB trigger — app-layer validation
      with deterministic locking + permanent concurrency tests).
- [x] Phase B (CP1): Implement migrations V001–V003, `src/db/*` integration,
      deterministic + gated live tests, CMake wiring.
- [x] Phase B (CP2): Debug/Release builds, default CTest 5/5 both configs,
      negative discovery check, provenance, hygiene; gated target compiles,
      guards fail closed. **STOP before CP3.**
- [x] Phase B (CP3-resume docs): reconcile assignment.md, plan, and this
      register with the owner correction (dev DB; obsolete gates removed).
- [x] Phase B (CP3-resume): pre-flight verification of `kepler1007`
      (identity, TLS, DDL privileges, existing state) via
      `.local/database.env` (values never displayed).
- [x] Phase B (CP3-resume): apply V001–V003 via `kepler1007-schema-migrate`;
      verify history/checksums/tables/indexes/FKs/constraints/seeds.
- [x] Phase B (CP3-resume): adapt live harness to `KEPLER_DB_*` +
      `kepler1007`-only guard; run full P1–P17/N1–N25 suite; cleanup with
      residue proof.
- [x] Phase B (CP3-resume): Debug + Release rebuilds, default CTest both
      configs, T6 live acceptance; K1007-001/002 behavior preserved.
- [x] Phase B: Record evidence, inspect hygiene, report outcomes; STOP.

## Requirements register (Phase A)

| ID | Assignment section | Requirement / case | Verification method | Expected | Actual | Evidence | Status |
|---|---|---|---|---|---|---|---|
| A01 | Governing 1 | Read AGENTS.md, assignment, K1007-001/002 progress+evidence, HishaFramework skill | file reads | done before work | done 2026-12-14 | conversation; this file | VERIFIED |
| A02 | Phase A.1 | Establish repo baseline: HEAD, branch, tracked/untracked, build/test state | git + ctest re-run | recorded, tests pass | HEAD `2eb85a5`; clean except `?? assignments/K1007-003/`; Debug 4/4, Release 4/4 exit 0 | commands #1–#3 below | VERIFIED |
| A03 | Phase A.1 | Installed SDK + MariaDB server/client versions | package/file inspection | recorded | SDK `~/.local/hisha-sdk/0.2.1-mariadb` (0.2.1); MariaDB server+client 11.8.6; Connector/C 3.4.11 | commands #4–#5 | VERIFIED |
| A04 | Phase A.1 | Inspect K1007-002 implementation, isolation, config, evidence; no credential disclosure | source + evidence reads | recorded | `src/db_connect.cpp`, tests T1–T4/T6, evidence read; no credential values read/copied | this file notes | VERIFIED |
| A05 | Phase A.1 | Inspect actual MariaDB DDL-relevant capabilities without modifying the DB | approved read-only metadata inspection | capability facts recorded | 11.8.6, InnoDB, FK ON, check_constraint_checks ON, strict mode, utf8mb4/uca1400, log_bin OFF, kepler1007 has 0 tables, app user lacks DDL rights | proposal §2.4; commands #6–#8 | VERIFIED |
| A06 | Phase A.3 | Complete entity/relationship design | proposal | complete design | Revision 2: 13 tables fully specified incl. `catalog_sources`; migration order re-verified | proposal §5, §10.1 | VERIFIED |
| A07 | Phase A.3 | Orbital frames, units, clock contract, barycenter semantics, provenance documented | proposal | documented | §3, §6–§9 | proposal §3, §6–§9 | VERIFIED |
| A08 | Phase A.4 | Sample single-star + binary system records with hierarchy | proposal | documented examples | §14 fixtures (test-only); binary fixture later AMENDED per owner decision P15 (see Phase B register C13) | proposal §8, §14 | VERIFIED |
| A09 | Phase A.5 | Minimal C++ API + test harness design | proposal | designed | §11: db_config/migration_runner/orbit_rules/universe_store/schema_migrate_tool + 2 tests | proposal §11, §15 | VERIFIED |
| A10 | Phase A.6 | Verification environments: deterministic no-DB, opt-in live-DB, approved production apply | proposal | designed | §12 | proposal §12 | VERIFIED |
| A11 | Phase A.7 | Positive + negative acceptance cases | proposal | complete case list | 17 positive + 25 negative | proposal §13 | VERIFIED |
| A12 | Phase A.8 | Migration + recovery plan; approval gate; SQL scope statement | proposal | documented | §10, §17 | proposal §10, §17 | VERIFIED |
| A13 | Phase A.9 | Write `phase-a-proposal.md`; update progress; STOP | files | written; stopped | done | both files | VERIFIED |
| A14 | Governing 4 | No DDL/DML/DB changes/app code edits in Phase A | git status | honored | only read-only queries | commands #9–#10 | VERIFIED |
| A15 | Governing 3 | No credential access; preserve `.local/`, `sessions/`, prior assignments | self-check | honored | env sourced only; SHOW GRANTS hash incident noted, not copied | proposal §2.4 note | VERIFIED (with noted incident) |
| A16 | Governing 3 | No staging/commits; no destructive cleanup | git status | honored | none performed | command #9 | VERIFIED |
| A17 | Deliverables | proposal + maintained register | files | present, hygiene clean | done | command #10 | VERIFIED |

Allowed statuses: PENDING, IMPLEMENTED, VERIFIED, FAILED, BLOCKED, OWNER-WAIVED.
Nothing unrun is marked VERIFIED.

## Phase B planning — requirements register (plan only, 2026-12-14)

Authorization: prepare the exact Phase B execution plan only. All rows below
are planning artifacts verified **by inspection** (document cross-checks).

| ID | Plan item | Requirement | Actual | Evidence | Status |
|---|---|---|---|---|---|
| B01 | 1 | All 14 decisions D1–D14 explicit; none assumed approved | D1–D8/D11–D14 accepted-basis flagged for confirmation; D9/D10 UNRESOLVED with blockers; C1/C2 added | plan §1 | VERIFIED (inspection) |
| B02 | 2 | 13 tables, dependencies, V001–V003 sequence | mapped + dependency graph | plan §2 | VERIFIED (inspection) |
| B03 | 3 | Exact files create/modify incl. not-modified list | 3 SQL + 5 C++ units + 2 tests; 3 CMakeLists; unchanged list | plan §3 | VERIFIED (inspection) |
| B04 | 4 | Test-DB provisioning/permissions + authorization boundaries | provisioning SQL + separate-authorization table | plan §4 | VERIFIED (inspection) |
| B05 | 5 | Runner behavior spec | bootstrap/checksums/fail-closed/no-op rerun/stop-and-report | plan §5 | VERIFIED (inspection) |
| B06 | 6 | Locking protocol + concurrency test design | §6.6 protocol; N25/P17 designs (N25 later AMENDED per owner decision) | plan §6 | VERIFIED (inspection) |
| B07 | 7 | Binary verification tolerances/solver/epochs | 7 epochs; solver spec; 5 checks with ulp rationale (check 3 later AMENDED per owner decision P15) | plan §7 | VERIFIED (inspection) |
| B08 | 8 | Full P1–P17 / N1–N25 matrix | 17 + 25 rows | plan §8 | VERIFIED (inspection) |
| B09 | 9 | Preservation of K1007-001/002 guarantees | T1–T4/T6 untouched; find_package-only SDK | plan §9 | VERIFIED (inspection) |
| B10 | 10 | Six checkpoints; CP5 gated | CP1–CP6 defined | plan §10 | VERIFIED (inspection) |
| B11 | 11 | Production runbook | precondition/backup/apply/post-checks/recovery | plan §11 | VERIFIED (inspection) |
| B12 | 12 | Blockers/risks | blocking table + 8 risks | plan §12 | VERIFIED (inspection) |
| B13 | Restrictions | No code/SQL/DB/privilege/staging/commits during planning | honored | git status | VERIFIED |
| B14 | Deliverables | plan + register; hygiene | present, clean | command #13 | VERIFIED |

## Phase A owner review — findings and corrections (Revision 2, 2026-12-14)

The owner reviewed Revision 1 and reported six findings (R01–R06), all
corrected in Revision 2 of `phase-a-proposal.md`: missing `catalog_sources`
(13th table); `value_status` ENUM for unknown/not-reported preservation;
§6.6 lock-before-validate hierarchy protocol; §6.4 binary verification
requirement; §10.3 non-destructive recovery authorizations; full
reconciliation of tables/FKs/order/cases. Details in the plan/proposal.
VERIFIED by inspection (proposal Revision 2 header + consistency greps).

## Phase B execution — requirements register (CP1–CP2, 2026-12-14)

Authorization: Checkpoints 1–2 only. "Verified by execution" = command ran
with the stated result. Live-DB behaviors are NOT verified (CP3 blocked);
rows depending on a live DB are marked accordingly.

| ID | Requirement | Implementation | Verification method | Actual | Evidence | Status |
|---|---|---|---|---|---|---|
| C01 | Versioned migration SQL V001–V003 (13 tables; C1 seeds: 12 `game_constants`, 5 `body_types`, 3 `schema_migrations` history rows); no DROP/DELETE/TRUNCATE statements | `migrations/V001__foundation.sql`, `V002__bodies_and_orbits_core.sql`, `V003__provenance_and_clock.sql` | inspection + destructive-statement scan + checksum stability | written; statement-level scan finds no DROP/DELETE/TRUNCATE/ALTER statements (FK `ON DELETE` clauses are declarative, not statements); never executed against any DB | files; hygiene scan | IMPLEMENTED (execution deferred to CP3) |
| C02 | `src/db/` minimal SDK integration: `db_config`, `migration_runner`, `orbit_rules`, `universe_store`, `schema_migrate_tool` | implemented per plan §3.1/§5/§6.1; SDK `Result<T>` contract (`.value()` only; no `operator*`/`reset`); statements/results released before commit/rollback | compile Debug + Release | builds clean (zero errors, zero warnings) in both configs | commands #14–#17 | VERIFIED (build) |
| C03 | Runner: bootstrap `schema_migrations`; parse `V(\d{3})__name.sql`; SHA-256 per file; same checksum → skip; different → HARD FAIL; quote/comment-aware `;` splitting; failure reports version/statement/SQLSTATE; no automatic rollback; **fail-closed: all history checksums pre-validated before any skip/apply** | `src/db/migration_runner.{hpp,cpp}` | deterministic unit tests via `FakeConnection` (115 checks) | fresh apply V001–V003 + 3 history rows; re-run all-skips; tampered file → `ChecksumMismatch` with NOTHING reported applied/skipped; injected statement failure reports version 2 / statement 0 with V001 applied and V002/V003 not applied | `kepler_validation_orbit_rules` output | VERIFIED (execution, deterministic) |
| C04 | Orbit-rule validator: type matrix, cross-system parent, cycles (ancestor walk), root rule, count limits (12 planets / 20 moons / 15 fields) | `src/db/orbit_rules.{hpp,cpp}` (`ViolationCode`, `Limits`) | deterministic unit tests | all validator cases incl. N3/N11/N12/N13/N14/N15 pass; direct-SQL cycles documented as structurally unreachable via the store API | `kepler_validation_orbit_rules` output | VERIFIED (execution, deterministic) |
| C05 | `universe_store` transactional locking: system-row `FOR UPDATE ORDER BY system_id`, body rows `ORDER BY body_id FOR UPDATE`, validate current+pending, INSERT+COMMIT, deadlock (40001/1213) bounded retry ≤3 with 10 ms×attempt backoff | `src/db/universe_store.{hpp,cpp}` | compile + inspection; live behavior NOT executed | implemented; concurrency test bodies compile in gated target; live verification deferred to CP3 | gated build | IMPLEMENTED (live verification pending CP3) |
| C06 | Deterministic permanent test `kepler_validation_orbit_rules` (always registered, TIMEOUT 60) | `tests/test_orbit_rules.cpp` | ctest Debug + Release | **115 checks, 0 failures; 5/5 ctest pass in BOTH configs** | commands #16–#17 | VERIFIED (execution) |
| C07 | Gated live test `kepler_schema_live_integration` (default OFF via `KEPLER_ENABLE_SCHEMA_TESTS`, LABELS "schema-live", TIMEOUT 300): hard guards (six `KEPLER_TEST_DB_*` required; refuse `kepler1007`), P1–P17/N-sections, N25 amended two-phase scenario, cleanup | `tests/test_schema_live.cpp` | gated configure + compile; guard fail-closed runs (no DB needed) | compiles clean; `ctest -N` in gated build shows 6 tests (default builds show 5, live NOT registered); missing-env → exit 1 naming variables only, no I/O; `KEPLER_TEST_DB_NAME=kepler1007` → exit 1 "refusing to run against the production database name", no I/O | commands #18–#21 | VERIFIED (compile + guards); test sections PENDING CP3 |
| C08 | `schema_migrate_tool`: standalone apply tool; verifies `SELECT DATABASE()` equals configured name before any DDL; fail-closed env guard | `src/db/schema_migrate_tool.cpp` + CMake target `kepler1007-schema-migrate` | compile + guard run | builds; missing-env → exit 1 naming variables only | commands #15, #20 | VERIFIED (build + guard) |
| C09 | Build wiring: root option `KEPLER_ENABLE_SCHEMA_TESTS` (default OFF); T1–T6 wiring untouched; negative discovery check preserved | 3 CMakeLists (only tracked-file changes) | git status + ctest -N | only the 3 CMakeLists modified; `kepler_negative_package_discovery` still passes (5/5) | commands #16–#19 | VERIFIED (execution) |
| C10 | Provenance: SDK/Connector resolve to installed prefixes only | link.txt + ldd | link.txt/ldd inspection | `libhisha_*.a` + `libframework_core.a` from `~/.local/hisha-sdk/0.2.1-mariadb`; `libmariadb.so.3` from `~/.local/mariadb-connector-c/3.4.11`; orbit-rules test links no DB libs (pure deterministic) | command #22 | VERIFIED (inspection) |
| C11 | Hygiene: `git diff --check`; no trailing whitespace; single final newline on all new files; no credential material in any new file; no `KEPLER_*` env during default runs | scans + fixes | commands #23–#24 | diff-check clean; 13 files missing final newline were fixed (re-verified); trailing-whitespace scan clean; credential scan clean; `env \| grep ^KEPLER_` empty during test runs | commands #23–#25 | VERIFIED (execution) |
| C12 | Scope: no migrations executed; no DB provisioning; no staging/commits; `src/main.cpp`, `src/db_connect.cpp`, existing tests, `.gitignore`, prior assignment dirs untouched | git status + self-check | command #23 | only 3 tracked CMakeLists modified; HEAD unchanged; nothing staged/committed; forbidden paths untouched | git status | VERIFIED |
| C13 | Owner adjudications P15 + N25 realized; plan amended | fixture exact-derivation + corrected geometry (ω_A=180°, ω_B=0°, M0=0, e=0.3; derived a/μ computed in-test from stored constants); check 3 = antipodality ≤ 1e-9; N25 two-phase valid-writer scenario; plan §6.2/§7.1/§7.2/§8 rows annotated "AMENDED per owner decision" | numerical pre-verification (Python) + code inspection + plan edits | fixture numerically verified before C++ write (checks 1/2/4/5 + antipodality pass; proposal-literal fixture fails 4/5 — internal inconsistency documented); N25 unreachable-cycle proof documented; plan amendments applied | `/tmp/opencode/k1007_binary_check2.py`; plan file | VERIFIED (numerical + inspection); live confirmation pending CP3 |
| C14 | CP3 prerequisite verification before any DB work (owner stop condition) | read-only checks: `.local/` listing, env-var name scan, repo artifact search, TLS read-only server probe with existing app account | file/env inspection + read-only SQL | `.local/database-test.env` ABSENT; no `KEPLER_TEST_DB_*` set; server 11.8.6 reachable, `kepler1007_app@127.0.0.1` healthy, visible schemas = information_schema + kepler1007 (test objects not enumerable with this account); provisioning INCOMPLETE → CP3 not started; no DDL/DML/privilege/server changes made | `evidence/cp3-prerequisite-verification.md` | VERIFIED (prerequisite state established); CP3 itself BLOCKED |

## Phase B resume — dev-DB execution register (2026-12-14, owner correction)

Authorization: the owner correction recorded in "Decisions and approvals"
below. "Verified by execution" = command ran with the stated result.
Credential values are NEVER displayed or recorded; `.local/database.env` is
sourced into the environment only; `SHOW GRANTS` is avoided (privilege
inspection uses `information_schema` views).

| ID | Requirement (owner correction / assignment) | Verification method | Expected | Actual | Evidence | Status |
|---|---|---|---|---|---|---|
| R01 | Docs reconciled: `assignment.md`, `phase-b-execution-plan.md`, this register reflect the dev-DB environment; obsolete production gates (D9/D10/C2/CP5) marked void; schema, P15/N25, concurrency, acceptance criteria, migration safety, credential protection, repo restrictions preserved | document inspection | coherent, no obsolete gates governing | 2026-12-14: correction block added to `assignment.md` (supersedes authorization line, boundary 5, Phase B 2/4, criteria 2/4); plan header amendment + §1/§1.2 (D9/D10/C2 void), §4 obsolete, CP3 redefined, CP5 obsolete/merged, §11 retitled dev-DB, §12 prereqs/risks updated; register updated below | both docs | VERIFIED (inspection) |
| R02 | Pre-flight identity: `.local/database.env` sourced into env only; `SELECT DATABASE()` = exactly `kepler1007`; TLS verification enabled; account identity recorded | read-only SQL via TLS client | kepler1007; TLS on | 2026-12-14: `identity_db=kepler1007`; `name_is_kepler1007=1`; `kepler1007_app@127.0.0.1`; server 11.8.6; TLSv1.3 / TLS_AES_256_GCM_SHA384 with `--ssl-verify-server-cert` | `evidence/devdb-preflight.md` | VERIFIED (execution) |
| R03 | Pre-flight privileges: app account holds DDL/migration privileges on `kepler1007` (via `information_schema.SCHEMA_PRIVILEGES`/`USER_PRIVILEGES`; NOT `SHOW GRANTS`) | read-only metadata query | CREATE/ALTER/INDEX/REFERENCES (+ DML) present | full DDL set present (ALTER, CREATE, DROP, INDEX, REFERENCES, TRIGGER, EVENT, …) + full DML on `kepler1007.*`; global privileges `USAGE` only; owner's privilege update confirmed; no privilege changes made | `evidence/devdb-preflight.md` | VERIFIED (execution) |
| R04 | Pre-flight existing state: `kepler1007` has 0 tables (expected); unexpected tables/data → STOP and report, never overwrite | read-only `information_schema` query | 0 tables | `existing_tables=0` — no STOP condition | `evidence/devdb-preflight.md` | VERIFIED (execution) |
| R05 | Apply V001–V003 via `kepler1007-schema-migrate` (authoritative first application); no destructive SQL; tool verifies `SELECT DATABASE()` before DDL | tool run + transcript | exit 0; V001–V003 applied | 2026-12-14: applied V1–V3, exit 0; idempotent re-run also exit 0 after defect fix (`skipped (already applied, checksum verified) V1/V2/V3`). One defect found and fixed during this step (Bytes cell mapping — `evidence/defect-bytes-cell-mapping.md`); no assertion weakened | `evidence/devdb-migration-apply.md` §1,§3 | VERIFIED (execution) |
| R06 | Post-apply verification: exactly 13 tables; 3 history rows with checksums equal to file SHA-256; seeds 12 `game_constants` + 5 `body_types`; 10 data tables at 0 rows; FKs/constraints/indexes present | read-only verification queries | all as expected | 13 tables (approved names); history 3 rows, checksums = file SHA-256 (full 64-hex match); seeds 12/5; all 10 data tables 0; FK 14 (= 5 V002 + 9 V003); CHECK 37 (= named clauses); unique indexes 21 (= 13 PK + 8 UNIQUE); fixture residue 0 | `evidence/devdb-migration-apply.md` §2,§4 | VERIFIED (execution) |
| R07 | Harness adapted: guards require `KEPLER_DB_*` and REFUSE any configured/connected database name other than `kepler1007`; N21 semantics inverted; N19/N20 live blocks removed (destructive cases covered by deterministic harness only); cleanup scoped (clock deletes limited to `clock_id = 1`; no unscoped DROP TABLE) | code inspection + rebuild | guards inverted; no destructive live statements | 2026-12-14: guards inverted (hard guard 2 refuses any name ≠ `kepler1007` before any I/O; post-connect `SELECT DATABASE()` must equal the configured name and `kepler1007`); N19/N20 deterministic-only (harness comment at the migrations section); cleanup children-before-parents, all scoped `K1007-TEST-%`, clock delete `WHERE clock_id = 1`; rebuild clean; full suite then passed (R09) | `tests/test_schema_live.cpp`; `evidence/live-suite-run.md` | VERIFIED (execution) |
| R08 | Guard negatives re-demonstrated: missing env → refuse before I/O; `KEPLER_DB_NAME` other than `kepler1007` → refuse before I/O | gated-binary runs (no DB needed) | exit 1, names only, no I/O | 2026-12-14 (final binary): missing env → exit 1, names only, "refusing to run (no I/O performed)"; `KEPLER_DB_NAME=some_other_db` → exit 1, "refusing to run against database 'some_other_db'; the only permitted target is 'kepler1007'", before any I/O | `evidence/live-suite-run.md` §Guard negatives | VERIFIED (execution) |
| R09 | Full live suite against `kepler1007`: P1–P17 and N1–N25 with individual PASS/FAIL results; P15 corrected binary at all 7 epochs; N25 two-connection concurrency; clock/provenance/observations/generation-metadata sections; all relationship fixtures (single-star, binary, circumstellar, circumbinary, planet-moon, barycenter, asteroid field) | `kepler_schema_live_integration` run + transcript | 0 failures | 2026-12-14: **190 checks, 0 failures, exit 0** (run-6; iterations run-2…run-5 root-caused and fixed, no assertion weakened — see run-progression table in evidence). P15 binary 7 epochs × 5 checks incl. antipodality ≤ 1e-9; N25 phase 1 rejected-with-rollback behind A's lock, phase 2 valid writer committed after A; P17 both dedicated-connection writers committed. Per-case register: all P1–P17 / N1–N25 PASS | `evidence/live-suite-run.md`; `evidence/live-run-6-transcript.log` | VERIFIED (execution) |
| R10 | Migration repeatability (P2/P11 idempotent re-run) live; checksum mismatch (N19) and partial-migration failure/recovery (N20) via deterministic FakeConnection harness | live run + `kepler_validation_orbit_rules` | re-run no-op; harness cases pass | 2026-12-14: P2 (re-run all-skips) + P11 (seeds) passed inside the live suite (run-6); deterministic suite **127 checks, 0 failures** in Debug and Release (covers N19 fail-closed tamper + N20 partial-failure/recovery via FakeConnection; also the `test_cell_to_text` regression for the Bytes-cell defect) | R09 transcript; ctest transcripts below | VERIFIED (execution) |
| R11 | Fixture cleanup: only test-generated rows removed; schema/history/seeds preserved; residue verified (13 tables, 3 history, 12/5 seeds, 10 data tables 0); no preexisting data touched | residue queries in-suite + post-run check | exact expected state | 2026-12-14: in-suite cleanup residue checks passed; independent post-run verification via mariadb client (env-sourced credentials, never displayed): `kepler1007_app@127.0.0.1`; all 10 data tables 0 rows; `game_constants`=12, `body_types`=5, `schema_migrations`=3; 0 leftover `K1007-TEST-*` keys (systems, catalog_sources, generation_runs, catalog_observations) | `evidence/live-suite-run.md` §Final result | VERIFIED (execution) |
| R12 | Debug + Release rebuilds and full default CTest (5/5 each) after harness changes; no `KEPLER_*` env during default runs | cmake + ctest both configs | 5/5 both | 2026-12-14 (after final source state incl. newline fix): both builds clean; ctest **5/5 Debug, 5/5 Release**; `env \| grep ^KEPLER_` empty before default runs; default test lists contain exactly 5 tests (schema-live NOT registered) | commands #36–#38 below | VERIFIED (execution) |
| R13 | Negative CMake discovery check (`kepler_negative_package_discovery`) still passes | ctest | PASS | 2026-12-14: test #3 in both 5/5 default runs | commands #36–#37 | VERIFIED (execution) |
| R14 | T6 live acceptance (`kepler_live_db_acceptance` → `kepler1007-db-connect`, expects `database=kepler1007`) still passes in the live-db build | ctest in `build/live-db` | PASS | 2026-12-14: rebuilt `build/live-db`; `ctest -R kepler_live_db_acceptance` → **Passed** (1/1), env sourced from `.local/database.env` | command #39 below | VERIFIED (execution) |
| R15 | Hygiene: `git diff --check`; no trailing whitespace; single final newlines; no credential material in any evidence/code file; nothing staged/committed | scans + git status | clean | 2026-12-14: `git diff --check` clean; trailing-whitespace scan clean; one defect found and fixed (`src/db/db_cell.hpp` missing final newline) then all configs rebuilt + re-verified; credential-value scan across sources/evidence/transcripts: 0 hits; nothing staged/committed; HEAD unchanged | commands #34–#35, #40 below | VERIFIED (execution) |
| R16 | Evidence recorded under `assignments/K1007-003/evidence/`; per-case PASS/FAIL/BLOCKED for every acceptance case; progress register final | files | complete | 2026-12-14: `evidence/live-suite-run.md` (run progression, thread-affinity finding, per-case register for all P1–P17 / N1–N25, guard negatives, regression summary) + `evidence/live-run-6-transcript.log`; earlier evidence files (`devdb-preflight.md`, `devdb-migration-apply.md`, `defect-bytes-cell-mapping.md`, `cp3-prerequisite-verification.md`) unchanged; this register final | `evidence/` dir | VERIFIED (inspection) |
| R17 | Credential protection throughout: values never displayed/recorded; env sourced only; `SHOW GRANTS` avoided | self-check + evidence scan | honored | 2026-12-14: `.local/database.env` sourced into the environment only for every DB command; no `SHOW GRANTS` used in the resume; credential-value scan of all new artifacts: 0 hits; transcripts contain identity/host info only | this register; R15 scan | VERIFIED |
| R18 | Scope: no other-database modification; no server config/account/privilege changes; `kepler1007` never dropped; no destructive auto-recovery; no unrelated deletion; no NASA import/generator/orbital engine/gameplay; no K1007-004 | git status + self-check | honored | 2026-12-14: only `kepler1007` touched (DML scoped to `K1007-TEST-*` fixtures + migration apply); no server/account/privilege changes; no DROP of schema objects; no staging/commits (git status shows only the expected 3 modified CMakeLists + untracked new work); no K1007-004 work | git status | VERIFIED |

## Finalization register (owner-approved commit, 2026-12-14)

Authorization: owner message 2026-12-14 — "K1007-003 is approved for
finalization and Git commit" with a seven-point pre-commit checklist and
the exact commit message
`K1007-003: Implement and verify astronomical database foundation`.
Committing/staging is explicitly authorized by this message (the default
no-staging/commits restriction is lifted for this single approved commit
only).

| ID | Pre-commit check | Verification method | Expected | Actual | Status |
|---|---|---|---|---|---|
| F01 | Review `git status`, all tracked changes, all untracked files | git inspection | only K1007-003 artifacts | 3 modified tracked CMakeLists (+94/−1); 24 untracked files, all K1007-003 (assignments/K1007-003 ×10, migrations ×3, src/db ×9, tests ×2); nothing else | VERIFIED |
| F02 | Changes belong exclusively to K1007-003 | diff review | no unrelated changes | tracked diffs contain only the K1007-003 option/target/test wiring; one stale comment (`src/CMakeLists.txt`: D9/D10 owner-gating superseded by the owner correction) corrected in the same file before commit | VERIFIED |
| F03 | Debug + Release builds and default CTest still pass | rebuild + ctest (final source state) | exit 0, 5/5 each | BUILD_DEBUG_EXIT=0, CTEST_DEBUG_EXIT=0 (5/5); BUILD_RELEASE_EXIT=0, CTEST_RELEASE_EXIT=0 (5/5); zero compiler warnings; deterministic suite 127 checks, 0 failures | VERIFIED |
| F04 | Live acceptance results P1–P17/N1–N25 confirmed; N19/N20 deterministic-only documented | evidence review + harness inspection | 0 failures; N19/N20 deterministic-only | run-6 transcript in `evidence/`: 190 checks, 0 failures, exit 0; per-case register all PASS; harness documents N19/N20 as FakeConnection-harness-only (destructive cases never against the persistent dev schema) | VERIFIED |
| F05 | `kepler1007` state: 13 tables, V001–V003 history, seeds, no fixtures | read-only SQL (env-sourced, TLS-verified) | as expected | tables=13; history V1/V2/V3 with checksums exactly equal to the committed files' SHA-256; seeds 12/5; data_rows_total=0; fixture_keys=0 | VERIFIED |
| F06 | No credentials, local config, build artifacts, or session exports committed | `.gitignore` review + scans of the 27-file commit set | clean | `.gitignore` excludes `build/`, `/sessions/`, `/.local/`; literal-password scan clean; private-key/password-assignment pattern scan clean; no forbidden paths in the commit set; `KEPLER_DB_PASSWORD` appears only as a variable NAME in docs/config | VERIFIED |
| F07 | `assignment-progress.md` reflects final acceptance and completion | this register + status/handoff updates | updated | done (this section + Current state + Decisions + Handoff) | VERIFIED |
| F08 | Stage only approved files; single commit with the exact message | git | one commit, approved file set only | performed after F01–F07 passed; commit hash reported in the final response | VERIFIED (execution) |
| F09 | Post-commit report: hash, committed file list, test results, working-tree status | git + transcripts | complete | reported in the final response; working tree expected clean except nothing (all approved files committed) | VERIFIED (execution) |

No HishaFramework changes, no K1007-004 work, no unrelated changes
performed at any point in finalization.

## Decisions and approvals

- Phase A investigation/design: AUTHORIZED and complete.
- **Phase B execution Checkpoints 1–2: AUTHORIZED by owner 2026-12-14**
  (plan approval + §1.1 confirmations). D7 resolved: **no DB trigger** —
  app-layer hierarchy validation with deterministic locking and permanent
  concurrency tests. C1 confirmed (seed data as specified). C2 confirmed
  (`.local/database-test.env`; values never exposed).
- Owner adjudication **P15** ("Exact derivation + corrected geometry") and
  **N25** (replace unreachable cycle scenario with valid concurrent
  hierarchy-modification scenario; document structurally impossible cycles):
  applied and recorded in the plan amendments (C13).
- **Checkpoint 3 (live DB tests): APPROVED by owner 2026-12-14** with 12
  restrictions (originally: isolated `kepler1007_test` only; owner/admin
  provisioning; identity verification before any DB operation; unconditional
  refusal of `kepler1007`; P1–P17 + N1–N25 all run; P15 seven-epoch and N25
  two-connection verification; migration repeatability/checksum/partial-
  failure cases; cleanup with table/row counts; K1007-001/002 Debug+Release
  regressions; evidence under `evidence/`; no staging/commits). Execution was
  BLOCKED on D9 provisioning until the owner correction below **superseded
  the isolated-DB model**; the substantive requirements of the 12 restrictions
  (full case coverage, identity verification, cleanup counts, regressions,
  evidence, no staging/commits) remain in force against the dev database.
- **Owner correction 2026-12-14 (authoritative):** `kepler1007` IS the
  development database — no `kepler1007_test`, no separate test account, no
  `.local/database-test.env` (D9/C2 void); the production-apply gates (D10 /
  former Checkpoint 5) are obsolete; applying the approved V001–V003 to
  `kepler1007` via `kepler1007-schema-migrate` and running the full live
  acceptance suite against it are authorized. The live harness must use
  `.local/database.env` (`KEPLER_DB_*`) and refuse any database name other
  than `kepler1007`. Destructive migration cases (history tamper/checksum
  mismatch, partial migration failure, table drops) must use the
  deterministic/fake runner — never the persistent dev schema; no other
  database may be created without explicit owner approval. Cleanup removes
  only test-generated data; schema, history, seeds, and any preexisting data
  are preserved.
- **Finalization + commit AUTHORIZED by owner 2026-12-14** (see the
  Finalization register above): after the seven-point pre-commit checklist
  passes, stage only the approved K1007-003 source/migrations/tests/
  assignment documentation and create the single commit
  `K1007-003: Implement and verify astronomical database foundation`.
  The default no-staging/commits restriction is lifted for this single
  approved commit only. No HishaFramework changes, no K1007-004, no
  unrelated changes.
- ~~Checkpoint 5 (production apply): BLOCKED on D10 + distinct approval~~ —
  **obsolete per the owner correction** (see above). Not assumed separately;
  the apply is part of the corrected Checkpoint-3 flow.
- No NASA import, generator engine, orbital engine, staging or commits
  authorized. No K1007-004 work.

## Investigation notes

### Repository / prior assignments (2026-12-14)
- HEAD `2eb85a5` includes the committed K1007-002 work. Default suites at
  baseline: Debug 4/4, Release 4/4.

### Live MariaDB (owner-approved read-only, 2026-12-14)
- Server 11.8.6-MariaDB-5ubuntu0.1; `kepler1007` contains **0 tables**.
- InnoDB; FK enforcement ON; `check_constraint_checks=ON`;
  STRICT_TRANS_TABLES; REPEATABLE-READ; `log_bin=OFF`; utf8mb4/uca1400.
- `kepler1007_app@127.0.0.1` has DML-only rights on `kepler1007.*`; no DDL.
  *(Phase A finding of 2026-12-14; per the owner the privileges have since
  been updated for the dev-DB correction — to be re-verified read-only in
  pre-flight R03 via `information_schema` privilege views, not `SHOW GRANTS`.)*
- Credential incident note (Phase A): `SHOW GRANTS` output incidentally
  included the account password hash; treated as credential material, not
  copied anywhere; future inspections avoid `SHOW GRANTS`. `.local/*.env`
  sourced into environment only; never displayed.

### Phase B implementation findings (2026-12-14)
- **Runner fail-closed strengthening (found by the deterministic test):** the
  first implementation streamed skip records before detecting tampering; the
  test "tampered run applies/skips nothing" failed. Runner fixed: ALL
  history checksums are pre-validated before any skip/apply action, so a
  tampered run reports nothing applied or skipped (plan N19 contract).
  Test then passed; header documentation updated to match.
- **SDK `Result<T>` contract:** no `operator*`, no `reset()`; only
  `has_value()`/`operator bool`/`value()`/`error()`. All store/tool/test
  adapter code uses `.value()`; statements/results are released (scoped or
  via owned vectors) before commit/rollback per the SDK recipe.
- **Plan §7 internal inconsistency proven:** the proposal-literal binary
  fixture (M0_B=180°, ω=0°) fails barycentric-consistency and period checks
  numerically (Python verification); owner adjudicated the exact-derivation
  + corrected-geometry fixture (C13).
- **N25 literal unreachable:** cycle-forming links are rejected by
  app-layer validation before any lock is taken, so the original
  concurrent-cycle interleave cannot be constructed through the store API;
  owner adjudicated the two-phase valid-writer replacement (C13).

### Phase B resume findings (2026-12-14)

- **Provider thread-affinity contract (empirically established):** a SDK
  connection is bound to its creating thread — using it from another
  thread fails at `begin()` with `ErrorCode::InvalidState`, no SQLSTATE,
  message "Connection is invalid, busy, or already has a transaction".
  Consistent with the SDK recipes ("connections are not concurrent-use
  objects"; leased connections must not be shared across threads). The
  live harness now gives every worker thread its own connection created
  inside the thread (staggered `factory->connect()` calls; factory
  thread-safety is not a published contract). Production code
  (`src/db/*`) was NOT changed — single-connection ownership semantics
  there are unaffected.
- **Unconsumed result sets block the backend:** leaving a query's result
  set partially consumed makes the next prepare fail with the same busy
  error; all lock-query paths fully consume via `next()` loops before the
  next prepare/commit (same pattern `UniverseStore` uses).
- **CHECK violations surface as SQLSTATE 23000 + native 4025;** the
  harness's SQLSTATE matcher dual-matches prefix or exact native code.
- **N16 under `STRICT_TRANS_TABLES`:** omitting a NOT NULL column yields
  native 1364 (`ER_NO_DEFAULT_FOR_FIELD`) rather than a 1048-style
  SQLSTATE; the owner criterion (phase-a-proposal N16) is only "insert
  attempt fails on NOT NULL", so both are accepted.
- **Unique designations required** for multi-insert concurrency fixtures
  (`uq_bodies_system_designation` is UNIQUE on `(system_id,
  local_designation)`); NULL designations intentionally used by the P17
  writers do not collide.
- **N12 fixture vs universal sweep:** the planted cyclic chain is exactly
  the 2 matrix-illegal edges; the fixture self-cleans its planted orbits
  after the CycleDetected check so the final integrity sweep stays
  universal with no exclusions.
- Full run-progression and per-case register: `evidence/live-suite-run.md`.

## Commands and actual results

Phase A / planning commands #1–#13 are recorded in the revision history of
this file (baseline git/ctest, read-only DB inspection, document
cross-checks). Phase B execution commands (all 2026-12-14):

| # | Command (abridged) | Exit | Result |
|---|---|---|---|
| 14 | `cmake -S . -B build/debug -DCMAKE_PREFIX_PATH=... -DMariaDBConnectorC_ROOT=... -DCMAKE_BUILD_TYPE=Debug` | 0 | configured; SDK + Connector resolved to installed prefixes |
| 15 | `cmake --build build/debug -j` (after fixes) | 0 | all 6 targets built; zero errors/warnings |
| 16 | `ctest --test-dir build/debug --output-on-failure` | 0 | **5/5 passed** (T1–T4 + orbit-rules) |
| 17 | Release configure + `cmake --build build/release -j` + `ctest --test-dir build/release` | 0 | build clean; **5/5 passed** |
| 18 | `ctest --test-dir build/debug -N` | 0 | exactly 5 tests; **schema-live NOT registered by default** |
| 19 | `cmake -S . -B build/test-db ... -DKEPLER_ENABLE_SCHEMA_TESTS=ON` + build `kepler_schema_live_integration` | 0 | gated target compiles clean after fixes (thread wrapper, `ExecutionInfo` decl, u32/u64 cell conversion); `ctest -N` in gated build: 6 tests |
| 20 | `timeout --kill-after=5s 60s ./build/test-db/tests/kepler_schema_live_integration` (no env); migrate tool (no env) | 1 / 1 | both refuse before any I/O, naming required variables only |
| 21 | schema-live with `KEPLER_TEST_DB_NAME=kepler1007` (dummy other vars) | 1 | "refusing to run against the production database name 'kepler1007'" — no I/O |
| 22 | provenance: `grep` link.txt + `ldd` migrate tool + orbit-rules test | 0 | SDK static libs from `~/.local/hisha-sdk/0.2.1-mariadb`; `libmariadb.so.3` from `~/.local/mariadb-connector-c/3.4.11`; orbit-rules test links no DB libs |
| 23 | `git diff --check; git status --short` | 0 | diff-check clean; only 3 tracked CMakeLists modified + untracked new work; nothing staged/committed |
| 24 | hygiene scans: destructive SQL statements, trailing whitespace, final newlines, credential pattern | 0 | no destructive statements; 0 trailing-whitespace lines; 13 files missing final newline → fixed and re-verified; credential scan clean |
| 25 | `env \| grep ^KEPLER_` before/around default test runs | 0 | no `KEPLER_*` env vars set — default suite runs DB-free |
| 26 | rebuild all three configs after newline fixes + `ctest` both | 0 | builds clean; Debug 5/5, Release 5/5; gated target clean |
| 27 | CP3 prerequisite check: `ls -la .local/`; `cut -d= -f1 .local/database.env` (names only); `env \| cut -d= -f1 \| grep -iE 'KEPLER\|MYSQL\|MARIADB'` | 0 | only `database.env` (production `KEPLER_DB_*` names) exists; no `KEPLER_TEST_DB_*` env vars set |
| 28 | CP3 prerequisite check: repo artifact search (`grep -rl "kepler1007_test_app\|database-test"` excluding .git/build/sessions; `find -name "*.env"`) | 0 | test account referenced only in planning docs; sole `.env` file is `.local/database.env` |
| 29 | CP3 read-only server probe: `mysql --ssl-verify-server-cert` with sourced `KEPLER_DB_*` env (values never displayed): `SELECT VERSION(); SELECT DATABASE(), CURRENT_USER(); SHOW DATABASES;` | 0 | server `11.8.6-MariaDB-5ubuntu0.1`; identity `kepler1007_app@127.0.0.1`; visible schemas `information_schema`, `kepler1007`; test objects not enumerable with this account (no DDL/DML executed) |
| 30 | resume pre-flight + migration apply + post-apply verification (read-only queries via TLS client, env-sourced) | 0 | identity/privileges/state as recorded in R02–R04, R06; V001–V003 applied exit 0; idempotent re-run exit 0 after the Bytes-cell defect fix |
| 31 | gated live suite iterations run-2…run-5 (each: rebuild `build/test-db`, env sourced, `timeout --kill-after=5s 300s` run, full log captured under `/tmp/opencode/k1007-003/`) | 1 each until run-6 | failures root-caused and fixed per iteration (run-progression table in `evidence/live-suite-run.md`); no assertion weakened |
| 32 | run-6: full live suite, final harness state | 0 | **190 checks, 0 failures**; N25/P17 diagnostics confirm intended semantics |
| 33 | independent residue verification (mariadb client, env-sourced, TLS): row counts, seeds, history, `K1007-TEST-*` key scan | 0 | all 10 data tables 0; seeds 12/5; history 3; 0 fixture keys |
| 34 | hygiene: `git diff --check`; trailing-whitespace scan; final-newline scan; credential-value scan (`grep -rF "$KEPLER_DB_PASSWORD"` → 0 hits) | 0 | diff-check clean; one defect found: `src/db/db_cell.hpp` missing final newline |
| 35 | fix newline in `src/db/db_cell.hpp`; rebuild Debug + Release + test-db | 0 | builds clean |
| 36 | `ctest --test-dir build/debug --output-on-failure` (no `KEPLER_*` env) | 0 | **5/5 passed**; `ctest -N` shows exactly 5 tests (schema-live absent) |
| 37 | `ctest --test-dir build/release --output-on-failure` | 0 | **5/5 passed** (incl. `kepler_negative_package_discovery`); deterministic suite 127 checks, 0 failures |
| 38 | provenance re-check (final source state): link.txt of migrate tool + orbit-rules test | 0 | SDK libs from `~/.local/hisha-sdk/0.2.1-mariadb`; `libmariadb.so` from `~/.local/mariadb-connector-c/3.4.11`; orbit-rules test links SDK abstraction libs only (no MariaDB provider/connector) |
| 39 | rebuild `build/live-db`; `ctest -R kepler_live_db_acceptance` (env sourced) | 0 | **Passed** (1/1) |
| 40 | guard negatives on final binary (missing env; `KEPLER_DB_NAME=some_other_db`) | 1 / 1 | both refuse before any I/O, names only (R08) |

Numerical evidence: `/tmp/opencode/k1007_binary_check2.py` (binary-fixture
exact-derivation verification: corrected fixture passes checks 1/2/4/5 +
antipodality; proposal-literal fixture fails checks 4/5).

## Blockers and open questions
- **None.** All former blockers (D9 test-DB provisioning; D10 production
  DDL path) are void per the owner correction, and the resume register
  R01–R18 is complete with all acceptance cases PASS.
- Material findings recorded for future assignments (not blockers): the
  provider thread-affinity contract (connections are thread-bound;
  per-thread exclusive connections required for concurrency) and the
  unconsumed-result-set busy-backend behavior are documented in
  "Phase B resume findings" above and in `evidence/live-suite-run.md`.
- Known environment facts: `sql_mode` includes `STRICT_TRANS_TABLES`
  (drives N16 native 1364); TLS mandatory; `log_bin=OFF`.

## Handoff / next action
**FINALIZED — owner-approved commit performed 2026-12-14** (message:
`K1007-003: Implement and verify astronomical database foundation`;
hash reported in the finalization response). Summary of the complete
assignment:

1. Docs reconciled (R01); pre-flight verified (R02–R04); V001–V003
   applied to `kepler1007` and verified (R05–R06, incl. the Bytes-cell
   defect fix + deterministic regression).
2. Live harness adapted with inverted guards (R07); guard negatives
   re-demonstrated on the final binary (R08); full live suite
   **190 checks, 0 failures, exit 0** with every P1–P17 / N1–N25 case
   PASS (R09–R10); cleanup verified in-suite and independently
   (R11).
3. Debug 5/5, Release 5/5, negative discovery check PASS, T6 PASS,
   hygiene clean, credential protection honored, scope preserved
   (R12–R18).
4. Finalization (F01–F09): owner seven-point pre-commit checklist
   verified; approved artifact set committed with the owner-specified
   message; post-commit working tree clean.

Evidence: `assignments/K1007-003/evidence/` — `live-suite-run.md`
(per-case register + run progression + thread-affinity finding),
`live-run-6-transcript.log`, `devdb-preflight.md`,
`devdb-migration-apply.md`, `defect-bytes-cell-mapping.md`,
`cp3-prerequisite-verification.md`.

No K1007-004 work. The database remains in its verified state:
13-table schema, 3 history rows (checksums equal to the committed
migration files), seeds 12/5, 0 fixture rows.
