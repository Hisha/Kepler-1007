# K1007-013 — Deterministic Moon Generation and Planetary-System Completion

**Project:** Kepler-1007 (C++20 / HishaFramework / MariaDB)
**Install as:** `assignments/K1007-013/assignment.md`
**Repository:** `~/git/Kepler-1007`
**Milestone:** Add physically constrained, deterministic *procedural moons* to the established star/planet universe and integrate them into the existing Keplerian simulation. Asteroid belts are a separate later assignment.

## 0. Authority, science, and scope

Read `AGENTS.md`, the applicable installed HishaFramework, engineering-discipline and scope-discipline skills, and the contracts, decisions, progress, and final reports from K1007-003 through K1007-012. Inspect actual code, migrations, data and SDK interfaces before implementation. Treat the current K1007-012 scientific activation state as the baseline: 213 orbital drafts, 211 activated planetary orbits, and 2 documented circumbinary deferrals. Verify rather than blindly assume these counts.

**Pre-LIVE rule:** All local development database contents are disposable. The owner authorizes clean rebuilds of **only** the existing local `kepler1007` database as necessary. Do not create another test database. All generated content and resulting active simulation state must be reconstructible from retained versioned inputs, pinned snapshot, explicit deterministic generation rules and seeds, and implemented scripts. Never rely on manually inserted database records or wall-clock randomness.

**Previously agreed generation limits:** 0–20 moons per planet, including zero. Small rocky planets (Mercury-like) should not acquire implausibly large moon populations; giant planets may approach the upper limit where physically defensible. Planet systems have 0–10/15 planets under earlier universe-generation design, but **this assignment does not create additional planets**. Existing observed NASA planets and their orbital solutions remain authoritative. Asteroid belts/fields, mining nodes, and respawn are **out of scope** for K1007-013.

**Scientific policy:** Observed (P0) → justified derived (P1) → explicitly labeled/configurable approximation (P2) → documented defer (P3). Preserve NASA source observations, source/provenance and warnings. When mass, radius, host hierarchy or orbital constraints are uncertain, use defensible bounded assumptions with recorded provenance, or skip that planet and move on. Never block the whole generation because some systems lack adequate inputs. Never silently turn an assumed property into an observed one.

**Not authorized:** V009 asteroid-field/membership generation unless an existing V009 is specifically unrelated and required for compatibility; adding planets or stars, changing existing observed orbits, silently fixing the two circumbinary deferrals, ship movement, combat, economy, mining, Docker, remote/production databases, unrelated refactors, or staging/committing. Do not edit the historical V001–V008 migration contents or protected NASA snapshots. New additive migrations use the next free version after inspecting the actual tree.

## 1. Required outcomes

### REQ-013-001 — Preflight and preserved baseline
Inventory HEAD, branch, complete tracked/untracked status, migration hashes and current version, pinned NASA snapshot hash, installed HishaFramework SDK, existing moon/body/orbit schema, current `celestial_bodies` and `orbits` content, current rebuild pipeline, server loader, simulation time and parent-child propagation. Run existing Debug/Release and applicable real-MariaDB baselines; record actual exits, counts and pre-existing failures. Confirm exact local DB target before any rebuild. Do not overwrite previous assignment evidence.

### REQ-013-002 — Explicit moon-generation contract
Write a deterministic policy with tunable versioned configuration and stable seed. Define:
- Selection of eligible *existing* planets; never generate moons for unbound, excluded or deferred planets.
- Moon count 0–20 with physically motivated dependence on parent mass/radius/type and available stable orbital space. Zero is a valid and expected result.
- Mass/radius/density estimation and uncertainty tiers when NASA parent attributes are incomplete; do not manufacture observations.
- Plausible moon mass/radius and mass ratio; avoid generating moons larger or more massive than physically reasonable relative to the host without a documented defensible exception.
- Parent-relative Keplerian elliptical orbits, realistic periapsis clearance, Roche-limit avoidance, Hill-sphere stability margins, non-crossing or appropriately separated sibling moon orbits, bounded eccentricity and inclination, and physically coherent periods/μ.
- Special handling or explicit deferral for close-in planets, stellar/binary perturbations, ambiguous host/barycenter or insufficient mass information.
- Reproducible orientation, phase, reference frame, epoch and time scale consistent with K1007-008/K1007-012. Synthetic phase is permitted when explicitly tagged as procedural, not falsely attributed to NASA.
- Deterministic identifiers, ordering and naming distinct from NASA names. Define canonical hash and versioned provenance.
Document all thresholds, assumptions, limitations and acceptance tolerances. Avoid hard-coded unrealistic universal moon counts.

