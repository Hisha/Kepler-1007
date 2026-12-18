# K1007-011 — Assignment progress and requirements register

Assignment: `assignments/K1007-011/assignment.md` (owner-approved).
Authorization: repeatedly drop/recreate the **local development `kepler1007`
MariaDB database** only; no separate test database; no other schema/host.

Statuses: PENDING → IMPLEMENTED → VERIFIED (also FAILED / BLOCKED /
OWNER-WAIVED). IMPLEMENTED is not VERIFIED. Only the owner may waive.

## 1. Requirements register

| ID | Assignment § | Requirement / independently verifiable case | Verification method | Expected | Actual | Evidence | Status |
|---|---|---|---|---|---|---|---|
| R001 | REQ-011-001 | Record branch/HEAD/status incl. tracked and untracked | git status/log at preflight | recorded | 616b770 master; 3 tracked mods + 22 untracked paths recorded | evidence/preflight.md | VERIFIED |
| R002 | REQ-011-001 | Record V001–V008 files + sha256 checksums | sha256sum | 8 files; V001 `1fd74db2…`, V004 `ca63e515…`, V008 `3c2f86a6…` match K1007-010 pins | recorded | evidence/preflight.md | VERIFIED |
| R003 | REQ-011-001 | Record importer + pinned snapshot location/hash | file inspection | importer `kepler1007-catalog`; cache csv `0ce2537e…` (15,296,268 B); retained gz `6a049dd7…` (1,085,150 B) | recorded | evidence/preflight.md | VERIFIED |
| R004 | REQ-011-001 | Record MariaDB connection identity + exact selected DB; no secrets | env names + read-only SQL | `kepler1007_app@127.0.0.1`, db `kepler1007`, server 11.8.6; no password anywhere | recorded | evidence/preflight.md | VERIFIED |
| R005 | REQ-011-001 | Record SDK/toolchain | inspection | HishaFramework 0.2.1-mariadb @ `~/.local/hisha-sdk/0.2.1-mariadb`; CMake 4.2.3; GCC 15.2.0 | recorded | evidence/preflight.md | VERIFIED |
| R006 | REQ-011-001 | Record existing relevant tests | tests/CMakeLists.txt | 12 offline CTest + gated live/schema tests | recorded | evidence/preflight.md | VERIFIED |
| R007 | REQ-011-001 | Record K1007-010 acceptance-plan requirements | read plan | §1–§14 incl. test_schema_live P1 follow-up | recorded | evidence/preflight.md | VERIFIED |
| R008 | REQ-011-001 | Positively identify target as LOCAL dev `kepler1007` before destructive commands | config + SELECT DATABASE() | name guard `kepler1007`; host 127.0.0.1; rebuild script enforces both | enforced in scripts/rebuild-dev-db.sh | evidence/preflight.md; rebuild runs | VERIFIED |
| R009 | REQ-011-001 | Validate source inputs + executable rebuild steps available | inspection + tool --help | pinned snapshot, meta, tools buildable | recorded | evidence/preflight.md | VERIFIED |
| R010 | REQ-011-001 | Preserve all existing tracked/untracked work | git status compare | no unrelated change | preflight inventory fully preserved (3 pre-existing tracked mods untouched, all untracked files present); only authorized additions; no production source changed | evidence/verification.md §3.1 | VERIFIED |
| R011 | REQ-011-002 | One documented repeatable rebuild command/script (no ad hoc SQL) | scripts/rebuild-dev-db.sh + rebuild-contract.md | single entry point | implemented | rebuild-contract.md | VERIFIED |
| R012 | REQ-011-002 | Rebuild verifies target identity + required inputs | script behavior | refuses wrong DB name/host; verifies snapshot pins | negative test + run logs | evidence/rebuild-run-1.md | VERIFIED |
| R013 | REQ-011-002 | Drop/recreate ONLY `kepler1007` | script SQL | no other DB touched | verified via SHOW DATABASES + run log | evidence/rebuild-run-1.md | VERIFIED |
| R014 | REQ-011-002 | Apply V001–V008 in order via real runner with checksums | kepler1007-schema-migrate | 8 applied; history checksums match files | run log + schema_migrations dump | evidence/rebuild-run-1.md | VERIFIED |
| R015 | REQ-011-002 | Initialize catalog from pinned LOCAL snapshot via supported importer | kepler1007-catalog import --import | 101 systems / 316 bodies / 7,679 observations; no network | run log | evidence/rebuild-run-1.md | VERIFIED |
| R016 | REQ-011-002 | Authorized deterministic orbital draft/persistence pipeline to milestone | kepler1007-orbit-apply preview→apply | 213 drafts persisted; batch committed | run log | evidence/rebuild-run-1.md | VERIFIED |
| R017 | REQ-011-002 | Verify resulting counts, schema versions, integrity, source identity | SQL verification stage | golden counts exact | run log | evidence/rebuild-run-1.md | VERIFIED |
| R018 | REQ-011-002 | Nonzero exit + useful diagnostic on any stage failure | injected failure | exit != 0 with stage diagnostic | negative run | evidence/database-acceptance.md | VERIFIED |
| R019 | REQ-011-002 | No old-DB backup needed; no fresh download; never claim success from leftover rows | script design + runs | cache restored from retained gz when absent; import refuses populated DB | demonstrated | evidence/rebuild-run-1.md | VERIFIED |
| R020 | §0 | Pre-LIVE policy incorporated into AGENTS.md (small focused edit, link to evidence) | AGENTS.md diff | policy + link present; other instructions preserved | git diff AGENTS.md: exactly +13 lines (Pre-LIVE data policy + evidence link), 0 deletions; all other instructions byte-identical | evidence/verification.md §4 | VERIFIED |
| R021 | REQ-011-003 | V001–V008 applied on rebuilt DB by actual runner | schema-migrate tool | exit 0; 8 history rows | run log | evidence/rebuild-run-1.md | VERIFIED |
| R022 | REQ-011-003 | Verify tables, columns, FKs, CHECKs, unique indexes, enums, history, ordering | information_schema capture | 19 tables (register expectation corrected 18→19 at capture; matches rebuild-contract.md); V004–V008 objects present with expected constraints | 19 tables; 55 CHECKs; 27 FKs with delete rules (fk_oep_obs RESTRICT); 5 business unique keys; enums incl. reference_frame 'n/a' | evidence/database-acceptance.md §A.1; evidence/constraints-run.log | VERIFIED |
| R023 | REQ-011-003 | Negative: invalid FK reference | real DB insert | rejected (FK error) | run | evidence/database-acceptance.md | VERIFIED |
| R024 | REQ-011-003 | Negative: invalid enum value (selected_rung / reference_frame / lifecycle) | real DB insert | rejected | run | evidence/database-acceptance.md | VERIFIED |
| R025 | REQ-011-003 | Negative: invalid element value (CHECK ranges, P3 shape, mu shape) | real DB insert | rejected | run | evidence/database-acceptance.md | VERIFIED |
| R026 | REQ-011-003 | Negative: duplicate business keys (uq_sol_run_subject, uq_batch_hash, uq_elig_run_hostname, uq_entry_batch_target, uq_warn_solution_code) | real DB insert | rejected 1062 | run | evidence/database-acceptance.md | VERIFIED |
| R027 | REQ-011-003 | Negative: sky-frame restriction ck_oep_sky_i | real DB insert | rejected | run | evidence/database-acceptance.md | VERIFIED |
| R028 | REQ-011-003 | Negative: JSON validity ck_oep_inputs_json / ck_warn_diag_json | real DB insert | rejected | run | evidence/database-acceptance.md | VERIFIED |
| R029 | REQ-011-003 | Negative mutations run in transactions/isolated rebuilds; cleanup verified | row counts before/after | zero residue | run | evidence/database-acceptance.md | VERIFIED |
| R030 | REQ-011-004 | 101 selected systems + 215 observed planets from pinned snapshot | SQL counts | 101 systems; 215 planet bodies (316 bodies incl. 101 stars) | counts | evidence/rebuild-run-1.md | VERIFIED |
| R031 | REQ-011-004 | 99 eligible / 2 excluded systems | SQL count on catalog_eligibility | 99 eligible, 2 excluded | counts | evidence/rebuild-run-1.md | VERIFIED |
| R032 | REQ-011-004 | Orbital completion baseline: 213 drafts PERSISTED (not merely in-memory) | SQL count orbit_solutions | 213 rows lifecycle='draft' | counts | evidence/rebuild-run-1.md | VERIFIED |
| R033 | REQ-011-004 | Per-element provenance + warnings confirmed by observed results (1,704 / 22 offline expectation, not forced) | SQL counts | recorded observed values; no test weakened | counts | evidence/rebuild-run-1.md | VERIFIED |
| R034 | REQ-011-004 | Original NASA observations + provenance retained; no new bodies/moons/asteroids generated | SQL counts vs K1007-004 baseline | 7,679 observations; 316 bodies; asteroid_field_properties 0 | counts | evidence/rebuild-run-1.md | VERIFIED |
| R035 | REQ-011-004 | If schema cannot store drafts without new bodies, document dependency (expected: N/A — orbit_solutions is independent of celestial_bodies) | schema inspection | documented | documented | evidence/rebuild-run-1.md | VERIFIED |
| R036 | REQ-011-005 | Real HishaFramework-backed persistence exercised (not fake) | orbit-apply --apply over SDK connection | committed via real MariaDB | run log | evidence/database-acceptance.md | VERIFIED |
| R037 | REQ-011-005 | Default preview/validate opens NO write connection | preview run (no DB env) | exit 0, no connection | run log | evidence/database-acceptance.md | VERIFIED |
| R038 | REQ-011-005 | Explicit apply authorization enforced before any connection | --apply without/with wrong --approved-batch | refused, zero writes | run log | evidence/database-acceptance.md | VERIFIED |
| R039 | REQ-011-005 | Transactional insert/reconciliation on real DB | apply run | one transaction; recovery classification | run log | evidence/database-acceptance.md | VERIFIED |
| R040 | REQ-011-005 | Stable deterministic identity across runs | manifest_hash/batch_hash + canonical_hash compare | identical | manifest ef2c9f63… + batch bbf4fdda… reproduced identically across rebuild runs #1–#3, F2 recovery apply, and persistence re-apply; per-solution canonical_hash byte-identical in comparison dumps | evidence/database-acceptance.md §B; evidence/rebuild-run-1.md; evidence/rebuild-run-2.md §3–§4 | VERIFIED |
| R041 | REQ-011-005 | Idempotent re-run | second apply | written=0, skipped=2040, zero new rows | run log | evidence/database-acceptance.md | VERIFIED |
| R042 | REQ-011-005 | Snapshot/config/version drift refused | tampered metadata copy (different catalog_version); truncated snapshot | fail-closed, zero writes | run log | evidence/database-acceptance.md | VERIFIED |
| R043 | REQ-011-005 | Conflict with approved/manual rows | manually alter a draft row (canonical_hash + lifecycle='reviewed'), re-apply | conflict, row locked byte-identical, rollback | run log | evidence/database-acceptance.md | VERIFIED |
| R044 | REQ-011-005 | Controlled activation behavior: apply never writes orbits/celestial_bodies | statement whitelist + orbits count | orbits stays 0; lifecycle stays draft | counts + audit | evidence/database-acceptance.md | VERIFIED |
| R045 | REQ-011-005 | Original NASA observation records never overwritten | counts/checksum of catalog_observations before/after apply | unchanged | checksum compare | evidence/database-acceptance.md | VERIFIED |
| R046 | REQ-011-005 | Thread-bound connections: each worker constructs its own connection | concurrency test design | no cross-thread connection use | documented + run | evidence/database-acceptance.md | VERIFIED |
| R047 | REQ-011-005 | Real SDK adapter present (K1007-010 provided it; verify) | code inspection | SdkCatalogConnection + MariaDB provider used by apply tool | inspected; per-worker connection ownership documented (§D.3) | evidence/preflight.md; evidence/database-acceptance.md §D.3 | VERIFIED |
| R048 | REQ-011-006 | Partial write failure on real DB → rollback, zero partial state | fault-injection run (deterministic hook) | exit 6; 0 rows in all target tables | run log | evidence/database-acceptance.md | VERIFIED |
| R049 | REQ-011-006 | Interrupted/retried batch: interrupted apply followed by clean re-run | fault run then normal apply | recovery to committed; exact counts | run log | evidence/database-acceptance.md | VERIFIED |
| R050 | REQ-011-006 | Catalog importer interrupted import → rollback → retry | KEPLER_CATALOG_IMPORT_FAULT_AFTER | zero rows after abort; clean re-import | run log | evidence/database-acceptance.md | VERIFIED |
| R051 | REQ-011-006 | Duplicate-key race / concurrent conflicting writers | two concurrent apply processes | one committed; other skipped or failed with zero partial state | run log | evidence/database-acceptance.md | VERIFIED |
| R052 | REQ-011-006 | FK/CHECK rejection at real DB (also R023–R028) | direct SQL | rejected with SQLSTATE | run | evidence/database-acceptance.md | VERIFIED |
| R053 | REQ-011-006 | Assert actual row counts/content after failures (not just messages) | SQL counts after each negative | asserted | run | evidence/database-acceptance.md | VERIFIED |
| R054 | REQ-011-006 | Document transaction boundaries + MariaDB DDL atomicity limitation | evidence doc | documented (DDL implicit commit; DML transactional) | documented | evidence/database-acceptance.md | VERIFIED |
| R055 | REQ-011-006 | Clean rebuild always recovers known-good state | rebuild runs 1+2 | golden state both | runs #1, #2, #3 (plus fault-suite recovery applies) all ended fully golden: every count exact, byte-identical scientific content (dump sha256 f5c78ccc…80ed0) | evidence/rebuild-run-1.md; evidence/rebuild-run-2.md; evidence/faults-run.log | VERIFIED |
| R056 | REQ-011-006 | Tests never corrupt retained source inputs | hash compare after tests | gz/csv/migrations hashes unchanged | post-test audit: retained .gz 6a049dd7… and cache csv 0ce2537e… byte-identical; V001–V004/V006–V008 unchanged; meta hash recorded (a3e0657e…) | evidence/verification.md §5–§6 | VERIFIED |
| R057 | REQ-011-007 | test_schema_live.cpp recognizes V001–V008 (P1 3→8) without weakening V001–V003 | file edit + live run | additive update; all sections pass | run | evidence/database-acceptance.md | VERIFIED |
| R058 | REQ-011-007 | Permanent regression coverage for migration ordering + clean reconstruction | rebuild script + offline ordering test retained | permanent artifacts | offline kepler_validation_orbit_rules (8 migration pins + ordering semantics, pre-existing in HEAD) + gated live P1/P2 ordering + rebuild script/contract retained | rebuild-contract.md; tests/test_orbit_rules.cpp; evidence/gated-testdb-ctest.log | VERIFIED |
| R059 | REQ-011-007 | Real-DB integration suite run explicitly/safely; skipped DB test never labeled PASS | ctest runs with logs | executed, exit 0 | run log | evidence/database-acceptance.md | VERIFIED |
| R060 | REQ-011-007 | Retain existing offline K1007-007/008/010 acceptance tests | full offline CTest | all pass unchanged | 12/12 pass in Debug (39.13s) and Release (5.51s); includes kepler_snapshot_generation_acceptance (K1007-008), kepler_orbit_preview_acceptance (K1007-010), kepler_validation_* suites — identical test list in both configs, no test removed/modified | evidence/ctest-debug.log; evidence/ctest-release.log | VERIFIED |
| R061 | REQ-011-008 | ≥2 clean rebuilds from empty kepler1007 via documented process | rebuild runs 1+2 | two independent runs | run #2 (recovery path) + run #3 (normal path): both exit 0, all golden counts exact; run #1 also retained | evidence/rebuild-run-1.md, evidence/rebuild-run-2.md §1–§3, evidence/rebuild-run-2.log, evidence/rebuild-run-3.log | VERIFIED |
| R062 | REQ-011-008 | Compare schema versions, catalog identity, counts, solution identities, provenance, warnings, deterministic hashes | comparison dump | equal | byte-identical dumps (sha256 f5c78ccc…80ed0, 2,074,139 B) across post-fault golden state, run #2, run #3; all 15 sections equal; run-1 equal at identity/count level | evidence/rebuild-run-2.md §4; evidence/comparison-dump-run2.txt, evidence/comparison-dump-run3.txt | VERIFIED |
| R063 | REQ-011-008 | Exclude surrogate IDs/timestamps from scientific comparison | dump design | auto_increment ids + created_at excluded | all surrogate AUTO_INCREMENT ids and wall-clock timestamps excluded (joins via natural keys); observed_at + pipeline content hashes included; documented in dump script header | tests/live-db-comparison-dump.sh; evidence/rebuild-run-2.md §4 | VERIFIED |
| R064 | REQ-011-008 | Network/manual step recovery path demonstrated or BLOCKED | cache restore from retained gz | automated restore demonstrated | demonstrated live in run #2: cache CSV moved aside → script restored from retained .gz with hash verification, no network; restored file byte-identical to backup | evidence/rebuild-run-2.md §2; evidence/rebuild-run-2.log | VERIFIED |
| R065 | REQ-011-008 | Elapsed time + logs captured | run timings | recorded | run #2: real 9.908s (script 10s); run #3: real 10.241s (script 10s); verbatim logs retained with sha256 | evidence/rebuild-run-2.md §1; evidence/rebuild-run-2.log; evidence/rebuild-run-3.log | VERIFIED |
| R066 | REQ-011-009 | Debug + Release builds | cmake+ctest | both exit 0 | cmake --build build/debug exit 0; cmake --build build/release exit 0 (current sources, -j nproc); ctest Debug 12/12 exit 0 (39.13s), Release 12/12 exit 0 (5.51s) | evidence/build-debug.log; evidence/build-release.log; evidence/ctest-debug.log; evidence/ctest-release.log | VERIFIED |
| R067 | REQ-011-009 | Offline CTest full suite | ctest | all pass | 12/12 both configs (negative host failure, positive SDK integration, negative package discovery, negative DB configuration, 6 validation suites, server negative startup, 2 acceptance suites) | evidence/ctest-debug.log; evidence/ctest-release.log | VERIFIED |
| R068 | REQ-011-009 | Authorized live MariaDB integration tests with commands/exit codes | ctest -R schema-live + live acceptance | executed, exit 0 | run log | evidence/database-acceptance.md | VERIFIED |
| R069 | REQ-011-009 | Full git diff/status incl. untracked; git diff --check; scope audit | git commands | clean check; only authorized files changed | git diff --check clean; status = preflight inventory + authorized additions only; nothing staged/committed; HEAD unchanged | evidence/verification.md §3 | VERIFIED |
| R070 | REQ-011-009 | Protected NASA snapshot hash unchanged | sha256sum | 6a049dd7… / 0ce2537e… unchanged | both identical at audit (gz + cache csv); meta hash recorded for future comparison | evidence/verification.md §5 | VERIFIED |
| R071 | REQ-011-009 | Prior scientific semantics unchanged (V001–V003 files, generation/preview behavior) | hashes + tests | unchanged | V001–V003 byte-identical to preflight (V004/V006–V008 too; V005 = documented fix); offline acceptance/validation suites + gated live suites reproduce K1007-010 scientific expectations exactly | evidence/verification.md §6 | VERIFIED |
| R072 | REQ-011-009 | No modifications outside named DB; nothing staged/committed | git + SHOW DATABASES | only kepler1007 touched | SHOW DATABASES: only kepler1007 (+information_schema); all scripts pin target and refuse others; app account scoped to kepler1007.*; git diff --cached empty; HEAD 616b7709 | evidence/verification.md §3.3, §7 | VERIFIED |
| R073 | REQ-011-009 | Document deviations from K1007-009/010 + all new/changed source files | report | documented | final-report.md §5 + verification.md §9: V005 fix, test_schema_live 3→8, engine-rollback observation, harness defect; full source inventory; no production src changes | final-report.md; evidence/verification.md §9 | VERIFIED |
| R074 | REQ-011-010 | Final owner report: rebuild contents, tests passed/failed/blocked, two-rebuild equivalence, recreability, drafts-vs-solutions-vs-orbits distinction, gaps, next milestone, STOP | final-report.md | complete + "STOP — AWAITING OWNER REVIEW" | written: §1 rebuild contents, §2 test results (failed items root-caused, none blocked/outstanding), §3 byte-identical two-rebuild equivalence + recreability, §4 drafts/stored/orbits distinction, §5–§7 deviations + audit + gaps, §8 next milestone, ends "STOP — AWAITING OWNER REVIEW" | final-report.md | VERIFIED |
| D01 | §4 | Deliverable evidence/preflight.md | file | present | written | — | VERIFIED |
| D02 | §4 | Deliverable rebuild-contract.md | file | present | written (stages, pins, V005 deviation footnote, recovery path) | — | VERIFIED |
| D03 | §4 | Deliverables evidence/rebuild-run-1.md, rebuild-run-2.md | files | present | both written; run-2 also covers run #3 + deterministic comparison (byte-identical dumps) | evidence/rebuild-run-1.md; evidence/rebuild-run-2.md | VERIFIED |
| D04 | §4 | Deliverable evidence/database-acceptance.md | file | present | written (sections A–F: constraints 33/33, persistence 22/22, faults 54/54, gated suites, deviations) | — | VERIFIED |
| D05 | §4 | Deliverable evidence/verification.md | file | present | written (builds/CTest, git scope audit, protected hashes, DB scope, assignment.md check, source inventory) | — | VERIFIED |
| D06 | §4 | Deliverable final-report.md | file | present | written (assignment root; §1–§9; ends "STOP — AWAITING OWNER REVIEW") | — | VERIFIED |
| D07 | §4 | assignment.md unchanged | sha256 | unchanged | audit: no write ops ever performed on it; mtime 06:58:44 predates first assignment artifact (07:23); audit hash ed3377c8… recorded (no preflight baseline existed — honest gap noted) | evidence/verification.md §8 | VERIFIED |

