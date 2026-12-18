# K1007-014A — Universe Generation Scalability Audit and Remediation

**Project:** Kepler-1007 · C++20 · HishaFramework · MariaDB  
**Install as:** `assignments/K1007-014A/assignment.md`  
**Execution:** Codex, comprehensive investigation, targeted remediation, permanent verification  
**Priority:** Mandatory prerequisite to K1007-014 asteroid implementation  
**Authority:** Read `AGENTS.md`, applicable installed skills, and K1007-003 through K1007-013 contracts, progress, code, and evidence before edits. No staging or commits.

## 0. Owner intent — non-negotiable

The current **101-star-system count is a self-imposed development/test fixture**, chosen to accelerate iteration. It is **not** a product limit, schema limit, seed namespace limit, architectural limit, or scientific model limit. The architecture must permit an owner-configured target count, including **1,000,000 systems as a supported design target**, without rewriting generation algorithms, changing database schemas merely to lift a count cap, or altering existing generated systems.

This assignment does **not** require constructing or simulating one million systems now, nor does it promise a particular generation time, storage footprint, or concurrent player capacity. It **does** require verifying and, where necessary, fixing the actual implemented pipeline so that large configured counts are not blocked by baked-in cardinality assumptions, whole-universe memory requirements, non-resumable generation, identity collisions, or dependence on final target count. Evidence must distinguish **proven at tested scale** from **architecturally designed for larger scale**; never claim 1,000,000 verified unless actually executed.

### Preserve existing contracts

- Pre-LIVE database `kepler1007` is disposable/rebuildable; **do not create a separate test database**. Only operate on explicitly confirmed local development DB. Rebuilds are permitted under existing project rules, with preflight preservation evidence.
- Preserve pinned NASA source observations, migration history, previous assignment evidence, and existing scientific policies (P0 observed → P1 derived → P2 labeled approximation → P3 defer).
- Preserve deterministic identities and scientific outputs for the original 101 systems, 211 active planetary orbits, two documented circumbinary deferrals, and K1007-013 moon content, except for explicitly diagnosed and owner-approved scientific corrections. Do not silently change them.
- No asteroid-belt implementation in this assignment. No gameplay/economy/networking features, Docker, unrelated refactors, remote databases, staging, or commits.
- Prior assignments may be uncommitted and files untracked. **Never run `git clean`, `git reset --hard`, or overwrite earlier work.** Inventory complete tracked/untracked state before edits.

## 1. Mandatory requirements

### REQ-014A-001 — Evidence-based baseline and source inventory

Read project instructions and K1007-003…013, then inspect **actual code paths**, migrations, scripts, SDK, and database state. Record git HEAD/branch/status, configured 101-system source, actual system/planet/moon counts, snapshot and migration hashes, active/deferred orbit counts, current rebuild pipeline and tests. Run available Debug/Release and relevant real-MariaDB baselines before modifications, recording actual exit codes. Do not assume prior session reports prove current state.

### REQ-014A-002 — End-to-end generation dependency map

Map executable entry points, configuration, data flows, algorithms, and persistence for: NASA snapshot/catalog acquisition, target-system selection, procedural star-system and binary generation, planet creation, orbital solution generation/activation, moon generation, generation provenance/identity, database migrations and apply, clean rebuild, and dedicated-server loading. For each stage document whether it processes **all systems, a fixed 101-system subset, or a bounded batch**; whether it requires all prior results in memory; and how it handles new or skipped systems. Clearly distinguish already implemented capabilities from future intended behavior.

### REQ-014A-003 — Find and classify all cardinality assumptions

Audit constants, CLI options, config, SQL limits, pagination, `LIMIT`/`OFFSET`, hardcoded target lists, `uint` widths, key formats, seed derivation, array bounds, loops, unique constraints, filenames, generated ID lengths, foreign keys, ordering, row-ID coupling, random-stream consumption, test fixtures, snapshot availability, and query/index plans. Search for `101`, `100`, catalog-specific assumptions, and other hidden caps; **do not assume all matches are bugs**. Classify each finding as: legitimate fixture/science constraint, configurable operational default, architectural blocker, performance risk, or unrelated. Provide file/line references and concrete reproduction or proof for blockers.

### REQ-014A-004 — Configuration-driven expansion contract

Define one documented, validated, versioned user-facing configuration mechanism for requested **total** star-system count, with default 101 for fast development. Explicitly define what constitutes a system (observed vs synthetic), deterministic catalog selection and procedural fill, stable identity namespace, target-count changes, seed/policy versioning, deterministic ordering, collisions, overflow/error behavior, and partial availability of NASA observations. Never fabricate NASA provenance for synthetic systems. Document how an existing 101-system universe expands to 1,000,000 without changing the original 101 canonical definitions. If an existing mechanism suffices, reuse it; avoid parallel configuration systems.

### REQ-014A-005 — Target-count independence and deterministic identity

