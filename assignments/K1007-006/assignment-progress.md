# K1007-006 — Assignment progress

Design-only assignment (no implementation authorized). Kept current per
`AGENTS.md`. Dates are local (EST); UTC where noted.

**Revision status (2026-12-15):** this assignment is being revised under
`K1007-006-design-revision-assignment.md` to incorporate the owner's eight
approved orbital/population decisions (REQ-006-R01…R08) plus the
cross-cutting requirements REQ-006-R09…R12. **Part I** (§§1–4) is the
historical record of the original design delivery (2026-12-14/15) — retained
with superseded items marked in place. **Part II** (§§5–9) is the active
design-revision register, decision mapping, conflict analysis, open
questions, and activity log.

## 1. Requirement register (original design delivery — historical)

Convention (assignment.md §2): for this design-only assignment, **VERIFIED**
means the requirement is addressed by an identified section of a delivered
document, supported by recorded evidence, and the coverage check (section
references, ID grep, `git status`, `git diff --check`) was executed.

| ID | Requirement (short) | Status | Evidence / location |
|---|---|---|---|
| REQ-006-001 | Schema documentation grounded in migrations + live DB | VERIFIED | `schema-review.md` §1–§3; `evidence/phase-0-preflight.md` R-006-00c |
| REQ-006-002 | Orbital gap classification observed/derivable/generated | VERIFIED | `data-gap-analysis.md`; `evidence/phase-1-gap-statistics.txt`; `evidence/scripts/gap-analysis{,-hosts}.py` |
| REQ-006-003 | Orbital completion methodology (priority: preserve > derive > generate) | VERIFIED | `generation-rules.md` §2 (rules R-CMP-*), §5 references |
| REQ-006-004 | Provenance / uncertainty / persistence mapping | VERIFIED | `generation-rules.md` §2.4 (R-CMP-PROV/REC); `architecture-proposal.md` §5 |
| REQ-006-005 | Physics-governed placement; limits labeled game-design; traceable references | VERIFIED | `generation-rules.md` §3–§5 (incl. heuristic register §5.2) |
| REQ-006-006 | Planet generation rules (0–15, observed never deleted, zero valid) | VERIFIED | `generation-rules.md` §3 |
| REQ-006-007 | Moon generation rules (0–20 per planet, Hill-bounded, Roche exclusion) | VERIFIED | `generation-rules.md` §4 |
| REQ-006-008 | Asteroid belts (0–10/system, 0–~50 asteroids, A/B/C comparison + recommendation) | VERIFIED | `generation-rules.md` §4.2 (rules), `architecture-proposal.md` §4 (comparison + recommendation) |
| REQ-006-009 | Determinism; admin-only; never auto-regenerate; no partial data | VERIFIED | `architecture-proposal.md` §3 (determinism), §6 (safety/atomicity) |
| REQ-006-010 | DB compatibility analysis; gaps; owner decisions not invented | VERIFIED | `schema-review.md` §4–§5; OD register §3 below |
| REQ-006-011 | Generator workflow incl. dry-run | VERIFIED | `architecture-proposal.md` §6; `implementation-roadmap.md` phases G2–G3 |
| REQ-006-012 | Implementation roadmap consistent with repo conventions | VERIFIED | `implementation-roadmap.md` |

Statuses are flipped to VERIFIED in the final activity-log entry only after
the completion check (§4) has actually been executed.

## 2. Agent decisions (design proposals, not owner decisions)

Supersession note (2026-12-15 revision): the owner's REQ-006-R01…R08
decisions supersede or refine several of these proposals. Per-item markers
below; the authoritative mapping is §6 (Part II). Historical text is kept
verbatim.

- **D1** Classification of Ω, ω, M0, epoch as *generated-by-necessity*: the
  pinned `pscomppars` snapshot has no columns for any of them (verified column
  inventory, preflight R-006-00d), so no observed value can exist for any of
  the 215 planets. This does not violate the data priority — the observations
  that do exist (period, a, e, Tperi, inclination) are all preserved.
