# K1007-014 — Procedural Asteroid Fields, Resource Pockets, and Mineable Nodes

**Project:** Kepler-1007 — C++20 / HishaFramework 0.2.x / MariaDB  
**Install as:** `assignments/K1007-014/assignment.md`  
**Repository:** `~/git/Kepler-1007`  
**Status:** Owner-authorized implementation assignment; STOP for owner review on completion.  
**Predecessors:** K1007-014A (scalable universe expansion), K1007-014B (synthetic stellar/planet/orbit/moon completion).  
**Scope:** Persistent deterministic asteroid-field generation, resource pockets, initial mineable nodes, and bounded runtime depletion/respawn behavior. No economy, inventory, ships, combat, mining UI, or networking gameplay.

## 0. Objective and nonnegotiable architecture

Implement a deterministic, scientifically defensible **P2 procedural** asteroid-field layer for the existing observed and synthetic star systems. Every eligible system must receive an explicit asteroid-stage evaluation, including systems producing zero fields. The owner-configured universe cardinality remains **101–1,000,000 systems**; the 101 observed systems are a pinned development fixture, not a hard universe limit.

The original game concept permits **0–15 asteroid belts/fields per system** (typical distribution need not approach the cap). Each generated field is an **elliptical orbital zone**, not a circular line or a static ring of identical rocks; it contains meaningful **resource pockets** and **10–50 initially mineable nodes** per populated belt. Nodes may be depleted and subsequently respawn according to a versioned runtime policy. Preserve distinct identities for **immutable procedural field definitions** and **mutable runtime node state**.

### Hard invariants

- Protect the original 101 NASA-observed systems, source/provenance and observations; 211 activated observed planetary orbits, two observed circumbinary deferrals, and 617 observed-parent moons. Preserve V001–V011 and prior canonical science hashes. Audit actual baseline before assuming counts.
- Preserve all existing V010 synthetic-v1 and V011 synthetic-v2 identity, seed, policy, canonical hashes, completion ledgers, generated stars/planets/moons and orbital decisions. **Never modify prior generated scientific content in place.** Use a new additive migration and separate asteroid generator identity/version/ledger.
- Work only with the authorized local pre-LIVE `kepler1007` MariaDB, using existing project database configuration and HishaFramework SDK; no separate test DB, remote DB, Docker, or unapproved network acquisition.
- Do not stage, commit, reset, clean, delete or overwrite unrelated tracked/untracked work. Keep artifacts under `assignments/K1007-014/`.
- No mining ships, player inventory, economy/pricing, ore processing, combat, UI, multiplayer networking, or unrelated refactoring. Runtime mining state is in scope only to prove safe depletion and respawn semantics.
- **No planet prerequisite:** planetless systems can have fields. Zero fields is a legitimate *evaluated* outcome. Binary and circumbinary systems must use correct orbital hosts/stability zones or explicit reason-coded deferrals; never silently treat a binary as a single star.
- The full system must remain deterministic and resumable on target growth. A million systems is a **design/configuration target, not a claimed tested throughput**.
- Use scientific confidence ladder observed P0 → derived P1 → labeled approximation P2 → documented deferral P3. Do not invent NASA asteroid observations.

## 1. Preflight, audit and design

**REQ-014-001 — Preflight and requirements register.** Read `AGENTS.md`, the complete assignment, installed engineering/scope/HishaFramework skills, K1007-014A/014B assignments, final reports, progress, identity/science/schema contracts and their verification evidence. Inspect relevant existing code, migrations, loader, simulation, generation and tests. Record branch/HEAD, full tracked/untracked/staged status, SDK version/prefix, migration hashes, NASA pins, authorized DB identity, current observed/synthetic/planet/moon/orbit counts, baseline Debug/Release/integration results, and existing faults. Create `assignment-progress.md` with individually verifiable cases **before code changes**. Never disguise a pre-existing failure.

**REQ-014-002 — Dependency and compatibility design.** Document existing V010/V011 system/planet/moon identities and completion stages, observed-vs-generated boundaries, orbit reference frames, hierarchical parent resolution, loader and rebuild entry points. Define a separate asteroid-stage policy/seed/config identity, canonical content, explicit zero/deferred outcomes, batch checkpoint and safe v1/v2 compatibility. Describe how existing synthetic systems are populated with asteroid fields *without rebuilding or changing their previous scientific records*. Record approval gates before any potentially destructive change.

**REQ-014-003 — Scientific field policy.** Document bounded 0–15 fields per eligible system, occurrence/count distribution, orbital placement constraints, resource pocket distributions, 10–50 mineable nodes for each successfully populated field, and reason codes for zero/trimmed/deferred outcomes. Distinguish a **field's heliocentric/barycentric orbit** from its radial/azimuthal thickness and internal node distribution. Support nonzero eccentricity, inclination, semimajor axis, width and angular extent where physically appropriate; avoid unphysical orbit intersections, close approaches, unstable planetary zones and stellar collision regions. Use conservative, documented stability/clearance approximations, not an N-body stability claim. Allow fields around single stars, circumstellar binary components (S-type) and circumbinary barycenters (P-type) where stable. An observed system with insufficient scientific host/orbit inputs may be explicitly deferred, not fabricated. Specify how resource pocket types/abundances relate to host environment without claiming measured mineral composition.

