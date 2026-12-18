# K1007-008 — Read-Only Orbital Preview and Scientific Validation

**Project:** Kepler-1007  
**Repository:** `~/git/Kepler-1007`  
**Assignment type:** Bounded C++20 implementation and scientific audit; **no database writes or persistence**  
**Target:** `assignments/K1007-008/assignment.md`  
**Authorization:** Owner approved a read-only preview and scientific-validation phase following K1007-007. **This is not approval to migrate schemas, populate or modify any database, or begin additional-body generation.**

## 0. Authority, prerequisites, and safety

Read `AGENTS.md`, applicable skills, K1007-006 approved/revised design and decisions (OD-1–OD-8, OQ-1–OQ-6), and the complete K1007-007 `assignment.md`, `contracts.md`, `assignment-progress.md`, `final-report.md`, `evidence/verification.md`. Inspect the actual C++ code, tests, CMake definitions, K1007-004 pinned snapshot and its hashes, schema migrations, and `orbit_rules` before proposing changes. Do not assume a prior report is correct merely because it says VERIFIED.

Record branch, HEAD, `git status` including untracked work, current tests, compiler/toolchain, snapshot identity, and any pre-existing changes. **Preserve all existing untracked K1007-006/K1007-007 work.** If prerequisites fail or a material contract ambiguity requires an owner decision, document it and STOP before changing the affected behavior.

**Authorized:** pure C++20 scientific-validation corrections when evidence justifies them; an independent **read-only offline preview CLI**; narrowly required CMake/test changes; permanent tests; documentation and evidence under `assignments/K1007-008/`. Read-only SQL inspection only if necessary and explicitly documented; offline pinned snapshot is preferred.

**Prohibited:** DB INSERT/UPDATE/DELETE, migrations, schema/seed SQL, any live/test DB mutation, NASA downloads/reimports, modifications to original observations or pinned snapshot, admin `--apply` or any write-capable command, persistence/store implementation, companion-star or additional planet/moon/belt/asteroid generation, warp, mining, orbital propagation engine, changes to server startup/runtime behavior, staging or commits, and editing completed assignment documents. Do not overwrite existing generated or user files. Preview output may be written only to a user-specified **local file path**, with explicit safe overwrite behavior; no implicit persistent caches or DB connections.

## 1. Stable requirements

### REQ-008-001 — Independent baseline and discrepancy inventory

Reproduce K1007-007's actual Debug/Release tests and pinned-snapshot acceptance before edits. Establish the observed eligibility/draft counts from source rather than assuming 213/2. Reproduce and enumerate the **21 reported gravitational-parameter mismatch flags**, or explain with evidence if the actual count differs. Create a stable per-planet diagnostic inventory: NASA host and planet identifiers; observed a, P, stellar mass and planet mass where available; units; uncertainty and source IDs; μ from relative-orbit inversion; μ from parent mass; absolute and relative difference; exact warning threshold and reason; selected μ and provenance. Do not call a discrepancy an error without analysis.

### REQ-008-002 — Scientific audit of μ selection

Review formulas, unit conversions (AU, days, SI, Earth/Solar masses), two-body assumptions, observational uncertainties, rounding, and host/planet-mass handling. Check whether observed a and P refer to the same orbit and whether mixed-source catalog parameters can be combined defensibly. Document how uncertainty propagates and whether mismatch thresholds are statistically/physically justified. Preserve observations, flag inconsistencies, and do not silently adjust input values or tune thresholds to force a passing count. Any proposed correction must have a documented physical rationale, before/after evidence, and regression tests. If a scientifically material policy choice cannot be justified, stop for owner review.

### REQ-008-003 — Explicit 3D reference-frame contract

Audit `unspecified-completion` and the generated ascending node Ω. Specify a **right-handed** coordinate frame, axes, reference plane, origin/parent, angle direction, epoch, and a documented element-to-state-vector convention suitable for future analytical propagation. Distinguish measured **sky-plane inclination** from mutual/system-plane inclination; preserve NASA's observed inclination separately and never interpret Kepler-1007 b's ~89.94° transit inclination as a near-polar orbit relative to other planets. Where orientation cannot be inferred from observations, use explicit generated assumptions with deterministic provenance, not fictitious measurements. Define the relationship between a chosen synthetic system plane and the observer sky plane, including what is unknown; do not claim absolute 3D orientation from incomplete NASA data. Resolve any incompatible existing DTO semantics through a documented, minimal correction and tests, not a silent reinterpretation.

