# K1007-014B — Scalable Procedural Planetary-System Generation and Moon Integration

**Project:** Kepler-1007 — C++20 / HishaFramework 0.2.x / MariaDB  
**Install as:** `assignments/K1007-014B/assignment.md`  
**Repository:** `~/git/Kepler-1007`  
**Status:** Owner-authorized implementation assignment; STOP for owner review on completion.  
**Predecessor:** K1007-014A (scalable system expansion). **Successor:** K1007-014 (asteroid fields), which is **not** authorized by this assignment.

## 0. Objective and nonnegotiable architecture

The original **101 systems are a fixed observed development fixture, not a universe-size cap**. K1007-014A introduced `kepler1007-universe-expand`, V010 expansion ledgers, deterministic synthetic single-star systems, bounded batching/restart, and server working-set limits. Its final report explicitly states that synthetic v1 creates **one star and no planets**. Close that gap: every new synthetic system must be **evaluated** under a versioned star/planet/orbit/moon generation policy, even when the scientifically valid outcome is zero planets or zero moons.

The owner must ultimately be able to rebuild the pre-LIVE universe with an owner-configured total up to **1,000,000 systems**, without a redesign, with deterministic procedural stars, planets, moons and (in a later assignment) asteroid fields. **Do not claim million-system throughput unless actually tested.** This assignment is about stars/planets/orbits/moons only. Preserve a configuration-driven, deterministic, bounded-memory, resumable initialization pipeline, and never silently reinterpret existing systems when the requested target increases.

**Hard invariants:**
- Preserve the pinned observed 101 systems, NASA source observations, provenance, 215 observed planets, 617 procedural moons, 211 activated planetary orbits, two circumbinary deferrals, and all protected snapshots/migrations. Verify the actual baseline before work; do not assume counts if changed.
- No editing historical migrations V001–V010 or completed assignment artifacts. Use the next available additive migration after inspection.
- No new test database. Only the authorized local pre-LIVE `kepler1007` DB may be rebuilt. Do not touch remote/production databases.
- No Docker. Use installed HishaFramework SDK and its actual public interfaces; honor thread-bound DB connections.
- Do not stage, commit, clean, reset, or overwrite pre-existing unrelated/untracked work. The working tree intentionally contains earlier assignments not committed.
- No asteroid belts, mining nodes, economy, ships, combat, player systems, or unrelated refactoring.
- **No fixed 101-system logic** outside the protected observed fixture. A target of 1,000,000 must remain a valid design/configuration target, not an implied performance guarantee.
- A system with zero planets or zero moons is an acceptable **evaluated result**. A system omitted because a generator never ran is not.
- Scientific confidence ladder: observed P0 → justified derived P1 → explicitly labeled bounded approximation P2 → documented deferral P3. Do not invent NASA observations.
- If a scientific input is unavailable or a particular system is unstable, record reason codes and continue; do not fabricate impossible orbits to satisfy counts.

## 1. Required preflight and evidence

**REQ-014B-001 — Audit the real state.** Read `AGENTS.md`, applicable engineering/scope/HishaFramework skills, K1007-014A's assignment, progress, final report, dependency map, cardinality audit, and scale/identity contract; inspect K1007-006…013 relevant science and tests. Record branch/HEAD, complete tracked/untracked/staged status, installed SDK, migration inventory/hashes, pinned NASA hashes, local DB target, real current system/body/orbit counts, generator/loader interfaces, existing orbit/moon data contracts, and Debug/Release/live DB baselines. Record pre-existing failures without disguising them. Confirm no unauthorized DB before mutation. Create `assignment-progress.md` with a granular requirements/case register **before** implementation; maintain it throughout.

