# K1007-006 — Final report

**K1007-006 DESIGN DELIVERED — AWAITING OWNER REVIEW.**

> **Revision note (2026-12-15):** Part I (§§1–6) is the historical record of
> the original design delivery. Its "zero schema change" outcome statement
> (§1) and Approach A recommendation were **superseded** by the owner's
> design-revision decisions (REQ-006-R01…R12) — see Part II (§§7–9) and the
> conflict register in `assignment-progress.md` Part II §7. Part I text is
> retained unmodified except where marked.

Design-only assignment: no implementation, no database change, no migration,
no NASA re-import, no production-source edit was performed. Repository
impact: untracked files under `assignments/K1007-006/` only (verified).

## 1. Outcome

A complete, evidence-based architecture proposal for deterministic universe
population is delivered: the schema supports belt Approach A and all
provenance machinery with **zero schema change**; the only code changes
needed are generator-owned store methods and config-driven limits; the one
DDL option (Approach C mining locations) is surfaced, not proposed. All
scientific references were web-verified before being asserted; all heuristics
are registered as game-design knobs (generation-rules §5.2).

Key measured findings (evidence-backed):

1. The pinned `pscomppars` source has **no Ω, ω, mean-anomaly, or epoch
   columns at all** — every one of the 215 game-ready orbit rows mixes
   observed, derived, and generated inputs; a per-row provenance composition
   rule (R-CMP-PROV) is mandatory.
2. Every planet has at least one of (period, a); 17 need a derived from
   period (all 17 hosts have st_mass), 18 need period from a (16/18 hosts
   have st_mass). Exactly 2 planets (2MASS J11011926-7732383 b, KOINTREAU-4
   b) fall through to the flagged `estimated` mu fallback (OD-8).
3. mu is best derived by the exact relative-orbit inversion `4π²a³/P²`
   wherever both a and P are observed — no stellar mass needed (D2).
4. Moons, belts, and asteroids have **no observed component** — everything
   there is generated content.
5. 15 multi-star systems lack secondary-star data by source design
   (K1007-004 §6.2) — deferred as OD-7, approximations documented.

## 2. Requirement coverage matrix

| REQ | Delivered in | Evidence |
|---|---|---|
| REQ-006-001 schema documentation | `schema-review.md` §1–§3 | live DB re-verified (preflight R-006-00c); DDL re-read from V001–V003 |
| REQ-006-002 gap classification | `data-gap-analysis.md` §2–§7 | `evidence/phase-1-gap-statistics.txt`; `evidence/scripts/gap-analysis{,-hosts}.py`; live observation inventory (preflight) |
| REQ-006-003 completion methodology | `generation-rules.md` §2 (R-CMP-*), §5.3 | formulas + references §5.4; priority order enforced by rule structure |
| REQ-006-004 provenance/uncertainty/persistence | `generation-rules.md` §2.4 (R-CMP-PROV/REC); `architecture-proposal.md` §5 | mapping to existing enums/FKs/UNIQUE anchors (schema-review §2) |
| REQ-006-005 physics-governed placement; limits labeled | `generation-rules.md` §5 (R-STB-*, heuristic register §5.2, references §5.4) | Domingos 2006, Gladman 1993, Hayashi 1981, Roche, Murray & Dermott — web-verified (progress log entry 3); no fixed maximum system radius (R-PLN-02 bounds configurable) |
| REQ-006-006 planet generation | `generation-rules.md` §3 (R-PLN-01…08) | 0–15 limit; observed never deleted (fail-closed); zero-planet valid |
| REQ-006-007 moon generation | `generation-rules.md` §4.1 (R-MOON-01…06) | Hill-bounded (Domingos 0.4895·r_H), Roche exclusion, 0–20 per planet |
| REQ-006-008 asteroid belts + A/B/C comparison | `generation-rules.md` §4.2 (R-BELT-*); `architecture-proposal.md` §4 | comparison table + recommendation A (D4), recorded as OD-4 |
| REQ-006-009 determinism / admin-only / no partial data | `architecture-proposal.md` §3, §6 | input-identity hashing, mt19937_64+splitmix64 subseeds, FP policy, per-system transactions, Unknown⇒halt, idempotency anchors |
| REQ-006-010 DB compatibility | `schema-review.md` §4 (support matrix), §5 | OK / CODE / DML / DDL verdicts; gaps surfaced; owner decisions recorded |
| REQ-006-011 workflow + dry-run | `architecture-proposal.md` §6; `implementation-roadmap.md` G1–G4 | preflight → plan → dry-run default → explicit apply → verify; resume semantics |
| REQ-006-012 roadmap | `implementation-roadmap.md` | G0–G5 with gates, conventions, out-of-scope notes |

## 3. Pending owner decisions

