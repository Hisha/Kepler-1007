# K1007-010 — Orbital Persistence Foundation: Migrations, Provenance, and Controlled Apply

**Project:** Kepler-1007  
**Repository:** `~/git/Kepler-1007`  
**Install as:** `assignments/K1007-010/assignment.md`  
**Authority:** Owner approved K1007-009 design, OD-1 through OD-5, and the proposed V004–V008 architecture. **This assignment authorizes implementation and isolated offline testing, but NOT execution against an existing MariaDB database, including the development `kepler1007` database.** Live/disposable-DB migration execution requires a separate explicit owner approval gate.

## 0. Binding decisions and boundaries

Read `AGENTS.md`, applicable HishaFramework and engineering-discipline skills, K1007-003 migrations V001–V003, K1007-004 importer/snapshot contracts, K1007-006 approved architecture, K1007-007 generation implementation/contracts, K1007-008 scientific audit/preview implementation, and **all K1007-009 design deliverables** (`final-report.md`, `migration-proposal.md`, `persistence-contracts.md`, `hybrid-observation-policy.md`, `frame-epoch-compatibility.md`, `verification-plan.md`, `current-state-inventory.md`, and evidence). The actual repository files are the authority for field names, enums, interfaces, and constraints. Do not invent or silently change them.

**Approved owner decisions:**
- **OD-1:** Mixed-source observational combinations may be retained with explicit provenance and warnings, but must pass physical validity checks before activation. Never claim incoherent values are one measured solution.
- **OD-2:** Preserve the three unresolved μ discrepancies (BD-10 3166 b, Kepler-32 b, Kepler-32 c); record diagnostics rather than automatically excluding planets.
- **OD-3:** Scientific warnings and gameplay eligibility are separate concepts.
- **OD-4:** P2 approximate fallbacks are allowed and clearly flagged; allow configuration per generation run to disable them.
- **OD-5:** Enforce the approved sky-frame provenance restrictions (sky-frame observed inclination only) in the proposed persistence model.
- **Migration plan:** V004 orbital solutions/revisions; V005 per-element provenance; V006 scientific warnings; V007 catalog eligibility; V008 apply-batch ledger. **V009 asteroid/belt-members support is deferred**; do not implement it here.
- **Hybrid C:** Coherent observed solution (P0) → scientifically justified derivation (P1) → explicitly flagged approximate fallback (P2) → deferred/no fabricated values (P3). Preserve immutable NASA observations and their source/solution identities.
- **Frame/time:** Carry forward K1007-008 right-handed 3-1-3 convention, sky-plane versus synthetic-plane distinction, configurable BJD 2450000.0 anchor, explicit time-scale assumptions, `epoch_game_us`, phase provenance, and binary64 round-trip constraints. Do not infer absolute phase from period alone.

**Permitted:** Add the approved new migration files; implement C++ persistence DTOs, mapping, validation, and a separately gated apply engine; implement offline fake-connection tests, read-only preview/validation, and documentation/evidence in this assignment folder; make minimal CMake changes for the new components. Changes must be focused, testable, and backward-compatible.

**Prohibited without a NEW owner approval:** Running migrations, schema changes, INSERT/UPDATE/DELETE or other writes against **any existing database**; modifying or replacing V001–V003; writing to NASA observation tables; deleting or overwriting reviewed orbits; changing importer behavior, pinned snapshot, existing game server runtime, or simulation behavior; generating additional celestial bodies; implementing V009 asteroid membership; using Docker; staging/committing; downloading a new NASA snapshot; changing scientific policy to make tests pass. Never expose DB credentials.

**Two approval boundaries:** (A) Design approved: writing V004–V008 migration files and implementing code is authorized. (B) Database execution NOT approved: do not execute any SQL, including against a supposedly disposable DB, until the owner explicitly approves a named database, backup/isolation procedure, and exact commands. Tests that require DB access must remain **NOT RUN / BLOCKED ON OWNER AUTHORIZATION**, not falsely PASS.

## 1. Mandatory requirements

### REQ-010-001 — Preflight, protected baseline, requirements register
Record full Git branch/HEAD/status (tracked and untracked), actual migration list/checksums, SDK/toolchain, configured test suites, pinned snapshot identity, existing DB safety configuration, and protected-file inventory. Read the source contracts. Create `assignment-progress.md` with one row per independently verifiable requirement and negative case, explicit expected result, actual result, evidence, and status. Establish a safe offline baseline (Debug and Release CTest only when confirmed no live DB tests are enabled). Preserve existing untracked K1007-006–009 work. Stop on missing/conflicting authority.