### REQ-013-003 — Pure deterministic generation engine
Implement the generation and validation core as testable C++20 logic independent of database access. Same pinned input + policy version + seed must yield byte-equivalent canonical moon definitions across runs, independent of row IDs, SQL iteration order, thread scheduling and wall clock. Separate candidate generation from final eligibility/validation; retry within a documented bounded deterministic budget, otherwise record the failure and continue to next planet. Never create bodies from incomplete or invalid values merely to hit a count.

### REQ-013-004 — Provenance, schema and identity
Inspect the actual V001–V008 schema first. Reuse existing `celestial_bodies`, `orbits`, `generation_runs` and provenance tables where their contracts genuinely fit; add the smallest additive migration(s) if required for moon-specific physical attributes, origin, stable IDs, parent association or warnings. No modification to previously applied migration files. Preserve relational integrity, uniqueness, parent/child references and source provenance. Clearly distinguish observed planets, synthetic moons and scientific warnings. Prevent collisions and duplicate moons on rerun.

### REQ-013-005 — Offline preview and guarded apply
Provide a CLI with non-mutating preview as the default, showing per-system/per-planet moon counts, skipped planets and reason codes, physical checks and canonical hashes. Applying must be explicit and target-guarded to the authorized local `kepler1007` DB, verify the expected pinned snapshot/config/seed/baseline state, and run through actual HishaFramework-backed persistence. Enforce transaction safety, idempotent reapply, conflict refusal, rollback/recovery and no writes to NASA source tables or existing observed planet orbits. Existing moon records must not be silently overwritten by a changed policy or seed. Follow SDK thread-bound connection rules.

### REQ-013-006 — Keplerian simulation integration
Load generated moons through the existing dedicated-server active-orbit path. Ensure a moon orbits its parent planet, while the planet orbits its star or barycenter; calculate absolute moon positions using correct hierarchical transforms and consistent units/time/frame. Preserve existing 211 activated planetary orbits and previously deferred circumbinary cases. Test multiple timestamps including the existing 2 years + 14 days + 23 minutes uptime case, high eccentricity bounds, parent motion and repeatability. No N-body substitution or circular-only shortcut. Server startup must handle systems with zero moons and deferred parents.

### REQ-013-007 — Scientific and negative verification
Add permanent tests for count bounds, zero-moon planets, rocky-vs-giant scaling, small-parent restrictions, mass/radius assumptions, Hill/Roche/periapsis limits, orbital separation, invalid/NaN inputs, missing parent μ/mass, close-in worlds, binary hosts, missing/deferred parent, stable identity and seed reproducibility, changed config, duplicate apply, concurrency, interrupted transaction, foreign keys, NASA immutability, correct parent hierarchy and long-time propagation. Cover positive controls and failure cases with actual exit codes; distinguish pure/offline/fake tests from real MariaDB acceptance. Do not weaken existing assertions.

### REQ-013-008 — One-command pre-LIVE reconstruction
Extend the established `tests/rebuild-dev-db.sh` pipeline (or its documented versioned wrapper) to reproduce the K1007-012 activated planetary baseline **and** the new moon generation/apply from an empty local `kepler1007` database. No manual SQL and no network required when the retained snapshot is available. The script must fail closed on mismatched input hashes, seed, policy or schema; avoid unapproved implicit changes to active planet orbits. Perform at least **two independent clean rebuilds** and compare canonical scientific moon data, parent relationships and propagated positions, excluding only non-semantic IDs/timestamps.

### REQ-013-009 — Complete evidence and verification
Run Debug/Release CTest, all relevant existing tests, new offline tests, actual MariaDB migration/constraint/persistence tests, server load and long-time propagation checks. Capture exact commands, exit codes, durations, row counts, per-system distributions, generated/skipped counts, canonical comparison hashes, and any failures/fixes. Confirm existing 211 planetary active orbits remain unchanged and NASA observation/snapshot/migration hashes preserved. Audit `git diff --check`, tracked/untracked scope, credential leaks and staged changes. Do not stage or commit.