## 2. Pure generation and canonical identities

**REQ-014-004 — Pure deterministic asteroid generator.** Implement a testable C++20 core with no database/network/wall-clock/global RNG dependency. Inputs are stable system/host identifiers, validated scientific host/orbit data, explicit constants, policy version and seed. Generate stable field keys, elliptical-zone definitions, pockets and initial node identities/positions/resources. Derive independent per-system/field/pocket/node RNG streams using stable domain separation; do not use `std::hash`, SQL IDs, target count, batch size, processing order or scheduling. Hash canonical definitions and explicit zero/rejection/defer decisions, excluding DB IDs and runtime mutable state. Use bounded candidate attempts and memory proportional to the current batch.

**REQ-014-005 — Physical and game-rule validation.** Enforce field count 0–15, per-populated-field node count 10–50, valid positive masses/distances, finite elements, ellipse bounds, stable host hierarchy, non-colliding orbit envelopes, deterministic pocket containment, node uniqueness and resource quantity limits. Avoid equating a belt with 10–50 total physical asteroids: these are **gameplay mineable nodes**, a sparse representation of a larger region. Make unsupported configurations explicit with machine-readable reason codes. Ensure no-planet systems and close binaries have permanent positive/negative fixtures.

## 3. Persistence, rebuild and runtime state

**REQ-014-006 — Additive schema and guarded asteroid completion.** Add the next available versioned migration after inspecting the real migration inventory. Implement an explicit asteroid preview/apply CLI or documented extension to existing generation tools. Preview must be nonmutating; writes require an approval hash derived from the exact candidate batch and must fail closed for wrong DB, schema, observed pins, V010/V011 identity, changed seed/policy, mismatched checkpoint, duplicate keys and unsafe adoption. Persist field definitions, pockets, initial node definitions, provenance, orbital decisions, canonical hashes, reason-coded zero/deferred results and atomic per-batch completion checkpoints. Use HishaFramework database contracts and thread-bound connections. Resume after crash, rollback partial batches, reconcile uncertain commits, refuse unsafe overwrites and guarantee identical reruns make zero writes.

**REQ-014-007 — Mutable mining state separated from definitions.** Design and implement the **minimum runtime persistence and service/API** necessary to demonstrate mining depletion and respawn without changing canonical generated field/pocket/node definitions. A node has bounded available quantity, a depleted/available state, deterministic or explicitly versioned respawn policy, and a durable next-eligible time or equivalent game-time scheduling. Depletion must be atomic, reject invalid/negative/overdrawn amounts, and be safe under concurrent attempts. Respawn must not duplicate nodes or alter the field's immutable identity; it restores or reactivates a defined node under a clear policy, with idempotent retries and time-source/game-uptime semantics. Explicitly distinguish rebuild/reseed of the pre-LIVE world from normal runtime persistence. No mining inventory, rewards or gameplay networking.

**REQ-014-008 — Simulation and loader integration.** Represent field orbital anchors and node positions in the correct existing system/barycenter/stellar reference frame. If fields are stored as non-`celestial_bodies` data, provide a bounded query/projection and position evaluator rather than inventing inappropriate body types. Validate representative positions at t=0, 2 years + 14 days + 23 minutes, and long/edge timestamps; use consistent units/epoch and safe overflow behavior. Do not eagerly load all fields or nodes across the universe. A system with zero planets, zero belts, binary stars, deferred host or depleted nodes must remain loadable.

**REQ-014-009 — One-command rebuild and explicit completion on existing DB.** Extend `tests/rebuild-dev-db.sh` (or a versioned wrapper) so the authorized local clean rebuild runs pinned observed stages → V010 expansion → V011 planetary/moon completion → new asteroid completion → validation, with configurable total systems, batch size, seeds and policies. Validate all inputs before destructive operations. Also support applying the asteroid completion stage to a previously populated V011 database without wiping it. Retain source pin checks and no network requirement when the snapshot is available. Run **two independent clean full rebuilds** at a manageable synthetic-populated scale and compare canonical field/pocket/node definitions, prior science and representative positions; mutable runtime test actions must not contaminate rebuild comparisons.

## 4. Verification and scalability

**REQ-014-010 — Permanent scientific, negative and concurrency tests.** Add C++/CTest, CLI and actual MariaDB regression tests for 0/15 fields, 10/50 node boundaries, stable pocket containment, single/S/P host frames, no planets, narrow/unstable zones, eccentric orbits, overlapping envelopes, NaN/Inf/invalid constants, duplicate keys, missing hosts/FK failures, wrong policy/seed/approval, altered V010/V011 state, idempotence, interrupted transaction, resume, concurrent apply, atomic depletion/overdraw and respawn/idempotence. Assert real CLI exits and relevant diagnostics. Keep existing tests unchanged unless a narrowly documented legitimate correction is necessary.

