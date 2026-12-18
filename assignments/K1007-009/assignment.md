# K1007-009 — Orbital Persistence Architecture and Provenance Contracts

**Project:** Kepler-1007  
**Repository:** `~/git/Kepler-1007`  
**Target:** `assignments/K1007-009/assignment.md`  
**Authorization:** Owner-approved **design, investigation, and documentation only**. No persistence implementation or database mutation is authorized.

## 0. Authority and non-negotiable scope

Read `AGENTS.md`, applicable installed skills, K1007-003 schema documentation and migrations, K1007-004 importer/snapshot contracts, approved K1007-006 architecture and decisions, K1007-007 generation contracts and implementation, and K1007-008 scientific audit, frame/epoch convention, preview contract, source/tests, evidence, and final report. Inspect actual repository state; do not rely on claimed completion in reports without checking source and tests.

**Owner decision (binding): Hybrid orbital-data policy C.** Prefer internally coherent observational solutions; derive missing elements only when scientifically justified; permit explicitly flagged approximate fallback orbits only where needed and safe. Preserve original NASA observations unchanged. Preserve per-element provenance and scientific warnings. Do not silently combine incompatible sources or treat generated assumptions as measurements.

**Authorized:** read-only repository/schema/source/snapshot investigation; bounded offline analytical scripts if necessary; design documents, SQL *proposals as text*, interface specifications, migration plans, acceptance plans, and evidence **only inside** `assignments/K1007-009/`.

**Prohibited:** executing SQL migrations or schema/seed scripts; DB INSERT/UPDATE/DELETE/DDL or test DB mutations; writing to any live/test DB; editing migration files, C++ source, tests, CMake, configuration, importer, NASA snapshot, or earlier assignments; implementing a store, repository, CLI, or server integration; generating new bodies; network NASA reimport; changing server runtime; git add/stage/commit. Do not execute proposed SQL. Do not expose credentials. Preserve all tracked/untracked existing work.

If a scientifically material policy conflict or schema ambiguity cannot be resolved from approved decisions, document options and STOP for owner input rather than inventing policy.

## 1. Mandatory requirements

### REQ-009-001 — Independent preflight and baseline
Record branch/HEAD, full `git status --short` including untracked paths, existing migration versions and tables, installed SDK/toolchain where relevant, snapshot identity/hash, and protected-file inventory. Read actual source and design artifacts. Run existing offline Debug/Release CTest only if already configured and safe; otherwise document why not. No live database tests. Distinguish observed evidence from inherited claims.

### REQ-009-002 — Current-state schema and data-flow inventory
Trace NASA observation ingestion and normalization through selected catalog records, eligibility, completion DTOs, preview CLI, existing `orbit_rules`, and current database schema. Document relevant tables/columns/keys/FKs/indexes/constraints and their exact definitions from migration source. Identify what is already representable, what is missing, and what would conflict. Include observed-versus-generated identity and parent hierarchy, stellar/barycenter handling, game clock, deterministic generation metadata, and schema versioning. Do not assume table names or DTO fields without inspection.

### REQ-009-003 — Hybrid policy C as deterministic selection contract
Specify a reproducible, testable precedence policy for coherent observational solutions, physically justified derivations, and explicitly flagged approximate fallback. Define what constitutes a coherent solution (source identifiers, solution identity, uncertainties, parameter dependencies, epoch/time scale), how conflicting observations are retained, how mixed-source combinations are detected, and when to reject or defer rather than fabricate precision. Specify treatment of Kepler-1007 b and the three unresolved mismatch cases as diagnostic examples, using actual K1007-008 findings rather than invented numerical values. Preserve all original observations. Record scientific uncertainty and quality warnings separately from gameplay eligibility. Identify any owner decisions required.

### REQ-009-004 — Persistence model and provenance contracts
Propose relational contracts for: persisted orbital element sets and reference frame/epoch; per-element observed/derived/estimated/generated provenance; references to immutable NASA source observations and solution identity; generation seed/config/algorithm/version/snapshot identity; eligibility and exclusion reasons; scientific warning codes, severity, inputs and reproducible diagnostic values; lifecycle/status (draft, reviewed, approved/applied, superseded) and traceability. Explicitly analyze the previously approved `orbit_element_provenance`, `catalog_eligibility`, and `belt_members` concepts against actual existing schema. Design should support individual asteroid Keplerian orbits in a future phase without implementing asteroid generation now. Distinguish required versus optional fields, units, nullability, uniqueness, referential integrity, and indexes. Do not represent synthetic planes or Ω as measured sky orientation.

### REQ-009-005 — Time, frame, and orbital mathematics compatibility
Carry forward K1007-008's exact documented right-handed frame, synthetic-plane/sky-plane distinction, reference-parent semantics, BJD time-scale conventions, configurable BJD 2450000.0 anchor, `epoch_game_us`, angle normalization, and phase provenance. Explicitly document conversion/storage precision and round-trip requirements; no inference of absolute phase from period alone. Define how future analytical propagation will consume persisted data without claiming that propagation is implemented. Flag any mismatch between current DTO and proposed storage rather than silently redefining it.

### REQ-009-006 — Idempotence, reconciliation, and safety architecture
Design an owner-gated future preview → validate → apply workflow, with explicit transaction boundaries, rollback/error behavior, stable identities, conflict detection, re-run idempotence, auditability, and prevention of overwriting NASA originals or manually reviewed orbits. Separate offline computation from privileged DB application. Describe how changing NASA snapshots, generator versions, or policies creates reviewable revisions rather than silently replacing existing records. Specify how a partially applied batch would be detected and recovered. This is **architecture only**, not authorization to implement it.