### REQ-008-004 — Time and phase audit

Verify the configurable BJD 2450000.0 anchor, time scale, conversion to `epoch_game_us`, sign and units of mean motion, handling of time-of-periastron observations, circular-orbit conventions, angle normalization, and phase when timing is absent. Distinguish BJD time scales (e.g. TDB) rather than treating a bare BJD number as a fully specified timescale. Never derive absolute phase from orbital period alone. Flag ambiguous timing input; use deterministic generated phase only when justified. Add golden examples and inverse/round-trip checks for the adopted convention.

### REQ-008-005 — Read-only preview CLI

Implement a separately built CLI (suggested `kepler1007-orbit-preview`) that consumes the existing pure eligibility/completion core and **only** the locally pinned offline NASA snapshot or explicitly supplied offline fixture. No database credentials, SDK DB connection, network calls, or write-capable options. Support `--help`, explicit input/pin handling, selecting a system/planet or bounded batch, deterministic seed and documented config parameters, and a clear read-only default. Report exclusions, completed/uncompleted/blocked drafts, source/derived/generated element provenance, μ discrepancies, frame/phase assumptions, and validation warnings. Unknown options, missing files, bad pins, malformed input, ambiguous identifiers, invalid config, and unsafe output paths fail closed with nonzero exit codes and actionable diagnostics. Never silently skip an error. Avoid dumping all systems by default; offer a bounded summary and explicit selection.

### REQ-008-006 — Reviewable deterministic outputs

Provide human-readable text plus machine-readable JSON or JSONL preview. Define a versioned stable output schema, sorted order, stable numeric formatting, canonical identity fields, explicit units, provenance, warning codes, config/algorithm/seed and snapshot hashes. Ensure the canonical payload excludes wall-clock timestamps, filesystem-specific paths, and other nondeterministic metadata. Support stdout and optional explicitly named local output file; reject overwrite unless explicitly requested. Preview file writes are local artifacts only, **never** DB persistence. Redact credentials if encountered. Document limitations of platform-dependent floating-point bit identity.

### REQ-008-007 — Representative systems and validation cases

Exercise at least: Kepler-1007 b (observed near-90° sky inclination); planets with missing eccentricity; observed circular orbit; measured and missing periapsis timing; both known host-mass exclusions; systems with multiple planets; an observed multi-star host (without generating companions); at least one μ mismatch case; a no-mismatch control; malformed/duplicate IDs; wrong units; bad values; and conflicting observations. Choose examples by actual snapshot inspection, not invented identifiers. Preserve the distinction between observational facts and generated orientation/phase. Validate element ranges, parent relationships and mathematical self-consistency; analytic screening does not prove long-term N-body stability.

### REQ-008-008 — Regression and compatibility

Retain and run all K1007-007 regression tests and existing server/catalog tests. Preserve baseline counts unless a scientifically justified correction changes them; record any changes explicitly. Add permanent tests for CLI subprocess exit codes, stdout/stderr, JSON schema, deterministic reruns, shuffled-input order, file overwrite refusal, invalid pins, and μ/frame/phase golden cases. Tests must be offline and read-only. Use Debug and Release CTest, with actual checks not compiled out by `assert`. Verify no server behavior changes.

### REQ-008-009 — Traceability, evidence, and limits

Maintain a requirement register with independently verifiable cases in `assignment-progress.md`. Produce the per-planet μ discrepancy report and documented classification (consistent within uncertainty / explainable catalog mismatch / unresolved / implementation defect), with calculations and exact source fields. Produce a frame/epoch convention document with equations and examples, plus preview samples for selected real systems. Cite scientific sources for nontrivial formulas or observational conventions, and clearly distinguish design conventions from measured facts. Record actual commands, output hashes, test counts, and changed-file inventory. Never mark an unexecuted check VERIFIED.