- **D2** mu priority chain: (1) `derived_from_relative_orbit` when both `a`
  and `P` are observed (`mu = 4π²a³/P²`, exact two-body inversion, needs no
  stellar mass); (2) `derived_from_parent_mass` (K1007-003 §6.4 convention);
  (3) `estimated` solar-mass placeholder only for the 2 hosts lacking
  `st_mass` (flagged, never silent). **[Revised 2026-12-15: steps (1)–(2)
  stand; step (3) SUPERSEDED by REQ-006-R08 — no universal 1 M☉ placeholder;
  mass-less hosts are excluded from playable selection via the eligibility
  stage instead.]**
- **D3** `epoch_game_us = 0` for every completed orbit row: the game clock
  (K1007-003 §5.11) starts at 0; a common epoch keeps relative phases
  meaningful and satisfies `ck_orbit_epoch` (>= 0). **[Refined 2026-12-15 by
  REQ-006-R03: the BJD↔`epoch_game_us` conversion is now explicitly defined
  (game-time zero ⟺ BJD epoch E0, config constant); see
  `reference-frame-and-provenance.md` §3.]**
- **D4** Belt recommendation: **Approach A** (reference orbit + deterministic
  offsets), because it is the only approach requiring no schema or code change
  for persistence, gives exact determinism and bounded simulation cost, and
  has clean upgrade paths to B and C. Recorded as owner decision OD-4 rather
  than imposed. **[SUPERSEDED 2026-12-15: the owner approved REQ-006-R04 —
  Approach B (individually persisted asteroid orbits). The zero-schema-change
  rationale no longer applies; the concrete Approach B schema mapping and
  proposed migrations are in `schema-review.md` §4–§6.]**
- **D5** Stability screening (mutual Hill spacing, Roche/Hill bounds for
  moons) applies to *generated* content only. Observed orbits are never
  screened, adjusted, or rejected — preservation outranks stability (an
  observed mutually unstable configuration is preserved and flagged in the
  run report, not modified).
- **D6** Uncertainty: observed-input uncertainties stay in
  `catalog_observations.uncertainty_double`; `orbits` carries no per-element
  uncertainty columns by design (K1007-003 §5.7). Derivation inputs and their
  uncertainties are recorded in the generation run report (file), with the DB
  keeping only `derived_from_observation_id` links. No schema change proposed.
  **[SUPERSEDED 2026-12-15 by REQ-006-R10: the run report may not be the sole
  durable provenance record; a durable, queryable per-element provenance model
  is proposed in `schema-review.md` §6 and specified in
  `reference-frame-and-provenance.md` §4. D5's preservation-outranks-stability
  principle stands and is extended by R05/R11.]**

## 3. Open owner decisions (recorded, not invented)

**Resolved 2026-12-15:** the owner supplied decisions on all eight OD items
as REQ-006-R01…R08 (see §6 for the authoritative mapping and what changed
relative to each recommendation). Several recommendations were **not**
followed (OD-4: B chosen over A; OD-7: companion generation required, not
deferred; OD-8: no 1 M☉ placeholder). The table below is retained as the
historical record.

| ID | Decision | Recommendation | Where discussed |
|---|---|---|---|
| OD-1 | Default eccentricity for the 37 planets missing `pl_orbeccen` | e = 0 (circular); alternative: sample from the same-system observed e distribution | `generation-rules.md` R-CMP-E1 |
| OD-2 | Default inclination for the 98 planets missing `pl_orbincl` | 0° (coplanar with system reference plane) | `generation-rules.md` R-CMP-I1 |
| OD-3 | M0 policy when `pl_orbtper` present: derive under a documented BJD↔game-epoch convention (E0 = 2450000.0 BJD) vs. uniform | derive (preserves relative phases); convention constant lives in generation config | `generation-rules.md` R-CMP-M0 |
| OD-4 | Asteroid belt approach A / B / C | A (see D4) | `architecture-proposal.md` §4 |
| OD-5 | Generated-content count policy (planets/system target, moon probability table, belts/system probability) | config v1 defaults proposed in `generation-rules.md` §3 (R-PLN-01), §4.1 (R-MOON-01), §4.2 (R-BELT-01); owner approves or tunes | `generation-rules.md` |
| OD-6 | Limit reconciliation: `orbit_rules.hpp` `Limits{12,20,15}` per-system vs. assignment 15 planets / 20 moons **per planet** / 10 belts | adopt assignment semantics in code (config-driven); no DDL | `schema-review.md` §4.3 |
| OD-7 | 15 multi-star systems (`sy_snum >= 2`): secondary stellar components are not in the DB; defer stellar population generation? | defer (out of K1007-006 scope: planets/moons/belts only) | `data-gap-analysis.md` §5 |
| OD-8 | Hosts missing `st_mass` (2 systems): solar-mass `estimated` placeholder vs. Teff-based mass heuristic | solar-mass placeholder + relative-orbit mu where possible (D2); Teff relation is a heuristic the owner may reject | `generation-rules.md` R-CMP-MU |

