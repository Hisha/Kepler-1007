# K1007-006 — Owner-Approved Design Revision

**Assignment type:** Architecture/documentation revision only  
**Project:** Kepler-1007  
**Repository:** `~/git/Kepler-1007`  
**Target:** Existing `assignments/K1007-006/` design package  
**Status:** Owner decisions supplied; revised architecture still requires owner review.

## Objective

Revise the existing K1007-006 design package to incorporate the owner's eight orbital/population decisions, resolve inconsistencies in the architecture, schema mapping, scientific provenance, and implementation roadmap, and prepare a reviewable design baseline for a *separately authorized* K1007-007 implementation assignment.

**This assignment authorizes documentation and design-evidence changes only. It does NOT authorize application/source-code changes, schema migrations, database writes/deletes, data imports, generated-population persistence, or git commits.**

## Phase 0 — Verify baseline and preserve work

1. Read repository `AGENTS.md`, applicable instructions, the existing K1007-006 `assignment.md`, `assignment-progress.md`, `architecture-proposal.md`, `data-gap-analysis.md`, `schema-review.md`, `generation-rules.md`, `implementation-roadmap.md`, `final-report.md`, and evidence. Consult K1007-003 through K1007-005 where relevant.
2. Inspect `git status`, HEAD, current schema/migrations, importer, orbit structures, loader, and SDK interfaces. Do not assume the previous report is correct without checking relevant interfaces.
3. Record pre-existing changes; do not overwrite unrelated work. Keep all new or revised files inside `assignments/K1007-006/`.
4. Create/update `assignments/K1007-006/evidence/design-revision-preflight.md` and add a dated design-revision section to `assignment-progress.md`. Retain original evidence and historical decisions; label superseded proposals rather than erasing their history.

## Owner decisions — authoritative design requirements

### REQ-006-R01 — Missing eccentricity (OD-1)

Where eccentricity is absent, a circular orbit (`e=0`) is an acceptable **generated assumption**, not an observed NASA value. Use a canonical argument of periapsis convention for circular orbits, since periapsis direction is undefined. Preserve all observed values. Explain when circular assumptions are used and their provenance.

### REQ-006-R02 — Orbital reference frames and inclinations (OD-2)