## 2. Progress log (append-only)

- 2026-16-12 Phase 0 started. Read assignment, AGENTS.md, skills, K1007-010
  final report + database-acceptance-plan, migrations V001–V008, tool
  sources (schema_migrate_tool, catalog_tool, apply_tool, apply_engine,
  migration_runner, db_config, db_connect, test_schema_live, tests/CMake).
  Environment: MariaDB 11.8.6 (Ubuntu) local 127.0.0.1:3306; credentials
  only via `.local/database.env` (git-ignored); app account
  `kepler1007_app@127.0.0.1` with full DDL+DML on `kepler1007.*` only
  (verified via information_schema.SCHEMA_PRIVILEGES, SHOW GRANTS avoided
  per K1007-003 incident note). Current DB state: V001–V003 applied,
  K1007-004 import present (101 systems, 316 bodies, 7,679 observations,
  316 body_provenance, 1 catalog_source; orbits=0, generation_runs=0).
  Pinned snapshot cache present (`build/catalog-cache/pscomppars-k1007-004.csv`,
  sha256 0ce2537e…, 15,296,268 B — matches preview.hpp pin and the retained
  artifact pin chain); retained gz `6a049dd7…` verified. SDK 0.2.1-mariadb;
  CMake 4.2.3; GCC 15.2.0. Build trees: debug/release (live/schema OFF),
  integration (Release, both ON), live-db (Release, LIVE ON), test-db
  (Debug, SCHEMA ON).