## 4. Activity log

1. **2026-12-14 (Phase 0 — preflight).** Verified git baseline (HEAD
   `616b770` K1007-005, `master`, tree clean except the new assignment
   directory), installed SDK (`~/.local/hisha-sdk/0.2.1-mariadb`; Transaction
   API + transactions recipe), live DB read-only state (MariaDB 11.8.6,
   13 tables; counts: 101 systems / 316 bodies / 7679 observations /
   orbits=0 / generation_runs=0 / asteroid_field_properties=0), pinned
   snapshot artifact identity (both checksums), baseline CTest (8/8 Debug,
   8/8 Release). Recorded in `evidence/phase-0-preflight.md`. No stop
   condition triggered.
2. **Phase 1 — data gap analysis.** Ran read-only analysis scripts over the
   pinned uncompressed snapshot (`build/catalog-cache/pscomppars-k1007-004.csv`,
   sha256 `0ce2537e…`, matches K1007-004 installation-artifacts.md) filtered
   to the 101 selected systems / 215 planets. Scripts preserved under
   `evidence/scripts/`; full output in `evidence/phase-1-gap-statistics.txt`.
   Key findings: no Ω/ω/M0/epoch columns exist in the source at all; 17
   planets need a derived from period (all 17 hosts have `st_mass`); 18 need
   period from a (16/18 hosts have `st_mass`); 2 hosts lack `st_mass`.
3. **Reference verification (2026-12-14/15).** Web-verified the scientific
   references before asserting them: Domingos/Winter/Yokoyama 2006 (prograde
   satellite critical semimajor axis 0.4895·r_H), Gladman 1993 (mutual Hill
   spacing ~2√3), Hayashi 1981 (snow line ~2.7 AU / 170 K; 145 K variant
   Podolak & Zucker 2004), fluid Roche limit 2.44·R_P·(ρ_P/ρ_S)^{1/3}.
4. **Schema re-verification.** Re-read exact DDL for `orbits`,
   `body_provenance`, `generation_runs`, `asteroid_field_properties`,
   `celestial_bodies`, `game_constants` from V001–V003; confirmed
   `orbit_rules.hpp` `Limits{12,20,15}` per-system semantics and R1 type
   matrix; confirmed importer quality policy (`derived_body_quality`:
   value present ⇒ `measured`, else `unknown`; `pl_eqt` stays observation-only
   — live DB: 215 planets all mass 'measured', temperature all NULL/'unknown').
5. **Phase 2–8 — document authoring.** Wrote `assignment.md`, then the six
   design documents and `final-report.md` (this progress file kept current
   throughout).