**REQ-014B-002 — Dependency and compatibility design.** Document how V010 synthetic identities/ledgers, pure generation, catalog/orbit science, K1007-013 moon generator, orbit activation, server loader, and rebuild compose. Identify exactly what must be extended and what must remain unchanged. Establish explicit policy/version boundaries: v1 synthetic star-only records are immutable scientific content; do not silently mutate them into v2 systems. Design a separately versioned **population/completion stage** for existing synthetic systems with its own stable identity, completion ledger, resume/checkpoint, policy/seed hashes, and safe conflict behavior. Existing 10,000-system v1 DB must be eligible for an explicit, safe v2 completion pass, not forced to wipe/recreate unless the documented owner-authorized rebuild path is deliberately chosen. Keep science decisions independent of row IDs, batch size, requested target and wall clock.

## 2. Stellar and planetary generation

**REQ-014B-003 — Versioned procedural stellar policy.** Implement deterministic physical parameters for synthetic stars with documented ranges/distributions, mass/radius/luminosity/temperature or supported equivalent, provenance and confidence. Add a **physically constrained binary-star option** with deterministic component masses, separation, eccentricity, barycenter/hierarchy and stable orbital parameters. Avoid impossible configurations; explicitly reject/defer invalid binary candidates. Preserve existing observed binary records/deferrals. A valid single-star system remains common. If a binary representation requires additive schema, inspect current barycenter/stellar hierarchy first and reuse it where possible.

**REQ-014B-004 — Versioned planet population policy.** Evaluate every eligible synthetic system for **0–15 planets** (zero allowed). Use physically motivated distributions tied to host properties and stable orbital real estate, not a universal fixed planet count. Generate plausible planet classes, masses, radii/densities, optional composition/temperature proxies where scientifically supportable, stable names/keys, and transparent P1/P2 provenance. Preserve orbital ordering, collision clearance, eccentricity/inclination bounds, host mass/μ consistency and realistic periods. Prevent unstable closely packed or crossing orbits. For binaries, support scientifically defensible **circumstellar (S-type)** and **circumbinary (P-type)** configurations where valid; defer unsupported/unstable cases with reason codes rather than pretending all binaries are single-star systems. Document approximations and conservative stability margins; no N-body requirement. Ensure zero-planet and close-binary edge cases are permanent tests.

**REQ-014B-005 — Pure deterministic generation and stable identities.** Implement testable C++20 pure generation core independent of MariaDB/network/clock. Per-system subseeds must derive only from immutable stable system key, policy/algorithm version, configured seed and explicit constants. The original N systems must be byte-identical when target grows from N to M; batch sizes, insertion order, DB IDs, scheduling and target count must not affect generated content. Canonical scientific hashes must include relevant star/planet/orbit decisions and provenance, excluding nonsemantic DB IDs/timestamps. Use bounded deterministic candidate attempts; record rejection/deferral reasons. Do not use `std::hash` for persisted cross-build identity. Keep generation memory bounded by configured batch size, not total system count.

## 3. Persistence, activation, moons and simulation

**REQ-014B-006 — Guarded transactional population apply.** Add minimal **new** migration(s) and extend the existing HishaFramework-backed V010 generation/rebuild path with a separate, explicit population/completion command or stage. Preview is default and nonmutating. Apply must verify authorized local DB, pinned baseline, schema/policy/seed, and stable system mapping. Persist stellar hierarchies, planet physical properties, parent relationships, orbit solutions, activation/deferrals, provenance, warnings, completion status and canonical hashes. Each batch must atomically commit all related rows and its completion checkpoint; on failure roll back or safely resume. Idempotent reruns write zero; changed policy/seed must refuse unsafe overwrite; partial population must not masquerade as completed. Respect foreign keys, uniqueness and connection ownership. Provide a safe documented migration/completion path for pre-existing v1 synthetic systems.