The canonical scientific definition and stable identity of system N and its generated stars, planets, orbital solutions, and moons must depend on **that system's stable key, explicit policy/config version, scientific inputs, and stable seed**, not on the configured final universe size, SQL row IDs, database insertion order, thread scheduling, wall clock, or arbitrary batch partition. Where this is not currently true, make the smallest coherent repair and preserve original 101 outputs where possible. If a required correction changes pinned content, **STOP for owner approval before destructive changes** and provide exact before/after scientific diffs.

### REQ-014A-006 — Bounded-memory, batched and resumable initialization

Establish and implement (or prove already implemented) a path to process the requested target in bounded, configurable batches, without retaining all system definitions or all celestial bodies in RAM. Implement durable checkpoint/ledger or idempotent transactional chunk completion so a failed/interrupted generation can resume without duplicates, missing systems, or changed results. Make failure atomic at an appropriate documented boundary, and fail closed on mismatched seed/policy/snapshot/schema. Respect HishaFramework thread-bound connections and existing schema contracts. Avoid unbounded SQL queries and unindexed per-object lookups where possible. If scope requires extensive refactoring, document a phased migration plan **but do not claim this requirement VERIFIED until the working path is implemented and tested**.

### REQ-014A-007 — Existing catalog preservation and incremental expansion

Prove the existing 101-system baseline can be rebuilt deterministically and that adding synthetic systems does not mutate the original 101, observed NASA records, activated planet orbits, moon identities, or documented deferrals. Verify both **fresh initialization at expanded target** and **incremental expansion from an existing smaller target**, or explicitly record which route is not yet supported. Never silently regenerate previously applied content or replace user-mutated gameplay state. Handle 0-planet systems, binary systems, skipped/deferred planets, and missing scientific data without aborting unrelated systems.

### REQ-014A-008 — Database and runtime scaling boundaries

Review key/index cardinality, batch insert/transaction strategy, FK integrity, query plans, connection behavior, data volume, server startup and active-orbit loading. The dedicated server must not require all one million systems and their bodies to be loaded or continuously updated simultaneously. Implement an appropriate on-demand or bounded working-set loading boundary if the current startup path is globally eager; preserve existing small-universe behavior. Do **not** confuse lazy orbital position evaluation with automatically bounded database loading. Document runtime performance limits honestly.

### REQ-014A-009 — Permanent scalability regression tests

Add permanent tests that verify:
1. 101-system fixture baseline is unchanged (canonical hashes, existing observed/deferred scientific state).
2. Same seed/policy/input produces byte-identical results across independent runs.
3. Generation at a smaller target vs a larger target yields **identical canonical definitions for every shared system**.
4. Batch size changes (e.g. 1, 7, 64) do not change generated content or identities.
5. Input iteration/SQL ordering changes do not change content.
6. Interrupted batch and resumed generation equal uninterrupted generation.
7. Idempotent rerun creates no duplicate systems/bodies/moons; mismatched policy/seed refuses unsafe reapply.
8. Valid missing/uncertain scientific cases skip/defer without blocking unrelated systems.
9. No identity collisions at the largest tested size; overflow and invalid count cases fail with clear diagnostics.
10. A bounded-memory assertion/measurement exists for progressively larger generation batches.
11. Existing Debug/Release and real MariaDB tests remain passing.
12. Startup/loader behavior respects bounded working set where required.

Do not weaken or delete existing tests to achieve PASS. Capture actual subprocess exit codes; do not mask failures through pipes.

### REQ-014A-010 — Progressive scale benchmarks

Use a **bounded, explicitly documented** test matrix (suggest 101, 1,000, 10,000 systems; optionally 100,000 only if feasible within available resources). Start with lightweight pure generation and bounded-memory checks before any large database write. Do not initiate a million-system generation, uncontrolled resource-intensive benchmark, or unbounded disk fill without separate owner approval. Measure actual wall time, peak RSS, CPU, DB growth, rows/sec, indexes/query latency, and resume behavior where applicable. Record whether tests were pure/offline, real DB, or server-integrated. Extrapolations are estimates, not verified results. Ensure benchmark setup and cleanup are safe for the authorized local database and do not overwrite baseline evidence.

### REQ-014A-011 — One-command reconstruction and reproducibility

Update the existing versioned `tests/rebuild-dev-db.sh` workflow (or approved wrapper) to accept configured target count, reproduce observed+procedural systems, planets, activated orbits and moons from pinned inputs without network when snapshot exists, and support safe resume where designed. Retain default 101 behavior. Run **two independent clean rebuilds of the 101 baseline** and compare canonical scientific hashes and positions; run an additional bounded expansion/rebuild comparison for a larger count when safe. Record exact commands, outputs and row counts. Do not create another database.

### REQ-014A-012 — Hard rule for future assignments