6. **Completion check — executed 2026-12-15 (results).**
   - REQ-ID coverage: `grep -l "REQ-006-00N"` for N=001..012 — every ID
     present in ≥ 4 delivered files; coverage matrix in `final-report.md` §2.
   - Cross-reference audit: all `§` references between documents resolved;
     three stale references fixed (ice-line §3.4→§5.3, belt §4.4→§4.2,
     provenance §2.6→§2.4) and one factual error corrected (schema-review
     §2.2: `celestial_bodies.type_key` **does** have FK `fk_bodies_type` →
     `body_types`, verified in V002 lines 107–108 — the `asteroid` seed row
     is FK-enforced, not optional).
   - Evidence consistency audit: `KOINTREAU-4 b` confirmed as planet of host
     `2MASS J16262785-2625152` (snapshot re-query); host-missing-mass count
     (2 hosts / 2 planets) consistent across all documents.
   - `git status --porcelain` → only `?? assignments/K1007-006/` (no tracked
     file touched; no files outside the assignment directory).
   - `git diff --check` → clean.
   - Hygiene: no trailing whitespace in any delivered file; every file ends
     with exactly one final newline (verified with `tail -c 1` / `od`).
   - Baseline suite re-run earlier in the assignment: 8/8 Debug + 8/8
     Release (preflight R-006-00e); no code was changed, so the baseline
     remains valid.
7. **STOP.** All twelve requirements VERIFIED per the design-only convention
   (assignment.md §2). Awaiting owner review; OD-1…OD-8 are the owner's to
   decide. No implementation begins without explicit owner approval.

---

# Part II — Design revision (REQ-006-R01…R12, 2026-12-15)

Scope: documentation-only revision under
`K1007-006-design-revision-assignment.md`. No application/source-code
changes, no schema migrations, no DB writes/imports, no git staging or
commits. All changed files stay inside `assignments/K1007-006/`.

## 5. Design-revision requirement register (REQ-006-R01…R12)

Convention (same as Part I §1): for this documentation-only revision,
**VERIFIED** means the requirement is addressed by an identified section of a
revised delivered document, supported by recorded evidence, and the coverage
check (section references, ID grep, schema-mapping-vs-migration comparison,
`git status`, `git diff --check`) was executed in Phase 3. No runtime
behavior is claimed.

| ID | Requirement (short) | Status | Evidence / location |
|---|---|---|---|
| REQ-006-R01 | Missing e: generated circular assumption, canonical ω convention, observed preserved | VERIFIED | generation-rules §2.2 (R-CMP-E1/E2), §2.4; reference-frame-and-provenance.md §2.4; data-gap-analysis §2; traceability final-report §8 |
| REQ-006-R02 | Sky-plane vs system-plane inclination frames; observed semantics preserved; configurable nonmandatory inclined/polar/retrograde generation | VERIFIED | reference-frame-and-provenance.md §1–§2; generation-rules R-CMP-I1/I2/OM1; data-gap-analysis §2 frame note; preflight DR-00c (89.94°; 6 values >90°) |
| REQ-006-R03 | Phase derivation only with sufficient compatible timing data; BJD↔epoch_game_us conversion defined; period alone ≠ phase | VERIFIED | reference-frame-and-provenance.md §3; generation-rules R-CMP-M0-1/M0-2, R-CMP-EP1; data-gap-analysis §2 epoch row |
| REQ-006-R04 | Approach B belts: persistent individual asteroid orbits; membership unambiguous; concrete schema mapping + proposed migrations | VERIFIED | architecture-proposal §4 (B adopted); generation-rules §4.2 (R-BELT-04/05); schema-review §4 row 7 + §6.1–6.2 (DML seed + proposed DDL; verification DR-03c) |
| REQ-006-R05 | Population counts/frequencies = configurable heuristics; zero valid; screening vs observed bodies; no silent fill-to-cap | VERIFIED | generation-rules §3 (R-PLN-01), §4, §5.2 heuristic register; reference-frame-and-provenance.md §2.3 |
| REQ-006-R06 | Caps 15/20/10/50; observed authoritative; Limits{12,20,15} conflict identified; over-cap behavior defined | VERIFIED | generation-rules R-PLN-01 + §4.2; schema-review §4 row 11 + §4.2 item 2 (proposed code change, not made); architecture-proposal §8 |
| REQ-006-R07 | Multi-star companion generation (not excluded); hierarchical/barycenter/S-type/P-type; companions before planets/moons/belts; schema assessment | VERIFIED | generation-rules §6 (R-CMPN-01…08, Holman–Wiegert verified DR-00f); data-gap-analysis §5; architecture-proposal §2 stage 4; schema-review §4 row 15 |
| REQ-006-R08 | No 1 M☉ placeholder; catalog eligibility stage; 2 missing-mass cases analyzed; exclusion recorded; replacement candidates described | VERIFIED | generation-rules §2.0 (R-ELIG-01…04); data-gap-analysis §3–§4, §7; architecture-proposal §2.1; schema-review §6.4 (proposed table); preflight DR-00c |
| REQ-006-R09 | Explicit 7-stage pipeline; dependency/circularity ordering; observed/hybrid/generated shared contract; scalability addressed | VERIFIED | architecture-proposal §2 (stages, dependency rule, circularity handling, scalability) + §2.1 |
| REQ-006-R10 | Durable per-property provenance; current model sufficiency reviewed; proposed schema; no ephemeral-log-only; mixed-source not labeled wholly observed | VERIFIED | reference-frame-and-provenance.md §4 (sufficiency review + invariants); schema-review §2.1 (reclassified) + §6.3 (proposed DDL); generation-rules §2.4 (R-CMP-PROV/REC revised) |
| REQ-006-R11 | No startup regeneration; read-only preview; owner-gated persistence; validation definitions; analytic filters = screening not proof | VERIFIED | generation-rules R-STB-06; architecture-proposal §6, §8; implementation-roadmap G3/G4 (owner gates); preview = read-only default (§6.1) |
| REQ-006-R12 | R01–R11 traceability matrix; design approval separate from implementation authorization; unresolved choices identified; STOP for owner review | VERIFIED | final-report §7–§9 (matrix §8, owner-review request §9); assignment-progress Part II §5–§9 (OQ table §8); verification evidence `evidence/design-revision-verification.md` |