Distinguish observational **sky-plane inclination** (e.g., Kepler-1007 b's 89.94° near-edge-on transit geometry) from **mutual inclination** relative to a local system plane. Preserve the observed inclination and its reference-frame semantics; never interpret 89.94° as a nearly polar orbit relative to the system's other planets. Define consistent reference frames, ascending-node conventions, and deterministic handling of unknown Ω. Generate mostly near-coplanar planetary orbits, but permit physically plausible moderately/highly inclined, polar, and retrograde configurations at configurable, nonmandatory frequencies. Do not equate star-spin misalignment with planet-to-planet mutual inclination. Include examples and stability-screening limitations.

### REQ-006-R03 — Orbital phase and epoch (OD-3)

Derive orbital phase from usable observed timing/period information **only when** the observation supplies sufficient data and the time-scale, epoch, and anomaly conventions are compatible. Otherwise generate phase deterministically and label it generated. Define the conversion between astronomical epochs (including BJD where relevant) and `epoch_game_us`, the meaning of game time zero, and behavior when periapsis timing is unavailable. Do not imply that a period alone determines absolute phase.

### REQ-006-R04 — Persistent belts and individual asteroid orbits (OD-4)

Use **Approach B**: each asteroid has its own persistent Keplerian orbit; each belt is a persistent, identifiable, warpable site with a defined reference position/orbit. Belt membership and relative positioning must be unambiguous as objects move. Respect **0–10 belts/system and 0–50 asteroids/belt**. Do not implement mining, depletion, respawn, warp, or propagation yet. Re-evaluate the existing schema, `body_types` seed data, parent/body relationships, and any belt-membership requirements: do **not** assert that no DDL/DML is needed without demonstrating the actual mapping. Clearly list proposed migrations/seed changes for future approval, if necessary.

### REQ-006-R05 — Physically informed populations (OD-5)

Population counts and unusual-orbit frequencies are **configurable generation heuristics**, not established astronomical occurrence rates. Zero is valid for planets, moons, and belts. Document distributions, seeds, constraints, and deterministic reproducibility. Screen generated systems against observed bodies and plausible orbital stability, including limitations of analytic criteria. Do not silently fill to maximum caps.

### REQ-006-R06 — Correct population limits (OD-6)

Define and enforce the intended semantics in the proposed architecture: **0–15 total planets/system**, **0–20 moons per planet**, **0–10 warpable belts/system**, **0–50 individual asteroids per belt**. Existing observed bodies are authoritative and must not be deleted or modified to satisfy a cap. Explicitly identify the conflict with current `orbit_rules.hpp` `Limits{12,20,15}` and propose future code changes without making them now. Define behavior for observed systems already over a cap.

### REQ-006-R07 — Physically plausible multiple-star systems (OD-7)

Do **not** categorically exclude multi-star systems. Where the catalog indicates companions but lacks their individual records, design deterministic generation of plausible missing stellar components, constrained by observed primary stars, known planets, stellar evolution, mass ratios, and orbital dynamics. Support binary/hierarchical stellar configurations, barycenters, S-type and P-type planetary orbits where applicable, and appropriate stability screening (with limitations). Preserve observations and explicitly mark generated companions. Generate missing companions **before** additional planets, moons, or belts. If observations do not permit a defensible stable configuration, flag/skip the affected generation rather than falsifying observations. Assess whether existing body/orbit parentage and schema support barycenters; propose needed changes for future approval.

### REQ-006-R08 — Stellar-mass eligibility (OD-8)

**Do not use a universal `1 M☉` placeholder.** Introduce a distinct **catalog eligibility/selection stage** before playable-system population. A NASA-based system is eligible when its host-star mass is directly available or can be defensibly derived from sufficient observations under documented rules. Systems without reliably determined host-star mass are **excluded from playable selection**, not deleted from the raw NASA catalog or current DB. Record exclusion reason and provenance. Generated companion masses under R07 are a separate case and do not automatically disqualify an otherwise eligible host. Analyze the two previously identified missing-host-mass cases (`2MASS J11011926-7732383 b`; `KOINTREAU-4 b` hosted by `2MASS J16262785-2625152`) without modifying their stored records. The current 101-system snapshot is a baseline, **not** a permanent selection ceiling; describe deterministic replacement-candidate selection for future catalog imports.

## Cross-cutting architecture requirements

### REQ-006-R09 — Separate selection from generation

Design explicit stages: (1) raw observational catalog; (2) eligibility and deterministic selection; (3) completion of missing observed-body orbital elements; (4) missing companion-star generation and validation; (5) additional planet/moon/belt/asteroid generation; (6) preview/validation; (7) separately owner-authorized persistence. Clarify dependencies: where companion-star dynamics affect observed-body orbital completion, perform provisional inference and final validation in an order that avoids circular assumptions. Support observed, hybrid, and fully generated systems under shared orbital/data contracts. Address scalability toward millions of systems architecturally without promising a benchmark or implementing premature optimization.

### REQ-006-R10 — Durable, per-property provenance

Preserve observed values as authoritative. Distinguish **observed / scientifically derived / estimated / procedurally generated** for relevant stellar properties and individual orbital elements. Review whether current `orbits.orbit_provenance`, `derived_from_observation_id`, `mu_source`, and run reports are sufficient. If not, propose a durable, queryable provenance model (schema or sidecar design) and migration strategy; do not rely solely on ephemeral logs. Record reference frames, uncertainty/assumptions, seed, generator version, source observation, and exclusion rationale where appropriate. Do not silently label mixed-source orbital elements as wholly observed.

### REQ-006-R11 — Safety, determinism, and scientific validation

No startup regeneration. Preview/dry-run must be read-only and identify proposed changes, exclusions, warnings, and scientific assumptions. Persistence requires explicit owner authorization and transactional/failure-safe implementation in a future assignment. Define validation for Keplerian consistency, barycentric hierarchy, collision/Roche/Hill/spacing constraints where applicable, orbital frame transforms, and observed-data immutability. State clearly that analytic stability filters are screening tools, not proof of long-term N-body stability.

### REQ-006-R12 — Design traceability and implementation handoff

For every R01–R11, map the owner decision to changed design sections, any proposed schema/API changes, test/verification cases, and the K1007-007 phase that would implement it. Keep *design approval* separate from *implementation authorization*. Identify unresolved choices and stop for owner review; do not silently decide material tradeoffs.

## Required revised deliverables

Update existing documents in place (preserving meaningful historical context):

- `architecture-proposal.md` — selection pipeline, reference frames, stellar hierarchies, individual asteroid orbits, provenance, generation dependencies.
- `data-gap-analysis.md` — eligibility consequences, missing host masses, observational frame/timing gaps, multi-star constraints.
- `schema-review.md` — concrete mappings for barycenters, companions, belt membership, individual asteroid orbits, per-element provenance; exact proposed migrations/seed changes if needed.
- `generation-rules.md` — all eight owner decisions, caps, physics-based screening, configuration, deterministic generation and exclusions.
- `implementation-roadmap.md` — revised phase gates, design dependencies, isolated testing, dry-run, owner-gated persistence; identify K1007-007's initial implementable slice without implementing it.
- `assignment-progress.md` — decision register showing OD-1…OD-8 approved **as revised**, new REQ-006-R01…R12 status, open questions, evidence, next steps.
- `final-report.md` — design-revision summary, what changed, contradictions resolved, unresolved issues, verification results, explicit request for owner review.
- `evidence/design-revision-preflight.md` and `evidence/design-revision-verification.md` — reproducible checks and findings.

Optionally add a focused `owner-decisions.md` or `reference-frame-and-provenance.md` if it improves clarity; do not create redundant competing specifications.

## Phases and stop gates

**Phase 0 — Preflight:** inspect, inventory, baseline; no modifications outside assignment documents.

**Phase 1 — Conflict analysis:** list every place old recommendations conflict with approved decisions (notably belt Approach A, 1 M☉ fallback, missing companion deferral, inclination frame conflation, count-limit semantics, and any assumption of zero schema changes). Record proposed resolutions before revising.

**Phase 2 — Design revision:** update the documents and requirement/decision matrix; distinguish settled owner choices from new questions requiring approval.

**Phase 3 — Verification:** audit cross-document consistency and references; check all R01–R12 are covered; compare proposed schema mappings against actual migrations; run read-only/static checks where useful; `git diff --check`; record `git status`. Existing CTest suites may be run if safe, but do not modify production code or the database. No live database writes, even in a test run without separate approval.

**Phase 4 — Final report and STOP:** report exact files changed, decisions incorporated, outstanding architecture questions, and proposed K1007-007 scope. **Do not commit, begin implementation, migrate, import, delete, or persist anything. Await owner review.**

## Acceptance criteria

The revision is ready for owner review only when all R01–R12 are explicitly traced and evidenced, old contradictory recommendations are marked superseded, schema implications are concrete rather than assumed, eligibility and generation are distinct, original NASA data remains untouched, no source/DB changes were made, and the agent stops without a commit.

## Suggested OpenCode kickoff

Read and execute `assignments/K1007-006/design-revision-assignment.md` as a **documentation-only revision** of K1007-006. First inspect the repository and the existing K1007-006 deliverables; follow the phased gates and maintain `assignment-progress.md`. Do not write application code, modify databases, stage or commit changes, or begin K1007-007. Deliver a final review report and stop.