- Register created (rows above). Next: write evidence/preflight.md, then
  Phase 1 (AGENTS.md policy edit, rebuild script, rebuild-contract.md).
- 2026-16-12 Phase 0 COMPLETE: evidence/preflight.md written (repo state,
  8 migration checksum pins, importer + pinned snapshot chain, DB identity
  kepler1007_app@127.0.0.1 / db kepler1007 / MariaDB 11.8.6, privileges via
  information_schema only, SDK 0.2.1-mariadb, toolchain, test inventory and
  gating, stale test_schema_live assertions located at lines 460/467-476/
  490/511-515, K1007-010 plan requirements).
- 2026-16-12 Phase 1 COMPLETE:
  - AGENTS.md: added focused "Pre-LIVE data policy" section (assignment §0
    verbatim policy + link to assignments/K1007-011 evidence); all other
    instructions preserved.
  - tests/rebuild-dev-db.sh: single deterministic rebuild entry point
    (stages env → inputs → drop-create → migrate → import → preview →
    apply → verify; target identity guards; snapshot/gz recovery path;
    migration pins; batch-identity gate bbf4fdda…; golden hard checks +
    observed-not-forced provenance/warnings; MYSQL_PWD auth, no credentials
    printed). bash -n clean; made executable.
  - assignments/K1007-011/rebuild-contract.md: written (data sources,
    pins, 19-table schema map, stages, golden counts, seed/determinism,
    failure semantics, non-goals).
  Next: rebuild build/debug + build/release from current sources, script
  negative-guard test, then Phase 2 first clean rebuild.