Statuses flipped to VERIFIED in the Phase 3 completion entry (§9 item 4) per
the convention above; coverage/consistency/hygiene checks are recorded in
`evidence/design-revision-verification.md` (DR-03a…DR-03e).

## 6. Owner decision register — OD-1…OD-8 approved as revised

| OD | Original recommendation | Owner decision (revision assignment) | Outcome vs recommendation |
|---|---|---|---|
| OD-1 | e = 0 circular default for the 37 e-less planets | REQ-006-R01 | **Approved as revised:** e=0 accepted but only as a *generated assumption*; canonical ω convention for circular orbits; observed values (including reported e=0, e.g., Kepler-1007 b) preserved and provenance-distinguished |
| OD-2 | i = 0° default for the 98 i-less planets; sky-vs-system caveat recorded | REQ-006-R02 | **Approved as revised:** frame semantics made explicit (sky-plane vs system-plane); observed i preserved with its frame semantics (never reinterpreted, incl. the 6 values > 90°); generation mostly near-coplanar but inclined/polar/retrograde permitted at configurable nonmandatory frequencies |
| OD-3 | Derive M0 from Tperi under E0 = 2450000.0 BJD convention | REQ-006-R03 | **Approved as revised:** derivation only with sufficient, compatible timing data; explicit BJD↔`epoch_game_us` conversion; behavior defined when Tperi absent; period-alone-does-not-set-phase stated |
| OD-4 | Belt **Approach A** (reference orbit + offsets; zero schema change) | REQ-006-R04 | **Recommendation NOT followed — Approach B chosen:** individually persisted asteroid orbits; persistent warpable belt sites; 0–10 belts/system, 0–50 asteroids/belt; schema re-evaluation with concrete proposed migrations (no zero-change assertion) |
| OD-5 | Config v1 count/probability defaults as proposed | REQ-006-R05 | **Approved as revised:** all counts/frequencies are configurable heuristics, not occurrence rates; zero valid for planets/moons/belts; documented distributions/seeds/constraints; screening against observed bodies with analytic limitations; no silent fill-to-cap |
| OD-6 | Assignment limit semantics (15/20-per-planet/10), config-driven code | REQ-006-R06 | **Approved as revised:** 0–15 planets/system, 0–20 moons/planet, 0–10 belts/system, 0–50 asteroids/belt; `orbit_rules.hpp` `Limits{12,20,15}` conflict explicitly identified; future code changes proposed (not made); over-cap behavior defined |
| OD-7 | Defer multi-star secondaries | REQ-006-R07 | **Recommendation NOT followed — companion generation required:** deterministic plausible missing-companion generation constrained by observations/stellar evolution/dynamics; binary + hierarchical support; barycenters; S-type/P-type orbits; companions generated before planets/moons/belts; flag/skip rather than falsify |
| OD-8 | Solar-mass `estimated` placeholder for 2 mass-less hosts | REQ-006-R08 | **Recommendation NOT followed — no universal placeholder:** distinct catalog eligibility/selection stage; ineligible systems excluded from playable selection (not deleted); exclusion reason + provenance recorded; the 2 cases analyzed without record modification; replacement-candidate selection described |