**REQ-014-011 — Scale and invariance.** Run pure generation at 101, 1,000, 10,000 and 100,000 systems where feasible, using batch sizes 1, 7, 64 and a realistic additional size for prefix equality. Verify the first N canonical definitions are byte-identical when expanding N→M, including planetless and binary hosts. Run real MariaDB clean baseline at 101 and a synthetic-populated >101 target; aim for ~1,000 synthetic systems and optionally 10,000 if practical, without sacrificing full acceptance. Record exact counts of systems evaluated, fields, pockets, nodes, zero/deferred reasons, runtime, RSS, disk/row growth, transactions and index/query plans. Test bounded server/field loading. Never use pure-only 100k as proof of 100k DB throughput; do not claim a million-system run.

**REQ-014-012 — Full preservation and acceptance audit.** Execute full Debug and Release CTest, real DB integration/constraints, fault/restart/concurrency, loader/propagation, two clean rebuilds, canonical comparisons, `git diff --check`, full tracked/untracked/staged review and credential audit. Verify original observed 101/NASA/211 activated orbits/two deferrals/617 moons and all V010/V011 synthetic hashes/ledgers remain unchanged. Record exact commands, exits, failures/fixes, and explicit unverified limits. No staging or committing.

**REQ-014-013 — Project standard and final handoff.** Update `AGENTS.md` only as necessary to add the asteroid-stage compositional-completeness rule and immutable-definition/mutable-state boundary. Produce an owner-facing `final-report.md` with observed/synthetic evaluated counts, single/S/P coverage, field/pocket/node totals and distributions, zeros/deferrals, resource and respawn policy, scientific limitations, test/rebuild evidence, measured performance and unverified capacity. Mark every mandatory case VERIFIED, FAILED or BLOCKED accurately; no self-waivers. End **STOP — AWAITING OWNER REVIEW**.

## 5. Execution phases

1. **Phase 0 — Audit/preflight:** Baselines, requirements register, existing schema/science, compatible stage design. No implementation before register.
2. **Phase 1 — Scientific policy and pure generation:** Versioned orbital-zone/pocket/node model, deterministic identity, permanent offline tests.
3. **Phase 2 — Schema and transactional completion:** Additive migration, preview/apply, batch ledger, safe resume/idempotence, live DB tests.
4. **Phase 3 — Runtime state and simulation:** Atomic depletion/respawn, bounded loader and orbital position verification.
5. **Phase 4 — Rebuild and scale acceptance:** Two independent clean full rebuilds, all tests, hash/preservation checks, progressive scale evidence.
6. **Phase 5 — Audit and handoff:** Reconcile every requirement, review diff/security/protected inputs, report and STOP.

Proceed autonomously through authorized phases. Stop only for a genuine owner gate, potential irreversible alteration to protected scientific data, or a blocker that cannot be safely resolved. Update `assignment-progress.md` after each meaningful verified milestone, before compaction and before long-running tests. Record the next exact command and outstanding requirement IDs for interruption recovery. Never mark unexecuted checks VERIFIED.

## 6. Mandatory deliverables

Place under `assignments/K1007-014/`:

- `assignment.md` — this owner-authorized specification, unchanged.
- `assignment-progress.md` — granular requirement register, decisions and resume checkpoints.
- `generation-dependency-and-compatibility.md` — V010/V011 and observed science boundaries, stage composition.
- `asteroid-generation-policy.md` — orbital geometry, binary stability, pocket/resource/node distribution and reasons.
- `schema-and-apply-contract.md` — migration, identity, transactions, checkpoints, conflict and resume behavior.
- `mining-state-and-respawn-contract.md` — immutable vs mutable data, atomic depletion, scheduling and concurrency.
- `evidence/preflight.md` — repository, SDK, DB, source pins and baseline tests.
- `evidence/pure-generation.md` — deterministic/scientific/negative and scale tests.
- `evidence/database-acceptance.md` — real DB schema/apply/fault/concurrency acceptance.
- `evidence/mining-and-simulation.md` — depletion/respawn and position/loader checks.
- `evidence/rebuild-comparison.md` — independent clean rebuilds and canonical comparisons.
- `evidence/verification.md` — full suites, scope/security/preservation and measured limits.
- `final-report.md` — evidence-backed owner review and exact unresolved limitations.

Implementation belongs in appropriate existing `src/`, `tests/` and new `migrations/` versions. Keep repository root clean; do not overwrite prior assignment artifacts.

## 7. Completion criterion

**PASS only when** every eligible system is explicitly evaluated, deterministic elliptical asteroid fields/resource pockets/10–50 initial mineable nodes per populated belt are actually persisted, binary/planetless handling is defensible, depletion/respawn is safely demonstrated, the versioned stage is resumable/idempotent, two clean full rebuilds match, required real MariaDB/Debug/Release acceptance passes, and all earlier scientific identities/hashes are preserved. A design document, star-only test, pure-only benchmark or unverified runtime state is **not** a PASS. Report INCOMPLETE/BLOCKED when warranted. Do not stage or commit. **STOP — AWAITING OWNER REVIEW**.