### REQ-009-007 — Migration proposal and compatibility impact
Produce a proposed migration sequence (e.g. V004+ only if existing migration numbering confirms it), with draft DDL **in a fenced code block or `.sql.txt` documentation file, never executable `.sql` migration files**. Include existing-data compatibility, key/index choices, constraints, expected query patterns, backfill/no-backfill policy, storage growth estimate for 101 systems/215 observed planets and future scale, and rollback limitations. Address potential interaction with HishaFramework's thread-bound connections and installed SDK public contracts, but do not implement or alter code. Clearly distinguish proposal from approved migration.

### REQ-009-008 — Verification and acceptance specification
Define future permanent unit, integration, negative, and migration tests: coherent versus mixed-source selections, uncertainty and μ mismatch preservation, per-element provenance, missing host mass, missing phase, transit inclination versus synthetic plane, multi-star parent hierarchy, deterministic re-runs, snapshot/version drift, duplicate/conflicting identities, invalid units and epochs, partial failure/rollback, concurrent writers, idempotence, and preservation of original NASA records. Include expected observable outcomes and pass/fail gates. Mark all future tests **NOT RUN**; no invented PASS results. Document which future tests would require explicit DB authorization.

### REQ-009-009 — Traceability and independent review
Maintain `assignment-progress.md` with one row per independently testable requirement/subcase and status PENDING/IMPLEMENTED/VERIFIED/BLOCKED (design verification means evidence-backed document review, not implementation). Cite precise source files, migration sections, DTO fields, and existing K1007-008 evidence. Include a data dictionary, example records or JSON shapes labeled **illustrative**, and a gap/risk register with owner decisions. Review all deliverables for internal consistency, completeness, no secret leakage, and no scope expansion. Verify final Git status and protected files. Do not claim SQL or implementation has been executed.

### REQ-009-010 — Owner approval gate
Provide a final report with recommended schema, alternatives/tradeoffs, exact proposed migration order, hybrid-policy C contract, compatibility findings, unresolved choices, evidence and scope audit. End with **STOP — AWAITING OWNER APPROVAL**. Do not proceed to implementation, migrations, persistence, or body generation.

## 2. Execution phases and gates

**Phase 0 — Preflight:** inspect authorities, repo and schema; record baseline, protected artifacts, register. Stop on missing critical prerequisites.  
**Phase 1 — Trace:** map existing data, DTOs, provenance and scientific warnings end to end.  
**Phase 2 — Policy:** formalize hybrid C and resolve source/uncertainty/frame/epoch semantics. Escalate material ambiguities.  
**Phase 3 — Design:** produce relational contracts, migration *proposal*, revision/idempotence and access-control architecture.  
**Phase 4 — Design verification:** cross-check every proposed column and relationship against source, run safe read-only/offline checks as appropriate, reconcile requirement register and inspect repository diff/status.  
**Phase 5 — Final report:** present decisions, risks, proposed next implementation slice; **STOP**.

## 3. Deliverables

All inside `assignments/K1007-009/`:

- `assignment.md` — verbatim owner assignment (copy this file).
- `assignment-progress.md` — phased progress and independently checkable requirements register.
- `evidence/preflight.md` — actual repository baseline and protected inventory.
- `current-state-inventory.md` — actual tables, columns, source/DTO flow and gaps.
- `hybrid-observation-policy.md` — deterministic policy C selection, examples and warning behavior.
- `persistence-contracts.md` — proposed relational model, data dictionary, identity, provenance and revision contracts.
- `frame-epoch-compatibility.md` — exact compatibility with approved scientific conventions.
- `migration-proposal.md` — proposed DDL as **nonexecuted text**, dependency order and rollback constraints.
- `verification-plan.md` — future test matrix, negative cases and DB authorization boundaries.
- `evidence/design-review.md` — traceability, consistency checks, actual safe commands, git/protected-file review.
- `final-report.md` — owner-facing decisions, risks, recommendation, and explicit STOP.

Use additional documentation under this assignment folder only when necessary. Do not create production `.sql` files.

## 4. Completion criteria

Every design requirement and subcase is evidenced as VERIFIED or explicitly BLOCKED/INCOMPLETE; no implemented/tested DB capability is claimed; original observations and prior work are preserved; the hybrid policy and scientific provenance are unambiguous enough for owner review; no migrations, DB mutations, source edits, staging or commits occurred; final report identifies the exact authorization needed for a later implementation phase.

**Expected terminal state: K1007-009 DESIGN DELIVERED — AWAITING OWNER REVIEW. NO PERSISTENCE IMPLEMENTATION OR DATABASE CHANGES AUTHORIZED.**

## 5. OpenCode kickoff

Read and execute `assignments/K1007-009/assignment.md`. This is a design-only orbital persistence and provenance architecture assignment. Inspect actual K1007-003/004 schema and catalog, approved K1007-006 architecture, K1007-007 core, and K1007-008 scientific audit/preview before drafting. Apply owner-approved hybrid observational policy C. Maintain progress and evidence, produce all required design documents, and stop for owner review. Do not modify C++ or tests, execute SQL, migrate or write any database, generate bodies, stage, or commit.