## 7. Phase 1 — conflict analysis (old positions vs approved decisions)

Recorded before revising, per the assignment's Phase 1 gate. Resolution
column names the revised location; superseded text is marked in place, not
erased.

| ID | Old position (location) | Conflicting owner decision | Proposed resolution (revised location) |
|---|---|---|---|
| C01 | Approach A recommended as the belt design; "only approach requiring no schema or code change" (D4; architecture-proposal §4; final-report §1) | R04: Approach B | Approach B adopted; comparison table retained as history with revised verdict; concrete B mapping: DML `asteroid` seed + code R1/limits + **proposed DDL** belt-membership link (architecture-proposal §4; schema-review §4–§6; generation-rules §4.2) |
| C02 | 1 M☉ `estimated` placeholder for 2 mass-less hosts (R-CMP-P2, R-CMP-MU3; D2 step 3; data-gap §3) | R08: no universal placeholder | Placeholder rules superseded; eligibility stage excludes the 2 systems from playable selection; records untouched; reasons recorded (generation-rules §2.0, §2.3; data-gap §4, §7) |
| C03 | Multi-star secondaries deferred as out of scope (OD-7; data-gap §5) | R07: companion generation required | Deferral superseded; companion generation designed (generation-rules §6); pipeline ordering: companions before planets/moons/belts (architecture-proposal §2) |
| C04 | "Catalog inclination is sky-relative; the game stores it as the 3D inclination relative to the system reference plane" — frames conflated (R-CMP-I2) | R02: frames must be distinguished; observed semantics preserved | Superseded; explicit sky-plane vs system-plane frame model with per-row frame tags; no implicit conversion; observed i (incl. 6 values > 90°) preserved as sky-frame (reference-frame-and-provenance.md §1–§2; generation-rules §2.2) |
| C05 | `Limits{12,20,15}` per-system vs required semantics; "no DDL" framing of OD-6 (orbit_rules.hpp; schema-review §4.3) | R06: 15/20-per-planet/10/50 | Conflict stated explicitly; config-driven limits + per-planet moon semantics + asteroid count proposed as future code changes; over-cap behavior defined; DDL items tracked separately under C01/C06 (schema-review §4.2–§4.3; generation-rules §3, §4) |
| C06 | "Schema supports … with zero schema change" (final-report §1; schema-review §4.1) | R04 + R10 + R08 all require DB changes | Zero-change claim explicitly retracted; concrete change list: DML (asteroid seed), proposed DDL (belt membership, per-element provenance, eligibility), code (R1, limits, store methods); migrations listed for future approval only (schema-review §4–§6) |
| C07 | E0 = 2450000.0 BJD convention asserted with internally inconsistent M0-1/M0-2 rationale (R-CMP-M0-1/M0-2; D3) | R03: scrutinize; define conversion; period alone ≠ phase | Conversion defined precisely (game-time zero ⟺ BJD E0; `epoch_game_us = (t_BJD − E0)·86400·10⁶`); sufficiency conditions for phase derivation stated; M0-2 relabeled (Tperi absent ⇒ deterministic generated phase); old rationale corrected (reference-frame-and-provenance.md §3; generation-rules §2.2) |
| C08 | Single-ENUM `orbit_provenance` + single FK + run-report file declared sufficient; "no schema change proposed" (D6; schema-review §2.1/§2.4; generation-rules R-CMP-PROV) | R10: durable queryable per-property provenance; no ephemeral-log-only; mixed-source rows not labeled wholly observed | Current model assessed insufficient for R10; `orbit_element_provenance` (+ `catalog_eligibility`) proposed as owner-gated DDL; run report retained as complementary; single-ENUM limitation reclassified from "accepted" to "gap with proposal" (schema-review §6; reference-frame-and-provenance.md §4) |
| C09 | e=0 default without distinguishing observed reported e=0 from generated e=0; no ω convention for circular orbits (R-CMP-E1) | R01 | Refined: generated e=0 labeled as assumption with canonical ω=0 convention; observed reported e=0 (e.g., Kepler-1007 b) preserved and provenance-distinct (generation-rules §2.2; data-gap §2) |
| C10 | Count defaults proposed without explicit zero-probability / no-silent-fill language (R-PLN-01, R-BELT-01, §5.2) | R05 | Strengthened: configurable seeded distributions with explicit zero outcomes; never fill to cap silently; screening extended to all observed bodies; analytic-limitation rule added (generation-rules §3, §4, §5) |
| C11 | Completion + generation as a single planner pass; no eligibility stage (architecture-proposal §1–§2) | R08 + R09 | Replaced by the explicit 7-stage pipeline (catalog → eligibility/selection → completion → companion generation → additional bodies → preview/validation → owner-gated persistence) with dependency/circularity ordering (architecture-proposal §2) |
| C12 | Stability screening applied without stating screening-vs-proof limits; validation list incomplete (R-STB-*; architecture-proposal §8) | R11 | R-STB-06 added (analytic filters are necessary-condition screening, not proof; Kozai/secular and resonance-overlap effects not screened); validation definitions extended (frame transforms, observed-data immutability, Keplerian consistency) (generation-rules §5; architecture-proposal §8) |