**REQ-014B-007 — Reuse and integrate K1007-013 moons.** Inspect and **reuse** the existing pure moon-generation/validation engine; do not create a competing moon generator. Adapt input mapping to generated planet mass/radius, host mass, active parent orbit, frame/epoch/μ and host hierarchy. Evaluate every eligible generated planet for **0–20 moons**; zero is legitimate, small rocky worlds generally few/none, giants may have more only when stable. Enforce Hill/Roche/periapsis/separation and parent-relative Keplerian orbits. Record skipped/zero/generated outcomes and scientific warnings. Persist moons and moon orbits through an explicit, versioned, resumable, idempotent step; preserve the 617 pre-existing observed-parent moons and their hashes. If the existing moon core lacks binary-parent semantics, use documented safe exclusions until defensible input mapping is implemented; do not silently generate invalid moons.

**REQ-014B-008 — Server simulation hierarchy.** Ensure dedicated-server loading and Keplerian propagation support generated stars/binary barycenters, planets and moons, with correct relative/absolute positions, units, epoch and game uptime. Exercise 2 years + 14 days + 23 minutes and additional long-time/edge-case timestamps. Retain bounded system loading from K1007-014A; do not regress to global eager loading. Systems with zero planets/moons, deferred orbits, or binary configurations must start cleanly. Preserve all observed orbital decisions.

## 4. Rebuild, scale, verification

**REQ-014B-009 — One-command full pre-LIVE rebuild.** Extend `tests/rebuild-dev-db.sh` or a versioned documented wrapper so a clean authorized local `kepler1007` database rebuild runs observed snapshot/import → existing orbital activation → existing observed moons → V010 synthetic expansion → versioned stellar/planetary completion → generated-moon completion → final validation. Support owner-configurable target count, batch size, seeds and policy versions with explicit validation and fail-closed mismatch behavior. No network if retained snapshot is present, no manual SQL, no hidden fixed 101 cap. Support interrupted population resume on a partially completed DB. Perform **two independent clean rebuilds** at an agreed manageable scale and compare canonical content and propagated positions, excluding only nonsemantic IDs/timestamps. Never claim rebuild equivalence without executing it.

**REQ-014B-010 — Permanent scientific, negative and concurrency tests.** Add comprehensive C++/CTest and actual CLI/MariaDB tests: zero/maximum planet counts, stellar mass and binary bounds, S/P orbital stability, Hill/Roche moon constraints, negative/NaN/infinite values, invalid μ/mass, insufficient orbital space, near-collisions, crossing orbits, missing parents, duplicate stable keys, changed seed/policy, shuffled inputs, different batches, restart after fault, idempotence, FK violations, interrupted transactions, DB connection/thread safety, NASA immutability, hierarchy and long-time propagation. Positive and negative CLI cases must assert actual exit status and diagnostics. Do not weaken existing tests. Record pure/offline versus real-DB evidence separately.

**REQ-014B-011 — Progressive scale and invariance.** Run deterministic pure tests at **101, 1,000, 10,000 and 100,000** systems where feasible, including batch sizes 1, 7, 64 and another realistic batch. Run real DB population/rebuild at progressively larger **manageable** scales (at minimum a clean 101 baseline and an actual synthetic-populated >101 database; target 1,000 and 10,000 if resources/time permit). Demonstrate that the first 1,000 synthetic systems have identical canonical stellar/planet/moon content when expanding the requested target, and that original observed 101 hashes remain unchanged. Record exact runtime, peak RSS, row counts, generation/skips/deferrals, transactions, indexes/EXPLAIN and representative server loading. A million-system full run is **not required**; the generator/configuration must retain 1,000,000 as a valid design target. Do not use a large synthetic-star-only test as evidence of full planet/moon scalability.

**REQ-014B-012 — Full acceptance and preservation audit.** Execute Debug/Release full CTest, real MariaDB integration/constraints, negative tests, server startup/propagation, two clean rebuilds, and deterministic hash comparisons. Audit all tracked/untracked changes, `git diff --check`, staged changes, credentials, protected migration/source hashes and the 211 existing activated planetary orbits/two deferrals. Record exact commands/exits, including failures and fixes. Maintain honest distinctions between implementation, executed tests and unexecuted scale targets.

