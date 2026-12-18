# K1007-011 — Rebuildable Development Database and Live MariaDB Persistence Acceptance

**Project:** Kepler-1007  
**Repository:** `~/git/Kepler-1007`  
**Install as:** `assignments/K1007-011/assignment.md`  
**Authorization:** Owner-approved rebuild and verification of the **existing local development `kepler1007` MariaDB database**. This is not a production database. No separate disposable test database is required or desired. This authorization does not cover other databases or external hosts.

## 0. Binding project-wide PRE-LIVE data policy

**Until the owner explicitly declares the project LIVE, every database and every item of database state is disposable and must be reproducible from the project's retained inputs or implemented acquisition/generation procedures.** The database is an output, not the source of truth.

- Every database record must be recoverable from versioned schema, retained source files/snapshots, explicit initialization fixtures, or implemented external import/acquisition procedures. Procedural content must retain generator version, algorithm/config, seed, and source identities.
- At any pre-live milestone, the current state must be reconstructible from an empty database without relying on previous database contents or manual, undocumented data entry.
- Prefer rebuilding the existing `kepler1007` development database for integration acceptance. Do not propose or create a second database solely to preserve reproducible development state.
- No production-style backup or data preservation gate is required for the pre-live database. Preserve the **source files, scripts, migrations, seeds, and provenance** needed for reconstruction.
- Do not claim a rebuild is reproducible if required source material is missing or the acquisition procedure is broken; stop and report the missing prerequisite. Use the existing pinned NASA snapshot when available. External re-download is a recovery path only if needed and must obey NASA rate limits, pin/validate the acquired data, and explain any scientific-content drift.
- The policy changes only upon an explicit owner declaration of **LIVE**. Do not silently impose a live-data policy.

This policy must be incorporated into the project's authoritative `AGENTS.md` or equivalent project instructions (small focused edit), with a link to the assignment evidence. Preserve all other project instructions.

## 1. Prior decisions and authority

Read `AGENTS.md`, applicable installed engineering-discipline/scope-discipline/HishaFramework skills, K1007-003/004 schema/importer evidence, K1007-006/007/008 scientific and generation contracts, K1007-009 approved design, and K1007-010 source, migrations, final report, progress, and `database-acceptance-plan.md`. Verify actual files and interfaces; do not rely on summary claims.

Owner-approved OD-1–OD-5 and hybrid C remain binding:
- P0 coherent observed; P1 justified derived; P2 flagged/configurable approximate fallback; P3 deferred.
- Mixed-source data retains warnings and physical-validity checks.
- The three unresolved μ discrepancies remain diagnosable without automatic exclusion.
- Scientific warnings are separate from eligibility.
- Sky-frame observed inclination is not a synthetic system-plane inclination; do not treat generated Ω as measured.
- Frame/epoch/time-scale/phase semantics from K1007-008 are unchanged.
- V004 orbital solutions; V005 element provenance; V006 scientific warnings; V007 eligibility; V008 apply ledger. V009 asteroid membership is deferred.

**Authorized:** Cleanly drop/recreate the *identified local* `kepler1007` development database, apply V001–V008, repopulate it with the project's existing importer and pinned NASA snapshot, run real MariaDB integration/negative/rollback/idempotence tests, implement minimal fixes required for that acceptance, and add permanent tests and reconstruction scripts/docs. Run an existing authorized generation/completion pipeline only as necessary to persist **existing observed-planet orbital solutions**; do not create new celestial bodies. The database may be repeatedly rebuilt during this assignment.

**Not authorized:** Touching other schemas/databases, modifying any production/live database or remote host, changing or overwriting retained NASA source snapshots, editing prior V001–V008 migration files after they have been applied without first rebuilding and documenting the revised migration/checksum, deleting source files or prior assignment evidence, generating moons/asteroids/new planets or V009, broad server/gameplay changes, Docker, git add/stage/commit. No need to seek another approval simply to rebuild the identified pre-live DB after prerequisites are confirmed.

## 2. Mandatory requirements

### REQ-011-001 — Preflight and reconstruction prerequisites
Record full branch/HEAD/status (tracked and untracked); migration files V001–V008 and checksums; importer and pinned snapshot location/hash; configured MariaDB connection identity and exact selected database; SDK/toolchain; existing relevant tests; K1007-010 acceptance-plan requirements. Do not print passwords or secrets. Confirm the target is the **local development `kepler1007` schema**, not another schema/host, before destructive commands. Validate that source inputs and executable rebuild steps are available. Preserve all existing tracked/untracked source work. Stop if the target cannot be positively identified or inputs cannot reproduce the required state.