## 8. Open questions for owner review (not silently decided)

| ID | Question | Options / current design position |
|---|---|---|
| OQ-1 | Belt-membership mechanism under Approach B | (a) **Proposed:** relational `belt_members` table (DDL, future approval) — unambiguous, queryable; (b) designation-convention-only (zero DDL, documented fragility); (c) asteroid orbit parent = belt body (rejected: conflates membership with dynamical parent; mu semantics break) |
| OQ-2 | Durable provenance persistence model | (a) **Proposed:** `orbit_element_provenance` + `catalog_eligibility` DDL (future approval); (b) run-report-file-only (non-compliant with R10); (c) defer provenance persistence (dry-run only until approved) |
| OQ-3 | Hierarchical triples (4 systems with sy_snum = 3) | (a) **Proposed:** support hierarchical configurations (requires future R1 extension barycenter→barycenter, code); (b) binaries only + flag/skip triples |
| OQ-4 | Game-time-zero anchor | E0 = 2450000.0 BJD proposed as the documented default (config constant); conversion is linear; owner confirms or retunes |
| OQ-5 | Generated-companion naming | (a) **Proposed:** internal generated designations (`<host> companion-1`, provenance-marked) — does not fabricate real component identifiers; (b) attempt real component letters (rejected: asserts catalog knowledge the snapshot does not contain) |
| OQ-6 | Eligibility gating of observed-orbit completion | Proposed: ineligible systems receive no orbit rows in this generation (fail-closed; the 2 current cases are uncoverable anyway); alternative: complete via MU1-only path where defensible (future-catalog concern) |

## 9. Activity log — design revision

