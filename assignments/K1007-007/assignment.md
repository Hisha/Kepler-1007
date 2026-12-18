# K1007-007 — Catalog Eligibility and Orbital Completion Core

**Project:** Kepler-1007  
**Assignment type:** Bounded C++20 implementation, offline/read-only; no live persistence  
**Repository:** `~/git/Kepler-1007`  
**Target directory:** `assignments/K1007-007/`  
**Authorization:** Implement the first independently testable slice of the K1007-006 approved architecture. Stop for owner review before any database migration, write, or broader generator work.

## 0. Authority and preflight

Read `AGENTS.md`, applicable project/SDK skills, K1007-006 `assignment.md`, `assignment-progress.md`, `architecture-proposal.md`, `data-gap-analysis.md`, `schema-review.md`, `generation-rules.md`, `reference-frame-and-provenance.md`, `implementation-roadmap.md`, `final-report.md`, and revision verification evidence. Read K1007-003 through K1007-005 contracts as needed. Verify actual source interfaces and migration definitions; do not rely on design prose where code differs.

Record branch, HEAD, git status, existing untracked files, SDK version, compiler/CMake environment, current test baseline, and pinned NASA snapshot identity. Preserve unrelated work. If unexpected changes affect the scope or prerequisite verification fails, STOP and report rather than silently repairing. Keep progress and evidence in `assignments/K1007-007/`.

**Owner-approved K1007-006 decisions are binding:** OD-1–OD-8 and OQ-1–OQ-6. In particular, asteroid belt membership will eventually use `belt_members`; orbital provenance `orbit_element_provenance`; eligibility `catalog_eligibility`; hierarchical stellar support is phased; default epoch anchor is configurable BJD 2450000.0 with explicit time-scale semantics; generated companions use internal names; ineligible systems are excluded from playable orbital completion but raw observations remain intact.

## 1. Authorized scope and prohibitions

**Authorized:** add minimal pure C++20 generation/selection/completion components and isolated automated tests; adjust CMake/test wiring only as required; add K1007-007 documentation and evidence. Use existing pinned local snapshot and fixtures, without NASA network acquisition. Read-only database inspection is permitted if required and credentials are already configured; prefer offline fixtures for tests.

**NOT authorized:** modifying live or test database contents; running migrations; adding migration SQL files or seed DML; altering imported NASA observations; reimporting catalog; changing production server startup or runtime behavior; adding persistence/store writes, `--apply`, or an admin command capable of writes; generating companions, new planets, moons, belts, or asteroids; implementing warp, propagation, mining, respawn, or N-body integration; staging or committing; changing completed assignment files. Do not create a persistent cache or modify source data as a side effect of read-only tests. If schema/API changes prove necessary, document the proposed change and STOP at the gate.

## 2. Stable requirements

### REQ-007-001 — Eligibility and deterministic selection
Implement a pure, explicit catalog eligibility evaluator separate from orbital completion. Require a defensible observed or scientifically derived host-star mass under documented, conservative rules. Never substitute an arbitrary 1 M☉ mass. Missing or inadequate inputs yield an explicit ineligible decision with stable reason codes; do not delete records. Selection must be deterministic given a canonical input set, versioned policy, and seed. Support future catalogs beyond 101 systems; no hardcoded 101 limit. Define handling of duplicates, invalid inputs, missing IDs, and stable sort order. Selection and eligibility should be independently testable.

### REQ-007-002 — Offline observational input contract
Create a narrowly scoped, testable input adapter or normalized DTO using the actual pinned K1007-004 snapshot/observational schema. Preserve original NASA values, units, source identifiers, and uncertainty where present. Distinguish missing, malformed, observed, derived, estimated, and generated values. Do not silently interpret absent information as zero. Do not acquire fresh NASA data.

### REQ-007-003 — Pure orbital completion
For eligible observed planets, produce complete *draft* orbital elements without database writes. Preserve observed orbital values; derive missing quantities from defensible available observations; use deterministic generated assumptions only for genuinely unconstrained elements. Use explicit units, formulas, parent mass / gravitational-parameter hierarchy, and validity checks. For missing eccentricity, `e=0` is a generated assumption, not a measurement; for circular orbits use a canonical periapsis convention. Do not imply period alone determines orbital phase. For missing host mass, fail eligibility rather than using the old solar-mass placeholder.

### REQ-007-004 — Frames and orbital phase
Model observational sky-plane inclination separately from system-reference-plane inclination. Kepler-1007 b's observed near-90° transit inclination must not become a nearly polar *mutual* inclination. Preserve observed inclination semantics and mark unconstrained ascending node Ω as generated. Make the BJD 2450000.0 default anchor configurable, define time scale, game-time-zero conversion, epoch and angle normalization, and handle absent/incompatible periapsis timing by deterministic phase generation. Do not invent observed Ω, ω, M0, or epochs.

### REQ-007-005 — Per-property provenance
Each draft stellar-mass eligibility decision and orbital element must carry machine-readable provenance: observed / derived / estimated / generated as appropriate; source observation ID(s) or input keys; reference frame; assumption/method; uncertainty when supportable; generator/config version and seed context. Mixed-source orbits must never be labeled wholly observed. Use an in-memory data contract suitable for the *approved future* `orbit_element_provenance` and `catalog_eligibility` tables, but do not create those tables in this assignment.