### REQ-011-002 — Reproducible clean rebuild
Provide one documented, repeatable owner-run or agent-run rebuild command/script using existing migration runner and catalog importer, not a hand-entered series of ad hoc SQL fixes. The command must:
1. verify target database identity and required inputs;
2. explicitly drop/recreate **only** `kepler1007` (no other DB);
3. apply V001–V008 in version order with checksum verification;
4. initialize NASA catalog from the pinned local snapshot using the supported importer workflow;
5. execute any authorized deterministic orbital draft/persistence pipeline necessary to reach the approved current development milestone;
6. verify the resulting counts, schema versions, integrity and source identity;
7. exit nonzero with a useful diagnostic if any stage fails.

Do not require a backup of the old pre-live database. Do not use a fresh NASA download if the pinned snapshot is valid. If current tools cannot reconstruct a required part of the state, implement the missing deterministic initialization component within this assignment or mark it BLOCKED with exact evidence; never claim success from leftover rows.

### REQ-011-003 — Actual MariaDB migration acceptance
Execute V001–V008 on the rebuilt development DB using the actual migration runner. Verify tables, columns, FKs, CHECKs, unique indexes, lifecycle enums, migration history/checksums, and schema ordering. Include negative database tests for invalid FK references, invalid enum/element values, duplicate business keys, P3 shape, sky-frame restrictions, and JSON validity where applicable. Run negative mutations in transactions or isolated reproducible rebuilds; verify cleanup. Fix real defects minimally, preserving scientific and migration semantics.

### REQ-011-004 — Catalog and orbital baseline
Verify **101 selected systems, 215 observed planets**, and the expected **99 eligible / 2 excluded systems** from the pinned snapshot. Verify orbital completion baseline **213 drafts**; confirm per-element provenance and warnings using observed results (K1007-010 offline expectations were 1,704 provenance records and 22 warnings, but do not force counts by weakening tests). Explicitly distinguish in-memory drafts from actual persisted rows. Verify original NASA observations and provenance are retained, and no additional planets/moons/asteroids are generated. If a current schema cannot yet store a completion draft without creating a new celestial body, document the dependency and make only the minimal authorized persistence changes; do not invent fake body records.

### REQ-011-005 — Real persistence/apply integration
Exercise the actual HishaFramework-backed persistence implementation, not just fake connections. Ensure default preview/validate does not open a write connection. Exercise explicit apply authorization, transactional insert/reconciliation, stable deterministic identity, idempotent re-runs, snapshot/config/version drift, conflict with approved/manual rows, and controlled activation behavior. Original NASA observation records must never be overwritten. HishaFramework connections are thread-bound; construct connections inside each worker thread for concurrency tests. If K1007-010 only provides a fake apply adapter or CLI without a real SDK adapter, implement the minimum necessary real adapter as part of this assignment and test it.

### REQ-011-006 — Failure injection and recovery
Run real-DB negative tests for partial write failure, rollback, duplicate-key races, FK/CHECK rejection, interrupted/retried batch, and concurrent conflicting writers. Assert actual row counts and content after failure, not just error messages. Document transaction boundaries and any limitations in MariaDB's DDL atomicity; don't assume migration DDL is transactional. Verify a clean rebuild always recovers a known-good state. Tests must not corrupt retained source inputs.

### REQ-011-007 — Existing schema integration regression
Inspect and correct the existing `test_schema_live.cpp` or its configuration so it recognizes the V001–V008 migration state without weakening assertions for V001–V003. Add permanent regression coverage for migration ordering and a clean reconstruction. Run the real-DB integration suite explicitly and safely; never label a skipped DB test PASS. Retain the existing offline K1007-007/008/010 acceptance tests.

### REQ-011-008 — End-to-end repeatability
Perform **at least two clean rebuilds** from empty `kepler1007` using the documented process. Compare schema versions, catalog identity, observed counts, orbital solution identities, provenance, warnings, and deterministic hashes between runs. Exclude deliberately non-deterministic database surrogate IDs and timestamps from the scientific-content comparison. If a step depends on network or manual data, demonstrate the implemented automated recovery path or report BLOCKED. Capture elapsed time and logs in the assignment evidence.