### REQ-010-002 — Migration V004–V008 authored, never executed
Implement new versioned migration files under `migrations/` following the **exact K1007-009 `migration-proposal.md`** and the existing runner's SQL grammar and checksum behavior:
- V004: orbital solutions and immutable/reviewable revisions.
- V005: per-element provenance, observation/solution references, frame and epoch semantics.
- V006: scientific warnings with reproducible diagnostics.
- V007: catalog eligibility/exclusion reasons independent of warning status.
- V008: apply batches and per-entry audit/partial-failure recovery metadata.

Before authoring, reconcile every proposed FK, enum, check, unique key, index, column type, nullability, lifecycle state, and dependency order against V001–V003 and K1007-009's data dictionary. Document deviations; do not silently redesign. **Do not execute SQL.** Inspect migration scripts statically for unsupported constructs, non-idempotent assumptions, illegal FK ordering, or destructive DDL. Preserve V001–V003 bytes and migration history. No V009.

### REQ-010-003 — Persistence contracts and scientific validation
Implement DTOs and mapping/validation that preserve all eight orbital-element keys and provenance categories; source observation/solution identity; generator key/version, seed, config identity, pinned snapshot hash; reference frame and time scale; scientific warnings; eligibility and exclusions; revision status and approval. Reject malformed, missing-required, contradictory, non-finite, out-of-range, or physically invalid data **before any apply**. Explicitly prevent P3 deferred records from becoming active orbits. Do not convert sky inclination into synthetic orientation or treat generated Ω as observed. Preserve μ source vocabulary and existing R6 constraints. Maintain a documented mapping for every K1007-009 DTO/storage mismatch.

### REQ-010-004 — Deterministic draft identity and revision reconciliation
Define and implement stable canonical identities and deterministic serialization for the same pinned snapshot/config/seed/algorithm. Repeated identical drafts produce identical identities and content; changes to NASA snapshot, generator version, policy, or inputs create reviewable new revisions rather than silently replacing existing rows. Detect collisions, conflicting identifiers, duplicate body/solution keys, unsupported schema versions, and changes to approved/manual records. Distinguish a genuinely idempotent retry from an attempted overwrite. No wall-clock fields in canonical scientific identity.

### REQ-010-005 — Privilege-separated preview, validate, apply
Build an offline **preview/validate** path using the K1007-007/008 core and contracts; do not require a DB connection for these operations. Build a separately invoked **apply** path whose DB connection and write permissions are never opened in preview mode. The default command path must be non-mutating. An apply request must require an explicit operator flag and approved batch identity; absent authorization, refuse before connecting. **For this assignment, apply may be exercised only with a fake/in-memory connection**, not MariaDB. Do not introduce a server startup hook or auto-apply. Avoid credentials in logs.

### REQ-010-006 — Transactional apply engine and recovery semantics
Use the actual HishaFramework public connection contract and its thread-bound connection rules; do not assume a connection can be shared across threads. Implement or adapt an interface that supports fake-connection tests. Specify and enforce transaction boundaries, conflict detection, audit records, atomicity or explicitly recoverable multi-step batches, failure/retry behavior, and optimistic concurrency for reviewed/approved rows. The engine must not update original NASA `catalog_observations` or catalog-source records. It must not silently replace a manually reviewed orbit. The active `orbits` table must remain unchanged until an explicitly approved activation operation; this assignment does not authorize activation against a DB.

### REQ-010-007 — Permanent offline tests and negative cases
Add permanent unit/subprocess/fake-connection tests mapped to K1007-009 `verification-plan.md`. At minimum test:
- P0 coherent selection, P1 valid derivation, P2 flagged fallback and disabled-P2 policy, P3 deferred/no active orbit;
- mixed-source warnings; all three unresolved μ cases; Kepler-1007 b; missing host mass; missing phase; unknown units/epochs; non-finite and invalid element ranges;
- per-element observed/derived/estimated/generated provenance, source identity, and no synthetic sky orientation;
- deterministic replay, changed snapshot/config/version, duplicate IDs, conflict with reviewed rows;
- no write connection opened for preview, missing approval token/flag, explicit rejection of unsafe apply;
- transaction success, injected failure at every write boundary, rollback, retry/idempotence, interrupted-batch recovery, fake concurrent-writer conflict;
- attempted modification of immutable NASA observations fails;
- migration naming/ordering/DDL static checks, and protection of V001–V003.

Do not weaken existing tests. All DB-required cases are planned and marked NOT RUN until the owner authorizes a controlled DB run. Distinguish fake-connection verification from actual MariaDB integration.