### REQ-013-010 — Owner report and stop
Produce a report with actual number of systems/planets considered, eligible/skipped planets, moons generated and activated, 0-moon planets, per-system distribution, warnings/deferrals, physical validation, reproducibility and simulation acceptance. Report limitations candidly (e.g. heuristic moon populations are gameplay-oriented procedural content, not predictions of undiscovered real moons). Distinguish a successful tested implementation from any blocked acceptance. STOP for owner review. Do not start asteroid generation.

## 2. Execution phases

**Phase 0 — Preflight:** Inspect scientific rules, schema, server, current state and baseline tests. Create a granular requirement register in `assignment-progress.md`.

**Phase 1 — Scientific design:** Document configurable moon population and orbital-stability policy, stable identity, assumptions, exclusions and acceptance thresholds. Implement deterministic preview and validate on representative rocky, giant, close-in and binary systems.

**Phase 2 — Schema and persistence:** Minimal additive schema changes if required; explicit guarded real-DB apply with idempotence, conflicts, rollback, provenance and permanent tests.

**Phase 3 — Simulation integration:** Correct parent-child Keplerian hierarchy and server consumption; long-uptime, zero-moon and invalid-parent tests.

**Phase 4 — Rebuild and acceptance:** Run actual MariaDB acceptance, Debug/Release suites and two independent clean rebuilds; compare scientific-content and position hashes; fix in-scope defects.

**Phase 5 — Handoff:** Reconcile every requirement, document actual results, scope/protected-source audit, remaining scientific caveats and STOP.

## 3. Required deliverables

Create and maintain:
- `assignments/K1007-013/assignment.md` — owner assignment, unchanged.
- `assignments/K1007-013/assignment-progress.md` — granular requirement/case register.
- `assignments/K1007-013/evidence/preflight.md` — actual repo/DB/science baseline.
- `assignments/K1007-013/moon-generation-policy.md` — physical and procedural model, configurable limits, approximations and exclusion codes.
- `assignments/K1007-013/schema-and-identity-contract.md` — schema decisions, natural keys and provenance.
- `assignments/K1007-013/evidence/generation-preview.md` — counts, samples, distribution and deterministic checks.
- `assignments/K1007-013/evidence/database-acceptance.md` — real MariaDB migration/apply/fault results.
- `assignments/K1007-013/evidence/simulation-acceptance.md` — parent hierarchy and propagation results.
- `assignments/K1007-013/evidence/rebuild-comparison.md` — two clean rebuilds and canonical comparisons.
- `assignments/K1007-013/evidence/verification.md` — Debug/Release, scope and protected-input audit.
- `assignments/K1007-013/final-report.md` — owner handoff and exact outstanding gaps.

Keep code in existing appropriate `src/`, `tests/`, `migrations/` (new versions only) and supporting scripts. Do not clutter repository root. Do not overwrite earlier assignment artifacts.

## 4. Completion standard

A valid outcome is a *physically constrained, reproducible population*, not a particular moon count. Do not fabricate moons to meet an arbitrary total. Missing or questionable planetary data must be recorded and skipped/approximated under the established P0–P3 rules **without stopping the whole pipeline**. A test not actually executed is not PASS. Report COMPLETE only when all mandatory checks have evidence; otherwise report precise BLOCKED/INCOMPLETE items. End with **STOP — AWAITING OWNER REVIEW**.

## 5. OpenCode kickoff

Read and execute `assignments/K1007-013/assignment.md`. Use the existing pre-LIVE, rebuildable local `kepler1007` database; do not create another database. Implement deterministic, physically constrained procedural moons (0–20 per planet), with small rocky planets having few or none and giants allowed more when stable. Preserve the 211 active planetary orbits and two deferred circumbinary cases. Document questionable/missing data, apply justified flagged approximations where possible, skip invalid candidates, and continue processing other systems. Implement actual HishaFramework-backed persistence, hierarchical Keplerian server integration, permanent offline/real-MariaDB tests and two independent clean rebuild comparisons. No asteroid fields, new planets or unrelated gameplay. Maintain `assignment-progress.md` and evidence, do not stage or commit, and STOP for owner review.