Add a concise **Universe Cardinality and Expansion Contract** to `AGENTS.md` or the project's existing authoritative standards file (respect owner protections). State:
- 101 is a development fixture/default only.
- Configured target counts up to 1,000,000 are a supported **architectural design goal**, not a claim of tested throughput.
- No hardcoded universe count or dependence on final target count in stable object identities or scientific content.
- Generation is deterministic, chunked, resumable, and bounded-memory.
- Existing systems must remain unchanged on expansion.
- Database/runtime may load only bounded relevant working sets.
- Every future universe-generating feature (including K1007-014 asteroids) must pass scale-independence, batch invariance, idempotence, and expansion tests.
- Any new intentional product cap requires explicit owner approval, not silent introduction.

Do not silently edit a protected `AGENTS.md` if repository instructions prohibit it; propose an authorized amendment for owner approval instead, with the exact text and location.

### REQ-014A-013 — Verification and final handoff

Run all applicable Debug/Release CTest, offline and real-MariaDB integration, new scale tests, clean rebuilds, negative tests, `git diff --check`, complete tracked/untracked scope audit, staged-change check, source/migration/snapshot hash checks and credential scan. Maintain granular status register with VERIFIED vs IMPLEMENTED vs BLOCKED. Produce a final report with exact code changes, evidence, measured limits, unresolved blockers, and explicit verdict:

- **PASS:** Verified generation path has no known 101-specific architectural cap, and mandatory requirements are actually demonstrated at tested scales; 1,000,000 remains an unexecuted design target.
- **INCOMPLETE:** Some architecture remains unimplemented or untested; list precise blockers and do not release K1007-014.
- **BLOCKED:** Owner approval or a genuinely external prerequisite is required; explain exactly why.

Never call an unexecuted million-system test PASS. STOP for owner review; do not begin asteroid generation.

## 2. Execution phases

**Phase 0 — Preflight:** Read instructions/history, inventory full repo/DB/toolchain, verify baseline, open progress register.  
**Phase 1 — Audit:** Map complete generation path and all fixed-size/cardinality assumptions, categorize findings with file/line evidence.  
**Phase 2 — Design:** Write the scale/identity/batching/expansion contract and remediation plan; proceed within existing authorization unless protected scientific content would change.  
**Phase 3 — Implementation:** Repair architectural blockers; add configuration, deterministic system-local generation, bounded batches/resume, bounded runtime loading as required. Preserve science and prior content.  
**Phase 4 — Acceptance:** Permanent tests, progressive scale checks, real DB, two clean 101 rebuilds, expansion invariance, hashes, failure/resume, performance evidence.  
**Phase 5 — Handoff:** Reconcile requirements, write report and permanent rule, STOP for owner review. Do not begin K1007-014.

## 3. Required artifacts

Keep root clean; store assignment artifacts in `assignments/K1007-014A/`:

- `assignment.md` — this unchanged owner assignment.
- `assignment-progress.md` — granular requirement register and checkpointed evidence links; update after every meaningful verified milestone and before compaction.
- `generation-dependency-map.md` — entry points, stage-by-stage memory/batching/DB dependencies.
- `cardinality-audit.md` — all count assumptions, classification, source file/line, reproductions.
- `scale-and-identity-contract.md` — target count semantics, seed, IDs, observed/synthetic, expansion and batch rules.
- `remediation-plan.md` — findings, minimal changes, risks and compatibility constraints.
- `evidence/preflight.md` — actual repo, DB, SDK, snapshot and baseline.
- `evidence/scale-tests.md` — permanent tests and observed outputs, negative cases, hash comparisons.
- `evidence/benchmarks.md` — tested scales, time, RSS, DB volume, measured vs estimated.
- `evidence/rebuild-and-expansion.md` — two independent clean rebuilds, expansion and resume comparisons.
- `evidence/verification.md` — final Debug/Release/DB/scope/protected-input audits.
- `final-report.md` — precise PASS/INCOMPLETE/BLOCKED verdict, tested maximum, million-system design caveat, remaining work and owner review.

## 4. Completion gate

Do not conclude from inspection alone that 1,000,000 is supported. Do not confuse configurable `system_count` with a working end-to-end expansion pipeline. Do not claim PASS if a hard 101 assumption, global all-system loading requirement, target-count-dependent seed, non-resumable initializer, or unsafe persistence path remains unaddressed. Prefer a candid INCOMPLETE report to an unsupported PASS. Preserve the current scientific baseline; do not stage or commit. End with **STOP — AWAITING OWNER REVIEW**.

## 5. Codex kickoff

Read and execute `assignments/K1007-014A/assignment.md`. This is a mandatory scalability audit and remediation before K1007-014 asteroid generation. The 101 systems are only a development fixture; a configurable 1,000,000 systems must remain an architectural option. Audit actual implemented generation, fix proven blockers, enforce deterministic target-count-independent identities, bounded memory/batches/resume, safe expansion, and bounded runtime loading. Prove with permanent tests, real MariaDB, two clean baseline rebuilds, and progressive benchmarks. Preserve previous scientific outputs, do not create a second DB, do not stage or commit, and STOP for owner review.
