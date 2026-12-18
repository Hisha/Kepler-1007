# K1007-006 — Deterministic Universe Population (Design Proposal)

Status: **owner-authorized, design-only**. This file records the assignment as
issued by the owner on 2026-12-14 (recorded from the owner's task
description). No implementation, database change, or production-source edit is
authorized by this assignment.

## 1. Authorization and objective

Produce a complete, evidence-based **architecture proposal** (design and
documentation only) for deterministic universe population:

- completing the orbital parameters of the existing NASA-derived catalog
  bodies (the 101 systems / 316 bodies imported by K1007-004), and
- generating additional **planets**, **moons**, and **asteroid belts** with
  persistent orbital data,

so the result is ready for the future hybrid orbital simulation
(K1007-007).

**Authorized:** inspect the repository, documentation, installed SDK, and the
current development schema; read-only queries against `kepler1007`; analysis
of the pinned offline snapshot artifact
(`assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz`); create
design documents under `assignments/K1007-006/` (the listed deliverables plus
supporting evidence files, justified where added).

**Not authorized (explicit prohibitions):** implementing code; any database
change or migration; NASA re-acquisition/re-import; editing production source
(`src/`, `migrations/`, `tests/`, build files); staging or committing;
creating files outside `assignments/K1007-006/` inside the repository;
modifying completed assignments (K1007-001..K1007-005) or their evidence.

If unexpected repository changes or missing context are found, stop and
report rather than proceeding.

## 2. Requirement register (stable IDs)

Tracked with statuses PENDING / IMPLEMENTED / VERIFIED / FAILED / BLOCKED /
OWNER-WAIVED in `assignment-progress.md`. For this design-only assignment,
"VERIFIED" means: the requirement is addressed by an identified section of a
delivered document, supported by the recorded evidence, and the coverage check
(section references, ID grep, repository hygiene) was executed — not that any
runtime behavior was exercised.

- **REQ-006-001** Schema documentation: document the current schema as it
  relates to universe population (tables, constraints, provenance machinery),
  grounded in the checked-in migrations **and** the live database.
- **REQ-006-002** Orbital gap classification: classify every orbital fact
  needed for game-ready orbits as **observed**, **derivable from
  observations**, or **must be generated**, using the pinned snapshot and the
  live observation inventory (counts, not assertions).
- **REQ-006-003** Orbital completion methodology: define how incomplete
  observed orbits are completed to game-ready rows (per-element policy,
  formulas, references), honoring the data priority
  *preserve observations > derive from observations > generate plausible
  assumptions*; observed values are never silently replaced; derivations are
  recorded with their inputs.
- **REQ-006-004** Provenance, uncertainty, persistence: define how provenance
  and uncertainty are carried for observed, derived, and generated content
  into the existing schema (provenance enums, `derived_from_observation_id`,
  `body_provenance`, `generation_runs`, quality columns), and how generated
  metadata is persisted.
- **REQ-006-005** Physics-based architecture: placement and completion are
  governed by physics (Hill spheres, mutual Hill spacing, resonances,
  irradiation/ice line, stability screening). There is **no fixed maximum
  system radius**; every numerical limit must be labeled as a game-design
  constraint, not a physical law. Scientific claims and formulas carry
  traceable references; heuristics are never presented as proven physical
  laws.
- **REQ-006-006** Planet generation: rules for generating additional planets
  (0–15 per system; observed planets are never deleted to satisfy the limit;
  zero-planet systems are valid), including placement, spacing, mass/radius,
  and stability screening.
- **REQ-006-007** Moon generation: rules for generating moons (0–20 per
  planet — a game-representation limit only), including Hill-sphere-bounded
  placement and Roche-limit exclusion.
- **REQ-006-008** Asteroid belts: rules for generating 0–10 asteroid belts per
  system, each with 0–~50 individually represented asteroids; belts need
  persistent identity and an orbital reference. The design must compare
  **Approach A** (belt reference orbit + fixed offsets), **Approach B**
  (individually propagated/persisted orbits), **Approach C** (persistent
  mining location over a broader debris population) and recommend one.