### REQ-010-008 — Regression and evidence
Build Debug and Release and run all safely configured offline CTest suites, including new tests. Capture exact commands, return codes, test counts, durations, and failures. Inspect complete Git diff/status and confirm no changes to earlier migrations, NASA snapshot, server/importer runtime, or prior assignments. Record whether source/test changes were pre-existing. Preserve the original 101-system / 215-observed-planet snapshot and K1007-007/008 scientific baselines; explain any changed draft counts rather than adjusting expectations silently. No claim of live DB verification.

### REQ-010-009 — Proposed database acceptance gate (do not execute)
Produce a reproducible **owner-run approval package** for a later disposable-DB verification phase: database naming and isolation plan, credential scope, backup/snapshot, clean baseline V001–V003, exact V004–V008 application commands, schema introspection, FK/CHECK tests, rollback/failure injection, concurrency and idempotence tests, protection of catalog originals, teardown, and expected evidence. Specify that HishaFramework connections are thread-bound. Do not run any commands from this package. Identify which future tests need explicit DB authorization and why.

### REQ-010-010 — Final audit and owner gate
Reconcile every mandatory requirement/subcase against actual evidence; run `git diff --check`, inventory all tracked and untracked changes, verify protected hashes, and review generated docs for secrets. Write a final report that separates implemented code, offline tests actually run, migration files authored but NOT executed, and DB acceptance NOT RUN. List any BLOCKED/FAILED requirements and scientific or schema deviations. **STOP — AWAITING OWNER APPROVAL FOR DISPOSABLE-DB VERIFICATION.** Do not proceed to DB execution, server integration, asteroid generation, staging, or commits.

## 2. Execution phases

**Phase 0 — Preflight and contract freeze:** read all authorities, verify actual baseline, establish register and protected hashes. Stop on conflicts.

**Phase 1 — Migration and DTO implementation:** author V004–V008 as files, DTOs, validators, deterministic revision identity; static inspection only.

**Phase 2 — Offline preview and gated apply engine:** implement non-mutating preview/validation, fake-connection apply/rollback/reconciliation. No MariaDB access.

**Phase 3 — Permanent regression tests:** comprehensive positive/negative/failure injection tests, no DB tests.

**Phase 4 — Independent offline verification:** clean Debug/Release builds and all safe CTests, audit diff, source/DDL parity, snapshot and protected hashes, requirements register.

**Phase 5 — Owner handoff:** final report and complete *unexecuted* disposable-DB acceptance plan; stop for approval.

## 3. Required deliverables

All documentation/evidence under `assignments/K1007-010/`:

- `assignment.md` — original owner assignment, unchanged.
- `assignment-progress.md` — phased log and granular requirements register.
- `evidence/preflight.md` — branch/HEAD, status, migration/snapshot hashes, safe baseline.
- `schema-implementation-notes.md` — V004–V008 mapping, deviations, compatibility and static checks.
- `persistence-implementation-contract.md` — DTOs, identity, validation, transaction and authorization behavior.
- `evidence/verification.md` — actual offline commands/results, test matrix, protected-state audit.
- `database-acceptance-plan.md` — **NOT EXECUTED** disposable-DB verification instructions and explicit approval request.
- `final-report.md` — owner-facing summary, unresolved issues, STOP.

Production artifacts permitted only in relevant existing `src/`, `tests/`, `migrations/`, and minimal `CMakeLists.txt` locations. Keep repository root clean. No implementation-specific files in prior assignment directories.

## 4. Completion criteria

The migration files exist but are **not executed**. New persistence components and fake-connection tests are implemented and independently verified by offline Debug/Release tests. No existing DB or NASA observation data is modified. Scientific policy and provenance are preserved, no source/server/importer behavior changes occur outside the authorized slice, and the database acceptance package is ready for owner review. Every unexecuted live-DB test is clearly labeled NOT RUN/BLOCKED, never PASS.

If any required offline requirement is incomplete, report **INCOMPLETE/BLOCKED** with exact requirement IDs. Do not claim full acceptance from offline tests alone.

**Expected terminal state: K1007-010 OFFLINE PERSISTENCE FOUNDATION DELIVERED — AWAITING OWNER APPROVAL FOR DATABASE VERIFICATION. NO DATABASE MIGRATIONS EXECUTED.**

## 5. OpenCode kickoff

Read and execute `assignments/K1007-010/assignment.md` using the actual repository and the K1007-009 approved architecture. Maintain `assignment-progress.md` and granular evidence. Implement V004–V008 migration files, persistence contracts, offline validation, and fake-connection-tested gated apply; run safe Debug/Release regression tests. Do NOT execute any SQL or access/write any MariaDB database, including a disposable one, until separate owner approval. Do not change the NASA snapshot, V001–V003, server/importer behavior, or prior assignments; do not stage or commit. Produce the unexecuted database acceptance plan and final report, then STOP for owner review.