- 2026-16-12 Phase 2 (first rebuild attempt) — V005 DEFECT FOUND AND FIXED:
  The rebuild script's first real execution (via an invalid sandbox negative
  test whose sed did not match the `export ` env prefix, so it ran against
  the real DB) applied V001–V004 then FAILED at V005 with MariaDB 11.8.6
  `ERROR 1901: Function or expression 'source_observation_id' cannot be used
  in the CHECK clause of ck_oep_observed`. Root cause isolated by minimal
  reproducible probes: MariaDB forbids a CHECK constraint referencing a
  column whose FK uses `ON DELETE SET NULL` (CASCADE/RESTRICT variants OK).
  The owner-approved K1007-009 design specified `fk_oep_obs ... SET NULL`
  together with the scientific CHECKs ck_oep_observed/ck_oep_generated, which
  must reference source_observation_id — mutually exclusive on this platform.
  Minimal fix (assignment §1 "minimal fixes required for that acceptance";
  V005 never applied anywhere): `fk_oep_obs` SET NULL → RESTRICT. All CHECKs
  and the FK preserved; protects original NASA observations from deletion.
  Verified no code hardcodes migration checksums (importer/migration runner
  compute them from file bytes via build_expected_migrations/sha256_file_hex).
  Revised V005 sha256 `0903efc4…36690` (old `8960b82c…4cb0`). Updated pins in
  tests/rebuild-dev-db.sh + rebuild-contract.md §4 (with deviation footnote);
  added addendum to evidence/preflight.md; K1007-010 evidence untouched
  (historical). DB left half-migrated (V001–V004); next rebuild drops/recreates.
  NOTE: the intended negative-guard test (wrong DB name) has NOT yet validly
  run — the sandbox env used `export ` lines the sed missed. Must redo with a
  correct sandbox env file before claiming R012.- 2026-16-12 Phase 2 (rebuild run #1) COMPLETE — exit 0 in 11s:
  - Valid negative-guard tests now done correctly (sandbox env with the
    `export ` prefix preserved): wrong KEPLER_DB_NAME → refusal at stage=env,
    exit 1, no DB connection; wrong KEPLER_DB_HOST (10.99.99.99) → refusal,
    exit 1. Real DB verified untouched (still half-migrated V001–V004 at the
    time). R012 now legitimately VERIFIED.
  - Batch-hash pin corrected: the checkpoint/plan carried a truncated
    51-char hash; authoritative full 64-char value from
    K1007-010/evidence/verification.md:97 reproduced byte-identically by a
    fresh preview. Pin in tests/rebuild-dev-db.sh updated with source note.
    (K1007-010/database-acceptance-plan.md:133 typo left untouched — prior
    assignment evidence is protected.)
  - Verify-stage bugs fixed before the successful run: `lifecycle` →
    `lifecycle_status` (V004 column); source-identity check corrected —
    catalog_sources has no ingest_batch column (it lives on
    catalog_observations, V003); added distinct-ingest_batch + value checks.
  - Rebuild run #1 (evidence/rebuild-run-1.md, log sha256
    c39386d0…aaa7c2): all 8 migrations applied checksum-verified; catalog
    imported from pinned local snapshot (101 systems / 316 bodies / 7,679
    observations, no network); preview manifest ef2c9f63…0d3bf + batch
    bbf4fdda…9e4a match approved identities; apply COMMITTED via real SDK
    connection (2,040 ledger entries, 0 skipped); all golden counts exact;
    provenance 1,704 and warnings 22 OBSERVED = K1007-010 offline
    expectations (no drift, not forced); orbits=0, asteroids=0; all 213
    solutions persisted as lifecycle_status='draft'.
  - Register rows marked VERIFIED: R008, R009, R011–R019, R021, R030–R035,
    D01, D02. Next: negative DB constraint tests (R022–R029), test_schema_live
    3→8 fix + gated live suite (R057/R059), persistence acceptance
    (R036–R055), rebuild run #2 + comparison (R061–R063), builds/CTest
    (R066/R067), verification.md + final-report.md.