- **REQ-006-009** Deterministic generation and persistence: same source data +
  configuration + algorithm version + seed ⇒ identical results; generation is
  an explicit admin operation only; a dedicated server must never
  auto-regenerate at startup; a failed system must not leave partial data.
- **REQ-006-010** DB compatibility analysis: determine what the current schema
  supports without change, and precisely which gaps would require migration or
  code changes; record unresolved owner decisions instead of inventing
  requirements.
- **REQ-006-011** Generator workflow and dry-run: the proposed generator
  workflow (admin-only, preflight, per-system transactions, idempotent
  re-runs) including an explicit dry-run mode.
- **REQ-006-012** Implementation roadmap: phased plan for a future
  implementation assignment, consistent with repository conventions
  (CMake ≥ 3.20, C++20, CTest, Debug/Release, no `assert` for Release
  checks, owner approval gates).

## 3. Constraints and design priorities

1. **Data priority:** preserve observations > derive from observations >
   generate plausible assumptions. Never silently replace an observed value.
   Record derivations with their inputs. Record generation metadata.
2. **Population constraints (game-design limits, labeled as such):**
   0–15 planets per system (observed planets never deleted; zero-planet
   systems valid); 0–20 moons per planet (game-representation limit only);
   0–10 asteroid belts per system with 0–~50 individually represented
   asteroids each.
3. **Physics governs placement:** Hill spheres, mutual Hill spacing,
   resonances, irradiation/ice line, stability screening. No fixed maximum
   system radius. Numerical limits are game-design constraints, not physical
   laws.
4. **Determinism:** same source data + config + algorithm version + seed ⇒
   identical results; explicit admin operation only; the dedicated server
   never auto-regenerates at startup; a failed system leaves no partial data.
5. **Traceability:** scientific claims/formulas carry traceable references;
   heuristics are labeled as heuristics; unresolved owner decisions are
   recorded, not invented.

## 4. Deliverables

All under `assignments/K1007-006/`:

| File | Content |
|---|---|
| `assignment.md` | this file |
| `assignment-progress.md` | requirement register, decisions, activity log |
| `architecture-proposal.md` | component decomposition, data flow, determinism architecture, safety, SDK fit, testing strategy |
| `data-gap-analysis.md` | measured data availability and gap classification (REQ-006-002) |
| `schema-review.md` | schema support matrix and gaps (REQ-006-001, REQ-006-010) |
| `generation-rules.md` | completion + generation rules with formulas and references (REQ-006-003..008) |
| `implementation-roadmap.md` | phased future plan with verification and gates (REQ-006-012) |
| `evidence/phase-0-preflight.md` | preflight evidence (git, SDK, live DB, baseline tests) |
| `final-report.md` | outcome, coverage matrix, pending owner decisions |

Additional evidence files (analysis scripts and their recorded outputs) are
permitted where they support reproducibility; they are listed in the
final report.

## 5. Phases and approval boundaries

- **Phase 0 — Preflight:** verify git baseline, installed SDK, live database
  state (read-only), pinned snapshot artifact, baseline build/test state.
  Stop and report on unexpected repository state or missing context.
- **Phases 1–10 — Design:** data gap analysis, schema review, generation
  rules, architecture proposal, roadmap, final report (the deliverables
  above). No implementation step is executed.
- **Stop.** After the documents are delivered, the assignment stops for owner
  review. No implementation assignment begins without explicit owner
  approval; owner decisions listed in the final report are decided by the
  owner, not by the agent.

## 6. Verification conventions

- Database activity is strictly read-only (SELECT/SHOW); credentials are
  sourced from `.local/database.env` into the environment only and never
  printed or recorded.
- Snapshot analysis uses only the pinned offline artifact (sha256 recorded in
  the preflight evidence); no NASA network access.
- Analysis scripts and their outputs are preserved under `evidence/` so the
  gap analysis is reproducible.
- Completion checks: every REQ ID present and mapped; `git status` shows only
  `assignments/K1007-006/` additions; `git diff --check` clean.

## 7. Completion criteria

All twelve requirements addressed in the delivered documents with the
coverage check executed, repository hygiene verified, and every unresolved
owner decision explicitly listed. The assignment then reports
**K1007-006 DESIGN DELIVERED — AWAITING OWNER REVIEW** and stops.