### REQ-011-009 — Verification and scope audit
Run Debug and Release builds, offline CTest, and authorized live MariaDB integration tests with actual commands/exit codes and independent evidence. Inspect full Git diff/status including untracked files, `git diff --check`, protected NASA snapshot hash, unchanged prior scientific semantics, and absence of modifications outside the named DB. Document any necessary deviations from K1007-009/010 and all new/changed source files. Do not stage/commit.

### REQ-011-010 — Final owner report and STOP
Report exactly what was rebuilt, what data was imported/persisted, which tests actually passed, which failed or were blocked, whether **two clean rebuilds** produced equivalent scientific content, and whether the entire current development state can be recreated without relying on previous DB state. Explicitly distinguish scientific drafts, stored solutions, and active `orbits`. State remaining gaps and the next recommended development milestone. End **STOP — AWAITING OWNER REVIEW**. Do not start V009, asteroid/moon generation, or server gameplay integration.

## 3. Phases

**Phase 0 — Preflight:** confirm authoritative pre-live policy, source/snapshot, target database identity, repository baseline, and requirement register.

**Phase 1 — Rebuild automation:** implement the minimal reproducible rebuild workflow and permanent pre-live policy documentation.

**Phase 2 — Real schema/catalog acceptance:** clean rebuild of `kepler1007`, V001–V008 migration application, catalog initialization, live constraint tests.

**Phase 3 — Real persistence acceptance:** HishaFramework SDK adapter if needed, controlled apply, idempotence, rollback, concurrency, permanent integration tests.

**Phase 4 — Repeatability and regression:** second clean rebuild; compare deterministic state; run Debug/Release offline and DB tests; protected-source and scope audit.

**Phase 5 — Final report:** complete requirements register, evidence, and owner handoff; STOP.

## 4. Required deliverables

Under `assignments/K1007-011/`:
- `assignment.md` — unchanged owner assignment.
- `assignment-progress.md` — granular requirements and independently verifiable negative-case register.
- `evidence/preflight.md` — exact target DB, hashes, toolchain and prerequisites (no credentials).
- `rebuild-contract.md` — reproducible data-source, seed, schema, and reconstruction policy.
- `evidence/rebuild-run-1.md` and `evidence/rebuild-run-2.md` — actual commands, outputs, exit codes, timings and content comparisons.
- `evidence/database-acceptance.md` — live MariaDB FK/CHECK/transaction/retry/concurrency test results.
- `evidence/verification.md` — Debug/Release and scope/protected-file audit.
- `final-report.md` — owner-facing completion/blocked status and STOP.

New reconstruction scripts, SDK integration, and permanent tests may be placed in appropriate existing `src/`, `tests/`, and minimal build/config locations. Keep the root clean; do not edit previous assignments. Use the project convention for scripts and avoid new external dependencies where possible.

## 5. Completion criteria

Completion requires **actual** local `kepler1007` rebuild, V001–V008 applied and verified, NASA snapshot reimport, real MariaDB persistence integration and negative tests, two independent clean rebuilds with equivalent deterministic scientific content, and a documented single-run reconstruction process. Every mandatory requirement must be VERIFIED or explicitly OWNER-WAIVED; otherwise report INCOMPLETE/BLOCKED with exact outstanding cases. No live/production DB assumptions apply before the owner declares LIVE.

**Expected terminal state: K1007-011 REBUILDABLE DEVELOPMENT DATABASE AND LIVE MARIADB ACCEPTANCE VERIFIED — AWAITING OWNER REVIEW.**

## 6. OpenCode kickoff

Read and execute `assignments/K1007-011/assignment.md`. The owner explicitly authorizes repeatedly dropping and recreating the **local development `kepler1007` database**; all pre-LIVE data is disposable but must be reproducible. Do not create a separate test DB. Confirm the target identity and pinned NASA snapshot first. Build a repeatable clean-rebuild workflow, apply V001–V008, reimport NASA data, exercise real HishaFramework persistence/rollback/idempotence/concurrency tests, and perform two independent clean rebuilds. Maintain `assignment-progress.md` and evidence. Fix only necessary defects, preserve source snapshots and earlier assignments, do not stage/commit, and STOP for owner review.