Recorded, not invented (full table in `assignment-progress.md` §3):
**OD-1** e-default for 37 planets (rec: e=0) · **OD-2** i-default for 98
planets + observed-inclination semantic caveat (rec: 0°) · **OD-3** M0-from-
Tperi convention E0=2450000.0 BJD (rec: derive) · **OD-4** belt approach
(rec: A) · **OD-5** count/probability policy defaults (rec: config v1 as
proposed) · **OD-6** limit semantics (rec: assignment semantics, config-
driven) · **OD-7** multi-star secondaries (rec: defer) · **OD-8** mass-less
host fallback (rec: solar-mass `estimated` placeholder).

## 4. Reproducibility

- Gap statistics: `evidence/scripts/gap-analysis.py` +
  `gap-analysis-hosts.py` over the pinned snapshot
  (uncompressed sha256 `0ce2537e…`, committed `.gz` sha256 `6a049dd7…` —
  preflight R-006-00d); full output in `evidence/phase-1-gap-statistics.txt`.
- Preflight: `evidence/phase-0-preflight.md` (git, SDK, live DB read-only,
  baseline CTest 8/8 + 8/8).
- Reference verification: progress log entry 3 (searches recorded there).
- No credentials appear in any file; DB access pattern documented in the
  preflight.

## 5. Limitations and honest gaps

- Cross-platform bit-identity of derived values is **not** guaranteed for
  libm-dependent formulas (architecture-proposal §3.3) — documented
  limitation with a same-platform-first contract.
- `orbits` carries no per-element uncertainty columns (K1007-003 design);
  derivation uncertainty lives in the run report (D6).
- `derived_from_observation_id` links one observation per row; the full
  input set lives in the run report (D6, schema-review §2.1).
- The 26 "fully observed element" planets still get generated Ω/ω — forced
  by source absence, not by choice.
- Nothing here was executed against the live DB except read-only queries;
  no generator behavior has been implemented or runtime-verified.

## 6. Stop

~~The assignment stops here for owner review. No implementation assignment
begins without explicit owner approval; the eight OD items are the owner's
to decide.~~ **[Superseded by the design revision below — see §8.]**

---

# Part II — Design revision (2026-12-15)

**K1007-006 DESIGN REVISED — AWAITING OWNER REVIEW.** Documentation-only
revision under `K1007-006-design-revision-assignment.md`: no application/
source-code changes, no migrations, no DB writes/imports, no git commits.
Repository impact: untracked files under `assignments/K1007-006/` only
(verified in Phase 3).

## 7. Revision summary

The owner's eight orbital/population decisions (REQ-006-R01…R08) and four
cross-cutting requirements (R09–R12) were incorporated across the whole
design package:

1. **Pipeline (R09):** selection and generation separated into seven
   explicit stages — catalog → eligibility/selection → observed-orbit
   completion → companion generation → planet/moon/belt/asteroid generation
   → preview/validation → owner-authorized persistence — with a documented
   non-circular ordering for companion-dependent completions
   (architecture-proposal §2).
2. **Eligibility (R08):** a distinct catalog eligibility stage; the universal
   1 M☉ placeholder (R-CMP-P2/MU3, D2 step 3) is superseded. The 2
   mass-less-host systems are excluded from playable selection with recorded
   reasons; their NASA records and DB rows are untouched; replacement-
   candidate selection for future catalogs is specified
   (generation-rules §2.0; data-gap-analysis §4; architecture-proposal §2.1).
3. **Belts (R04):** Approach B adopted — every asteroid is a persistent body
   with its own orbit; belts are persistent warpable sites; membership is
   unambiguous via the proposed `belt_members` table. The "zero schema
   change" framing is retracted; exact proposed DML seed + DDL are listed for
   future approval (architecture-proposal §4; schema-review §6).
4. **Companions (R07):** multi-star deferral superseded; deterministic
   companion generation with barycenter hierarchy, S-type/P-type orbits,
   Holman–Wiegert stability screening (web-verified), fail-safe flag/skip,
   and generated-only identities (generation-rules §6). Existing schema
   supports barycenters/companions; the only gap is a code-level R1 extension
   for hierarchical triples (OQ-3).
5. **Frames and time (R02/R03):** sky-frame vs system-plane inclination
   semantics made explicit (the R-CMP-I2 conflation superseded; observed
   inclinations preserved verbatim incl. the 6 values > 90°); BJD↔
   `epoch_game_us` conversion defined (game time zero ⟺ BJD E0); period-
   alone-never-sets-phase stated; canonical ω=0 for circular assumptions
   (`reference-frame-and-provenance.md`; generation-rules §2.2).
6. **Provenance (R10):** the current single-ENUM/single-FK model assessed
   insufficient; a durable per-element `orbit_element_provenance` model is
   proposed; run reports demoted to complementary; eligibility decisions get
   a durable table (schema-review §6; reference-frame-and-provenance §4).
7. **Caps and validation (R05/R06/R11):** caps 15/20-per-planet/10/50
   confirmed with the `Limits{12,20,15}` code conflict identified and a
   proposed (not made) code change; zero counts valid, no silent fill-to-cap;
   analytic filters declared screening-not-proof (R-STB-06); preview =
   read-only with exclusions/warnings/assumptions; persistence owner-gated.