**REQ-014B-013 — Permanent project rule.** Update `AGENTS.md` within scope to require **compositional completeness**: every generated system is evaluated for applicable stellar, planet, orbit and moon stages (and later asteroid stage); zero objects is a valid recorded outcome, omission is not. Require versioned deterministic identities, owner-configured cardinality, no global memory scaling, and backward compatibility on target growth. Do not claim asteroid implementation exists.

**REQ-014B-014 — Final owner handoff.** Report observed versus generated system counts, single/binary counts, planet/moon totals, zero-planet systems, zero-moon planets, rejected/deferred reasons, orbital/physical checks, reproducibility, rebuild comparison, runtime/memory, real DB verification, unresolved limits and exact evidence references. Explicitly distinguish **implemented and verified**, **implemented but unverified**, and **not implemented**. Conclude `STOP — AWAITING OWNER REVIEW`. Do not start K1007-014 asteroid work.

## 5. Execution phases and checkpoints

1. **Phase 0 — Preflight and audit:** Requirements register, science/schema interfaces, hashes, DB/SDK/baseline, documented compatibility plan.
2. **Phase 1 — Scientific design and pure generation:** Versioned stellar/binary and planet policy, deterministic identities, representative fixtures, permanent offline tests.
3. **Phase 2 — Database and activation:** Additive migration, guarded preview/apply, provenance, transactional resume/idempotence, real DB tests.
4. **Phase 3 — Moon and simulation integration:** Reuse existing moon core, complete parent-child hierarchy, server and long-uptime tests.
5. **Phase 4 — Rebuild and acceptance:** One-command pipeline, two independent clean rebuilds, scale/invariance/negative/concurrency tests, full Debug/Release/live suite.
6. **Phase 5 — Audit and handoff:** Requirement reconciliation, preservation/scope/security audit, final report, STOP.

Proceed autonomously through authorized phases; do not stop for routine policy choices when a conservative documented solution exists. Stop only for a genuine owner approval gate, an irreversible scientific change to protected observed data, or a blocker that cannot be safely resolved. **Update `assignment-progress.md` after every meaningful verified milestone and before context compaction or long-running tests.** Record next exact command, observed outcomes and outstanding requirement IDs so interrupted sessions can resume from filesystem state.

## 6. Mandatory deliverables

Keep all assignment artifacts under `assignments/K1007-014B/`:

- `assignment.md` — this owner-authorized specification, unchanged.
- `assignment-progress.md` — granular requirements register and durable checkpoint.
- `generation-dependency-and-compatibility.md` — prior interfaces, versioning and v1-to-v2 completion contract.
- `stellar-and-planetary-policy.md` — scientific ranges, S/P binary policy, assumptions, constraints, exclusions, stable identities.
- `schema-and-apply-contract.md` — new migration, ledger, transactional apply/recovery and conflicts.
- `evidence/preflight.md` — repository, SDK, DB, protected hashes and baseline tests.
- `evidence/pure-generation.md` — determinism, stability and scale tests.
- `evidence/database-acceptance.md` — actual MariaDB apply, idempotence, concurrency and fault results.
- `evidence/moon-and-simulation.md` — actual moon generation, hierarchy and propagation tests.
- `evidence/rebuild-comparison.md` — two independent clean rebuilds and canonical comparisons.
- `evidence/verification.md` — full suites, scale, preservation, scope and security audit.
- `final-report.md` — owner-facing findings, measured limits and requirement outcomes.

Code belongs in existing appropriate `src/`, `tests/`, and new `migrations/` versions; keep repository root clean. Do not overwrite prior assignment evidence.

## 7. Completion criterion

**PASS only if the synthetic systems are actually evaluated and populated through the versioned stellar/planet/orbit/moon pipeline, all required acceptance checks execute and pass, and the observed 101-system science is preserved.** An empty star-only expansion, a configuration range check, a pure-only benchmark or a partial database implementation is **not** a PASS. Document any unmet mandatory requirement as INCOMPLETE/BLOCKED, not waived. No stage/commit. End with **STOP — AWAITING OWNER REVIEW**.