- 2026-16-12 Constraint acceptance COMPLETE: tests/live-db-constraints.sh
  (new, retained) → 33/33 probes PASS, exit 0, 1.6s (evidence/
  constraints-run.log, sha256 92ac8cc4…eff6d3; byte-identical across two
  independent invocations). NOTE: an earlier session note said "31/31";
  the script's own summary and the retained log both say 33 — 33 is
  authoritative. Coverage: R022 structural capture (19 tables — register
  expectation corrected 18→19, matches rebuild-contract.md; 55 CHECKs;
  27 FKs with delete rules incl. revised fk_oep_obs RESTRICT; 5 business
  unique keys; enums incl. reference_frame 'n/a'), R023–R028 21 negative
  probes (FK/enum/CHECK/unique/JSON) all rejected inside rolled-back
  transactions + valid-mutation positive control, R029/R053 zero residue
  (counts + content digests byte-identical before/after).
- 2026-16-12 Persistence acceptance COMPLETE: tests/live-db-persistence.sh
  (new, retained) → 22/22 probes PASS, exit 0, 3.4s (evidence/
  persistence-run.log, sha256 708bfdb0…4ee4ea; byte-identical across two
  invocations). R037 preview zero DB access (incl. dead-port probe);
  R038 gate refusals before any DB access (exit 6); R042 drift refusals
  (truncated snapshot exit 3; tampered metadata → batch-identity drift
  exit 6); R041 idempotent re-apply written=0/skipped=2040 byte-identical;
  R043 manual-alteration conflict (exit 6, row locked byte-identical,
  never overwritten, golden row restored); R044 write-target whitelist
  audit (7 apply tables only; orbits/celestial_bodies untouched); R045
  NASA observation digests unchanged; final full-state comparison
  byte-identical (zero net state change).