### Contradictions resolved (C01–C12)

All twelve conflicts registered in Phase 1 (`assignment-progress.md` Part II
§7) are resolved in the revised documents: Approach A→B (C01); 1 M☉
placeholder→eligibility (C02); companion deferral→generation (C03); frame
conflation→explicit frames (C04); Limits conflict→config-driven proposal
(C05); zero-schema-change→concrete migration list (C06); E0/M0 rationale
inconsistency→defined conversion (C07); report-only provenance→durable model
(C08); e=0 observed-vs-generated (C09); count defaults→zero-valid heuristics
(C10); single-pass planner→7-stage pipeline (C11); screening-as-proof→
screening-not-proof (C12). Superseded text is struck through and marked in
place across all documents — nothing was silently erased.

### Unresolved questions for owner review (not silently decided)

OQ-1 belt-membership mechanism · OQ-2 provenance persistence model ·
OQ-3 hierarchical triples (4 systems) · OQ-4 game-time-zero anchor E0 ·
OQ-5 generated-companion naming · OQ-6 eligibility gating of completion /
Teff-mass promotion — full table in `assignment-progress.md` Part II §8.

## 8. Traceability matrix (REQ-006-R12)

Design approval (this document) is **separate** from implementation
authorization (a future K1007-007 assignment the owner creates). "K1007-007
phase" = the roadmap gate (implementation-roadmap.md) that would implement
each requirement.

| REQ | Changed design sections | Proposed schema/API changes | Test/verification cases | K1007-007 phase |
|---|---|---|---|---|
| R01 e assumption | generation-rules §2.2 (R-CMP-E1/E2), §2.4; ref-frame §2.4 | none (provenance note text) | golden vectors: generated e=0 labeled; observed e=0 preserved distinct | G1 |
| R02 frames | ref-frame §1–§2; generation-rules R-CMP-I1/I2/OM1; data-gap §2 note | `reference_frame` column in proposed §6.3 | frame-tag tests; 6 values >90° preserved; band policy | G1 |
| R03 epoch/phase | ref-frame §3; generation-rules R-CMP-M0-1/2, EP1 | none (config E0) | BJD↔epoch round-trip; Tperi-present/absent cases | G1 |
| R04 Approach B | architecture §4; generation-rules R-BELT-04/05; schema-review §4/§6.1–6.2 | DML `asteroid` seed; DDL `belt_members`; code R1+limits | membership unambiguity; ≤50 enforcement; asteroid orbit CHECKs | G0 gate → G1/G2 |
| R05 heuristics | generation-rules §3–§5 (zero-valid, no silent fill), §5.2 | none | zero-count validity; distribution determinism | G1 |
| R06 caps | generation-rules R-PLN-01, §4; schema-review §4 row 11/§4.2 | code: config-driven Limits{15,20/planet,10,50} | limit enforcement; over-cap observed behavior | G1 |
| R07 companions | generation-rules §6; architecture §2 stage 4; data-gap §5 | none (schema OK); code R1 triple extension (OQ-3) | companion determinism; Holman–Wiegert bounds; flag/skip path | G1 |
| R08 eligibility | generation-rules §2.0; data-gap §3–§4; architecture §2/§2.1 | DDL `catalog_eligibility` (§6.4) | 2 known exclusions w/ reason codes; records untouched | G1 |
| R09 pipeline | architecture §2 (7 stages + dependency rule + scalability) | none | stage-ordering tests; provisional→final completion | G1 |
| R10 provenance | ref-frame §4; schema-review §2.1/§6.3; generation-rules §2.4 | DDL `orbit_element_provenance` (§6.3) | mixed-source never wholly-observed; shape CHECKs | G2 (after G0 gate) |
| R11 safety/validation | architecture §6; generation-rules R-STB-06; roadmap G3/G4 | none | dry-run read-only proof; preview content; immutability audit | G3 |
| R12 traceability | final-report §7–§8; progress Part II §5–§9 | none | coverage grep (Phase 3 evidence) | this revision |

Verification evidence for this revision: `evidence/design-revision-preflight.md`
(Phase 0) and `evidence/design-revision-verification.md` (Phase 3).

## 9. Requested owner review — and STOP

The revised design baseline is ready for owner review. Requests:

1. Review the revised documents and the traceability matrix (§7–§8).
2. Decide OQ-1…OQ-6 (or defer explicitly).
3. Approve (or amend) the proposed migrations/seeds (schema-review §6) —
   these gate K1007-007 phases, they are not approved by reviewing this
   design.
4. Confirm the proposed K1007-007 initial slice (implementation-roadmap
   G5) or specify a different scope.

**STOP.** No commit, no implementation, no migration, no import, no
persistence. Design approval and K1007-007 implementation authorization
remain separate owner acts.