### REQ-007-006 — Determinism and purity
Same canonical inputs, configuration, seed, and algorithm version must produce byte-equivalent canonical results, independent of input iteration order. No global RNG, wall-clock dependence, locale-sensitive formatting, hidden I/O, or unordered-container iteration in persisted-output ordering. Define explicit deterministic sub-seeds and failure behavior. Keep the computation independent of database access and server startup.

### REQ-007-007 — Validation and fail-closed behavior
Validate numeric finiteness, physical ranges, units, parent/body relationships, gravitational parameter, epoch, angle conventions, and mutually inconsistent observations. Preserve and flag conflicting NASA values; do not overwrite them to make validation pass. Reject or flag uncompletable drafts with clear reason codes. Analytic orbital screening is not a claim of N-body stability.

### REQ-007-008 — Focused integration and compatibility
Follow existing C++20/CMake/CTest conventions, SDK compatibility, and repository boundaries. Keep existing dedicated-server and importer behavior unchanged. Avoid premature abstraction for multi-star generation, belt membership, migrations, and persistence. Define interfaces that can accommodate those future phases without implementing them now.

### REQ-007-009 — Tests and reproducible evidence
Add permanent positive, negative, boundary, and deterministic regression tests. Cover observed vs generated eccentricity, 89.94° sky-plane inclination, unknown Ω, timing-present vs timing-absent phase, zero/invalid/missing host mass, mixed provenance, shuffled-input determinism, duplicate identifiers, bad units, malformed values, and failure/skip reasons. Exercise real pinned-snapshot fixture(s) in an offline read-only test or deterministic CLI harness where practical; explicitly distinguish fixture, snapshot, and live DB evidence. Verify expected current-catalog eligibility behavior against the actual source: the K1007-006 design predicts 213 eligible planet-orbit drafts and 2 excluded host-mass cases, but treat these as *hypotheses to test*, not hardcoded passing assertions if source inspection reveals different justified outcomes. Run Debug and Release CTest, with Release checks not dependent on `assert`.

### REQ-007-010 — Documentation and approval gate
Maintain `assignments/K1007-007/assignment-progress.md` with requirement-level status and exact evidence; add a design-to-implementation mapping and any deviations from K1007-006. Produce `final-report.md` with actual commands, results, changed files, tests, limitations, unresolved decisions, and precise next-phase proposal. No commit, staging, migration, DB write, or next-phase implementation. STOP for owner review.

## 3. Implementation phases

**Phase 0 — Preflight:** inspect all authority documents, repository, actual interfaces, snapshot, and tests; record baseline and requirement register before edits. Stop on conflict.

**Phase 1 — Contract design:** specify DTOs, eligibility reasons, orbital draft/provenance representation, units, frame/epoch conventions, canonical serialization, and pure APIs. Compare against existing schema and K1007-006 approved design. Record deviations; if a material design decision is unresolved, STOP for owner decision before implementation.

**Phase 2 — Eligibility and selection:** implement REQ-007-001/002 and unit tests, including deterministic ordering and exclusion reasons. No DB writes.

**Phase 3 — Orbital completion core:** implement REQ-007-003 through 007 and focused tests. No new-body generation or persistence.

**Phase 4 — Verification:** execute clean Debug/Release builds and CTest; run snapshot-backed read-only acceptance when feasible; verify no changes to NASA source artifacts or DB; inspect `git status`, all tracked and untracked files, diff, and `git diff --check`. Record actual evidence; do not claim unrun tests passed.

**Phase 5 — Final report and STOP:** deliver evidence and exact next-slice proposal. No staging, commit, migrations, or implementation of further generator phases.

## 4. Deliverables

Under `assignments/K1007-007/`:
- `assignment.md` — this authorization, copied verbatim into the repo.
- `assignment-progress.md` — requirement register, phased activity, decisions, test evidence links.
- `contracts.md` — normalized inputs, eligibility outputs, orbital drafts, per-property provenance, frame/epoch semantics, and canonical determinism contract.
- `evidence/preflight.md` — baseline, snapshot identity, scope inventory.
- `evidence/verification.md` — actual Debug/Release tests, determinism and snapshot results, repository/DB safety checks.
- `final-report.md` — requirement coverage, changed files, deviations, blockers, remaining gates.

Production code and test files may be added only as necessary to meet REQ-007-001 through REQ-007-009; list every such file in the final report. If test fixtures or scripts are created, keep them in appropriate repository test locations and document their provenance.

## 5. Completion criteria

All REQ-007-001 through REQ-007-010 independently VERIFIED by actual evidence, all existing tests still pass in Debug and Release, no unauthorized changes or database writes, and no open material design blocker. Otherwise report INCOMPLETE/BLOCKED with exact IDs. The expected terminal state is:

**K1007-007 INITIAL CORE DELIVERED — AWAITING OWNER REVIEW. NO PERSISTENCE AUTHORIZED.**

## 6. Suggested OpenCode kickoff

Read and execute `assignments/K1007-007/assignment.md`. This is a bounded first implementation of K1007-006's approved design: pure catalog eligibility/selection and orbital-completion drafts with durable-ready provenance contracts and offline tests. First inspect the actual repository and K1007-006 documents, record baseline, and maintain `assignment-progress.md`. Do not run migrations, write to any database, change the server startup path, generate additional bodies, stage, or commit. Run Debug/Release verification, deliver a final report, and STOP for owner review.