- 2026-16-12 Gated suites re-executed with recorded commands (R057/R059/
  R068): build/live-db ctest (env sourced from .local/database.env) →
  13/13 PASS exit 0, 5.5s (evidence/gated-livedb-ctest.log;
  kepler_live_db_acceptance output in evidence/db-connect.out:
  database=kepler1007, tls_cipher_present=yes). build/test-db ctest →
  13/13 PASS exit 0, 41.3s (evidence/gated-testdb-ctest.log;
  kepler_schema_live_integration 2.2s). FIRST live-db attempt failed
  test #5 with "missing required environment variable(s)" — invocation
  error (env not sourced), NOT a regression; corrected and re-run green.
  Post-schema-live golden check: all counts identical to golden state
  (runs=1 batches=1 entries=2040 solutions=213 prov=1704 warn=22
  elig=101 obs=7679 systems=101 bodies=316 orbits=0 migr=8) — the suite
  cleanup left zero residue.
- 2026-16-12 Fault acceptance COMPLETE: tests/live-db-faults.sh → 54/54
  probes PASS, exit 0, 32.4s (evidence/faults-run.log, sha256
  cfaaf319…e12). F1/R050: importer fault-after-1-write → exit 1, zero
  residue across 6 catalog tables, clean retry golden. F2/R048-R049:
  MDL block (LOCK TABLES orbit_element_provenance WRITE blocks apply's
  first INSERT INTO orbit_solutions via fk_oep_solution FK-child lock;
  blocked statement captured from PROCESSLIST.INFO), apply self-terminates
  at 10s read_timeout (native=2013, exit 6), server rolls back on
  connection close, zero residue across all 7 apply tables, catalog
  intact; recovery apply commits 2040 entries, 14 golden counts exact.
  F3/R051: two concurrent applies → winner committed (2040), loser
  unique-key race exit 6 (native=1062 on generation_runs insert, 0
  entries written), single batch/run, golden state. Engine's explicit
  ROLLBACK failed in F2 ("Transaction is invalid or used from another
  thread" — SDK connection thread-affinity quirk); correctness preserved
  by server-side connection-close rollback (documented, acceptance doc
  §E.2).
- 2026-16-12 Test-harness defect found + fixed (acceptance doc §E.3):
  an earlier live-db-faults.sh wrapped the F1 fault injection in
  `set +e` … `set -e`, silently re-enabling errexit for the rest of the
  script; the script then died at F2's `wait "$APPLY_PID"` (apply exits 6
  by design). Root-caused with strace; fixed by removing the pair (status
  captured explicitly via FAULT_RC=$?). Retained script + 54/54 log are
  from the fixed version. Also fixed the stale F2 header comment (SIGKILL
  design → read-timeout self-termination) and replaced a command-
  substitution pipeline with bash substring expansion.
