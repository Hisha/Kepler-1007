# K1007-012 — Reviewed Orbital Activation and Simulation Integration

**Project:** Kepler-1007
**Install as:** `assignments/K1007-012/assignment.md`
**Repository:** `~/git/Kepler-1007`

## Authority and limits

Read `AGENTS.md`, installed HishaFramework and engineering-discipline skills, K1007-008 scientific frame/epoch audit, K1007-009 approved hybrid C policy, and K1007-010/011 persistence, reconstruction, and final acceptance evidence. Actual source and installed SDK contracts are authoritative.

**Pre-LIVE policy:** The existing local `kepler1007` development database may be dropped and rebuilt as needed. Do not create a second test database. All database contents, including review decisions and activated orbits, must be reproducible from retained inputs and versioned, deterministic processes. Preserve NASA snapshots, migrations and previous assignment evidence.

**Scientific boundaries:** P0 coherent observed, P1 justified derived, P2 explicitly flagged approximate (config-disableable), P3 deferred. Preserve OD-1–OD-5, mixed-source warnings, the three unresolved μ diagnostics, sky-vs-system-plane distinction, 3-1-3 frame, epoch/time-scale assumptions, and the rule that period alone cannot determine absolute phase. Do not fabricate missing scientific elements. **213 stored drafts does not mean 213 approved or activatable orbits.**

Authorized: focused review/activation implementation, necessary new migration versions (never edit previously applied migrations), live MariaDB tests on the local development database, simulation-loader integration, Debug/Release tests, repeated rebuilds. Not authorized: automatic blanket approval, modifying NASA observations/snapshot, new moons/planets/asteroids, V009 asteroid work, unrelated server/gameplay changes, Docker, remote DB changes, or git stage/commit.

## Requirements

**REQ-012-001 — Preflight.** Record full Git status/HEAD, migrations/checksums, pinned NASA snapshot hash, SDK, Debug/Release and real-DB baselines, current `orbit_solutions` and `orbits` state, and actual server/loader/orbit APIs. Preserve existing tracked and untracked work.

**REQ-012-002 — Scientific eligibility.** Produce a deterministic per-candidate classification (`activatable`, `review_required`, `deferred`, `rejected`) with reason codes. Validate required orbital elements, finite/range checks, μ, phase, epoch, reference frame, parent/body binding, provenance, P2 policy and lifecycle. P3 never activates. Explicitly cover Kepler-1007 b and three unresolved μ cases. Warnings do not automatically equal gameplay exclusion.

**REQ-012-003 — Explicit reproducible review.** Implement a versioned review manifest keyed by stable canonical solution identity, snapshot/config/policy hashes and expected content hash; record approve/reject/defer decisions and rationale. Default is dry-run. Do not approve all drafts automatically. If owner scientific decisions are required, generate a candidate review report and STOP for approval instead of inventing decisions. A fresh rebuild must replay authorized decisions without relying on auto-increment IDs or manual SQL.

**REQ-012-004 — Gated transactional activation.** Explicit CLI flag, matching approved manifest and database identity required before writes. Lock/check target and solution state, reject stale hashes and reviewed/manual conflicts, insert/reconcile only approved eligible active `orbits`, enforce idempotence, rollback and concurrency. Preserve NASA originals. Document solution-to-orbit provenance. Add a new migration only if required; preserve V001–V008 checksums.

**REQ-012-005 — Body and frame mapping.** Reconcile nullable `orbit_solutions.system_id`, subject keys, `celestial_bodies`, parent/barycenter and `orbits` constraints. Do not invent bodies or reinterpret observed sky inclination as synthetic orientation to force activation. Missing identity, phase or frame data must block that candidate with a diagnostic. Preserve binary/barycenter support.

**REQ-012-006 — Simulation consumption.** Wire the actual HishaFramework-backed active-orbit read path into the existing dedicated server loader and Keplerian propagation where needed. Test correct parent hierarchy, zero/partial valid active-orbit startup, invalid references, and positions across timestamps including 2 years + 14 days + 23 minutes uptime. No automatic activation on startup and no N-body/circular shortcut.

**REQ-012-007 — Permanent tests.** Cover P0/P1, P2 allowed/disabled, P3 refused, missing phase/epoch, frame confusion, unresolved μ, absent/duplicate parent/body, wrong DB, stale manifest, absent authorization, repeated activation, manual conflict, rollback at write boundaries, concurrency with thread-bound connections, NASA immutability, server loading and long-time numerical propagation. Clearly distinguish fake/offline tests from actual MariaDB.

**REQ-012-008 — Reconstruction.** Extend the K1007-011 one-command rebuild to replay *authorized* review and activation deterministically. Run two clean rebuilds of the same local `kepler1007` database and compare stable scientific content and propagated positions. If no owner-approved decisions exist, test preview/rejection and STOP at review gate; do not manufacture active orbits or claim activation acceptance.

**REQ-012-009 — Verification.** Run Debug and Release CTest, actual MariaDB integration, server/propagation tests, `git diff --check`, complete tracked/untracked scope audit, snapshot/migration hash checks and credential scan. Record exact commands, exits and observed counts. No stage/commit.

**REQ-012-010 — Final owner gate.** Report counts separately for 213 drafts, eligible, approved, activated, deferred and rejected. Identify actual scientific gaps, schema changes, failures and reconstruction results. STOP for owner scientific review if needed; otherwise STOP for owner acceptance. Do not start asteroid/moon generation.

## Phases

0. Preflight and requirements register.
1. Scientific classification and reproducible review manifest; STOP for owner decisions if needed.
2. Controlled transactional activation and body binding.
3. Dedicated-server loader and orbital propagation integration.
4. Permanent tests, live MariaDB acceptance, Debug/Release and two clean rebuild comparisons when approvals exist.
5. Final evidence, requirement reconciliation and owner handoff.

## Deliverables

Under `assignments/K1007-012/`: `assignment.md` (unchanged), `assignment-progress.md` (granular register), `evidence/preflight.md`, `scientific-activation-policy.md`, `review-candidates.md`, a versioned `review-manifest` (or clearly marked unapproved template), `activation-contract.md`, `evidence/activation-tests.md`, `evidence/simulation-tests.md`, `evidence/rebuild-comparison.md`, `final-report.md`.

Only necessary source/test/CMake/new-migration edits. Keep root clean and previous assignments untouched.

## Acceptance rule

Every activated orbit requires a reproducible approved decision, physically valid elements, correct body/parent binding and verified real-DB/server integration. **Zero activated orbits plus a complete owner-review package is an acceptable scientific STOP, but not full activation acceptance.** Never label unexecuted tests PASS.

## OpenCode kickoff

Read and execute `assignments/K1007-012/assignment.md`. The existing local `kepler1007` database is pre-LIVE, disposable and rebuildable; do not create a second test database. Build scientific eligibility and explicit replayable review, gated transactional activation, and dedicated-server Keplerian orbit consumption. Do not automatically approve all 213 drafts or invent missing phase/frame/body mappings. Run authorized offline/real-DB/Debug/Release tests, preserve NASA sources, maintain `assignment-progress.md`, and STOP for owner scientific review where required. Do not stage or commit.