### REQ-008-010 — Final approval gate

Deliver a final report with requirement coverage, findings on all reported μ mismatches, any code changes and rationale, frame/epoch decisions, preview CLI usage and examples, Debug/Release results, limitations, unresolved scientific choices, and a precise next-slice proposal. **STOP for owner review.** No migrations, persistence, new-body generation, staging, or commits.

## 2. Execution phases

**Phase 0 — Preflight and baseline:** inspect authorities, repository, current code and tests; record protected artifacts/hashes and existing untracked work; run baseline. Create requirement register before edits. Stop on failed prerequisites.

**Phase 1 — Scientific diagnosis:** reproduce mismatch inventory; inspect formulas, uncertainties, frames and timing; propose any necessary correction with evidence. Do not alter behavior until the rationale is recorded. Stop for owner decision if material uncertainty remains.

**Phase 2 — Contracts and CLI design:** document frame/epoch and output schema; define read-only CLI arguments, exit statuses, deterministic ordering, local-file safety and exact test plan.

**Phase 3 — Implementation:** add minimal read-only preview CLI, justified scientific fixes, and permanent tests. Keep pure-core boundary intact; do not add DB access or any write-capable persistence path.

**Phase 4 — Verification:** clean Debug and Release builds/CTest; independent real subprocess tests; pinned-snapshot previews; inspect full git diff plus untracked files; verify protected hashes and DB safety; `git diff --check` and manual whitespace checks for untracked files. Save actual results.

**Phase 5 — Report and STOP:** reconcile every REQ-008-001…010 and subcase; list failures/deviations without hiding them; propose future owner-gated schema/persistence work only after preview review. Do not begin that work.

## 3. Required deliverables

Under `assignments/K1007-008/`:

- `assignment.md` — verbatim owner authorization.
- `assignment-progress.md` — detailed requirement register and progress/decision log.
- `scientific-audit.md` — μ methodology, per-planet mismatch inventory and classification, scientific references, unresolved cases.
- `reference-frame-and-epoch.md` — frame transformations, synthetic-plane policy, Ω, BJD/time-scale, phase/epoch equations and examples.
- `preview-contract.md` — CLI, output schema, units, provenance, deterministic serialization, exit statuses and output safety.
- `evidence/preflight.md` — repo baseline, protected artifacts, tests and snapshot pins.
- `evidence/verification.md` — actual Debug/Release, CLI, fixture and snapshot verification.
- `evidence/preview-samples/` — representative human/JSON previews (small, non-sensitive, explicitly generated).
- `final-report.md` — evidence-backed outcome and owner gate.

Add only necessary source/test/CMake files, and enumerate every one in the report. If a comprehensive μ inventory is lengthy, put it in `evidence/` as CSV/JSON with a summary and method in `scientific-audit.md`.

## 4. Completion criteria

All REQ-008-001…010 and their independently testable subcases must be VERIFIED by recorded evidence or explicitly reported INCOMPLETE/BLOCKED; all original tests pass; scientific discrepancies are enumerated and classified without concealment; frame/time semantics are explicit and coherent; read-only CLI and negative cases are exercised as real subprocesses; no DB/network/migration/production-server behavior was introduced; no existing NASA data or untracked work was modified; and no commit/staging occurs.

**Expected terminal state: K1007-008 ORBITAL PREVIEW AND SCIENTIFIC AUDIT DELIVERED — AWAITING OWNER REVIEW. NO PERSISTENCE AUTHORIZED.**

## 5. OpenCode kickoff

Read and execute `assignments/K1007-008/assignment.md`. This is a bounded read-only orbital preview and scientific-validation task following K1007-007. First inspect the approved K1007-006 architecture, K1007-007 implementation, and actual pinned-snapshot test evidence. Reproduce and classify the reported μ mismatches; resolve frame and epoch semantics; then implement a read-only offline preview CLI and permanent tests. Maintain `assignment-progress.md` and evidence. Run Debug/Release verification. Do not modify any database, add migrations, generate additional bodies, stage, commit, or begin persistence. Deliver `final-report.md` and STOP for owner review.