- 2026-16-12 evidence/database-acceptance.md WRITTEN (D04 VERIFIED;
  sections A–F). Register: 31 rows flipped VERIFIED (R022–R029,
  R036–R054 except R055/R056, R057–R059, R068) + content corrections
  (R022 18→19 tables, R040/R047/R058 evidence pointers, D04). Remaining
  PENDING: R010, R020, R055, R056, R060–R067, R069–R074, D03, D05, D06,
  D07. Next: rebuild run #2 + deterministic comparison (R061–R063),
  offline Debug/Release CTest (R060/R066/R067), scope audit →
  evidence/verification.md, final-report.md.
- 2026-16-12 Rebuild runs #2 + #3 COMPLETE (R061–R065 VERIFIED; D03
  evidence written): evidence/rebuild-run-2.md + verbatim logs
  (rebuild-run-2.log sha256 1ca7614f…b3370, rebuild-run-3.log sha256
  fb86c0b5…82cb14) + comparison dumps (comparison-dump-run2.txt /
  -run3.txt). Run #2: cache CSV moved aside → script restored it from the
  retained K1007-004 .gz with hash verification, NO network (recovery
  path demonstrated live, R064); restored file byte-identical to backup.
  Run #3: normal path. Both exit 0 (~10s each), all golden counts exact.
  Deterministic comparison via NEW retained tool
  tests/live-db-comparison-dump.sh: natural-key joins, surrogate
  AUTO_INCREMENT ids + wall-clock timestamps excluded (R063), observed_at
  + pipeline content hashes included. Dumps BYTE-IDENTICAL (sha256
  f5c78ccc…80ed0, 2,074,139 B) across post-fault golden state, run #2,
  run #3 — covers schema versions, catalog identity, counts, solution
  identities (canonical_hash), provenance 1704, warnings 22, ledger
  2040, per-section + whole-dump hashes (R062). Run-1 equivalence noted
  at identity/count level (dump tool postdates run #1). Dump-deviation
  found+fixed: orbit_solutions.system_id is NULL for persisted drafts
  (linkage via subject_key until activation, R035-consistent); INNER
  JOIN systems silently dropped all rows — fixed to LEFT JOIN and
  section() now aborts on SQL error so a failed query can never
  masquerade as "0 rows". Register: R040 note updated (runs #1–#3),
  R061–R065 flipped VERIFIED. Next: offline Debug/Release CTest
  (R060/R066/R067), scope audit → evidence/verification.md,
  final-report.md.
- 2026-16-12 Offline builds + CTest COMPLETE (R060/R066/R067
  VERIFIED): cmake --build build/debug exit 0, ctest 12/12 exit 0
  (39.13s, evidence/ctest-debug.log sha256 99d06288…c79); cmake --build
  build/release exit 0, ctest 12/12 exit 0 (5.51s, evidence/ctest-
  release.log sha256 5078f90f…a4f5). Identical 12-test list both
  configs incl. K1007-008 snapshot-generation + K1007-010 orbit-preview
  acceptance (retained unchanged, R060). No orphan processes after runs.
- 2026-16-12 Scope audit COMPLETE → evidence/verification.md WRITTEN
  (D05 VERIFIED). Findings: git status = preflight inventory + only
  authorized additions (AGENTS.md +13-line pre-LIVE policy = R020;
  test_schema_live.cpp 3→8 additive; 5 new retained test scripts;
  assignments/K1007-011/ deliverables; V005 untracked-file fix); git diff
  --check clean; nothing staged/committed, HEAD 616b7709 unchanged;
  protected hashes unchanged (gz 6a049dd7…, csv 0ce2537e…, V001–V004/
  V006–V008 byte-identical to preflight; meta hash a3e0657e… recorded);
  SHOW DATABASES = kepler1007 only (R072); assignment.md untouched —
  zero write ops + mtime 06:58:44 predates first artifact 07:23, audit
  hash ed3377c8… recorded (D07; honest gap: no preflight baseline).
  Register: R010, R020, R055, R056, R060, R066, R067, R069–R072,
  D02–D03, D05, D07 flipped VERIFIED. Remaining: R073/R074, D06 →
  final-report.md. Next: write final-report.md and stop for owner review.
- 2026-16-12 FINAL REPORT WRITTEN — assignment complete (R073/R074,
  D06 VERIFIED): assignments/K1007-011/final-report.md (§1 rebuild
  contents + persisted golden state; §2 all test results — 12/12 +
  12/12 offline, 33/33 constraints, 22/22 persistence, 54/54 faults,
  13/13 + 13/13 gated, 3 rebuild runs exit 0; failed items root-caused
  and fixed, NONE blocked/outstanding; §3 two-rebuild byte-identical
  equivalence f5c78ccc…80ed0 + recreability with live recovery-path
  demonstration; §4 drafts vs stored solutions vs active orbits;
  §5–§7 deviations/audit/gaps; §8 next milestone = owner review; ends
  "STOP — AWAITING OWNER REVIEW"). Register FINAL: 81/81 rows VERIFIED
  (R001–R074, D01–D07), zero PENDING, zero BLOCKED. Completion
  criteria (§5 of assignment) all satisfied: actual local kepler1007
  rebuild, V001–V008 checksum-verified, pinned NASA snapshot reimported
  (no network), real MariaDB persistence/negative/rollback/concurrency
  acceptance, two independent clean rebuilds with equivalent
  deterministic scientific content, documented single-run reconstruction
  process. Nothing staged/committed; git diff --check clean; no orphan
  processes; DB left golden and rebuildable.

TERMINAL STATE: K1007-011 REBUILDABLE DEVELOPMENT DATABASE AND LIVE
MARIADB ACCEPTANCE VERIFIED — AWAITING OWNER REVIEW.