1. **2026-12-15 (Revision Phase 0 — preflight).** Re-verified git baseline
   (HEAD `616b770`, `master`, only untracked path `assignments/K1007-006/`);
   re-inspected `orbit_rules.{hpp,cpp}` (Limits{12,20,15}; R1 matrix without
   `asteroid`/`barycenter→barycenter` rows), migrations V001–V003 DDL
   (orbits CHECKs/enums/FKs; body_provenance shape CHECKs; generation_runs
   triple UNIQUE; asteroid_field_properties 1:1), `universe_loader`,
   `universe_store`, SDK Transaction/CommitOutcome contract; re-ran read-only
   live-DB verification (MariaDB 11.8.6; 101/316/7679/0/0/0; 5 body_types)
   plus targeted checks for R02 (Kepler-1007 b inclination 89.94°; 6 reported
   inclinations > 90°), R07 (15 multi-star hosts, sy_snum 2→11 / 3→4), R08
   (2 mass-less hosts; their planets have a but no P), R06 (max 6 planets per
   system); re-verified both snapshot sha256 identities; re-ran baseline CTest
   8/8 Debug + 8/8 Release with live-DB tests OFF (safe); web-verified
   Holman & Wiegert 1999 for the companion-stability citation. Recorded in
   `evidence/design-revision-preflight.md`. No stop condition.
2. **2026-12-15 (Revision Phase 1 — conflict analysis).** Twelve conflicts
   C01–C12 recorded (§7) with proposed resolutions before any document
   revision, per the assignment gate.
3. **2026-12-15 (Revision Phase 2 — design revision).** All documents
   revised per §6/§7: `architecture-proposal.md` (seven-stage pipeline §2 +
   replacement candidates §2.1; Approach B adopted §4; provenance mapping §5
   revised; workflow §6 aligned; test strategy §8 updated);
   `data-gap-analysis.md` (frame/epoch/mu rows §2, finding 4 §3, eligibility
   consequences §4, companion generation §5, Approach B §6, classification
   §7); `schema-review.md` (single-ENUM/FK limitation reclassified §2.1;
   matrix rows 2/6/7/10/11/15/16; "zero changes" retracted §4.1; change lists
   §4.2–§4.3; new §6 proposed migrations: §6.1 asteroid seed DML, §6.2
   `belt_members`, §6.3 `orbit_element_provenance`, §6.4
   `catalog_eligibility` — all future-approval-only);
   `generation-rules.md` (§2.0 eligibility gate; R-CMP-P2/MU3 superseded;
   E1/I1/I2/OM1/M0-1/M0-2/EP1/PROV/REC revised; §2.5 outcome bookkeeping
   213/2/0; R-PLN-01/05; §4.2 rewritten for Approach B; R-STB-06; §5.2
   heuristic register; §5.4 Holman–Wiegert reference; new §6 companion
   generation R-CMPN-01…08); `implementation-roadmap.md` (G0 owner review +
   migration gate; G1–G5 aligned to the pipeline; proposed K1007-007 initial
   slice); `final-report.md` (Part I marked historical; Part II §7 revision
   summary, §8 traceability matrix, §9 owner-review request + STOP); new
   `reference-frame-and-provenance.md` (frames, epoch/time model, provenance
   model + proposed tables, worked examples, screening limitations). No
   source code, migrations, or DB changes touched.
4. **2026-12-15 (Revision Phase 3 — verification).** Cross-document
   consistency audit executed: stale §-references found and corrected (C01
   §5.2→§4.2; C02 §7/§8→§2.0/§7; C05 §5.1→§4 in progress + schema-review;
   final-report R01 row); no remaining references to nonexistent sections;
   supersession markers spot-checked (nothing erased); R01–R12 coverage grep
   complete (register above); proposed DDL identifiers verified against
   V001–V003 DDL and live DB (DR-03c); hygiene: `git status --porcelain` →
   only `?? assignments/K1007-006/`; `git diff --check` clean; `migrations/`
   unchanged; trailing-whitespace/final-newline/CRLF checks pass; live-DB
   read-only re-check identical to preflight baseline (316/0/7679/0,
   new_tables=0, body_types=5) — no writes. Evidence recorded in
   `evidence/design-revision-verification.md` (DR-03a…DR-03e). All twelve
   register entries flipped to VERIFIED per the documentation-only
   convention.
5. **Phase 4 — STOP.** Final report delivered to the owner
   (`final-report.md` Part II). No commit, no staging, no implementation, no
   migration, no import, no DB writes. Awaiting owner review: design
   approval, OQ-1…OQ-6 decisions, migration approvals (schema-review §6),
   and K1007-007 scope confirmation — all separate owner acts.
