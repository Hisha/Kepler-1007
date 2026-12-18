# K1007-006 — Generation rules (REQ-006-003 … REQ-006-008)

Every rule below has an ID, a condition, an action with formula (or an
explicit "design heuristic" label), and its provenance output. Rules are
written so a future implementation can encode them 1:1 as pure functions of
(input data, generation config, seed) — the determinism architecture is in
`architecture-proposal.md` §3.

**Revision status (2026-12-15):** revised under the design-revision
assignment (REQ-006-R01…R12). Markers: **[REVISED]** = changed by owner
decisions; **[SUPERSEDED]** = earlier rule kept for history, explicitly
replaced. New sections: §2.0 eligibility gate (R08), §6 companion-star
generation (R07). Frame/time semantics: `reference-frame-and-provenance.md`.

Data priority (assignment §3.1) governs every rule: **preserve observations >
derive from observations > generate plausible assumptions.** No rule below
replaces an observed value; derivations only fill gaps and record their
inputs; generated values always carry generation metadata.

## 1. Notation and constants

- Physical constants are read from `game_constants` (never hardcoded):
  G = 6.67430e-11 m³·kg⁻¹·s⁻², AU = 1.495978707e11 m, M☉ = 1.98847e30 kg,
  M⊕ = 5.9722e24 kg, M_J = 1.8982e27 kg, R⊕ = 6.371e6 m, R☉ = 6.957e8 m,
  L☉ = 3.828e26 W, `moon_mass_kg` = 7.342e22 kg.
- Stellar mass: `M_star = st_mass · M☉` where `st_mass` observed; unit
  conversions per K1007-004 §8. `L_star = 10^{st_lum} · L☉` (st_lum is
  log₁₀(L/L☉) — K1007-004 §8, decisive-evidence documented there).
- `frac(x)` = x − floor(x) ∈ [0, 1); angles are normalized to [0, 360)
  (rule R-STB-04).
- "Seeded stream" = the deterministic RNG defined in
  `architecture-proposal.md` §3.2; every "uniform" draw names its stream.

## 2. Orbital completion rules (REQ-006-003)

Applies to the observed planets of **eligible** systems — 213 of the 215
today (2 planets excluded via §2.0; data-gap-analysis §2–§4). Each rule
produces one `orbits` column plus its provenance record.

### 2.0 Eligibility gate (**[NEW, R08/R09 stage 2]**)

Completion runs **only for systems that pass catalog eligibility**:

- **R-ELIG-01 eligibility test.** A NASA-based system is eligible when its
  host-star mass is (a) directly observed (`st_mass` reported), or (b)
  defensibly derivable from sufficient observations under documented rules.
  Today rule (b) has no documented derivation in this design — the Teff-based
  mass relation exists but is a heuristic and is **not** promoted (that would
  reintroduce the placeholder the owner rejected; residual question OQ-6).
  Current outcome: 99/101 systems eligible; 2 excluded
  (hosts `2MASS J11011926-7732383`, `2MASS J16262785-2625152`).
- **R-ELIG-02 exclusion handling.** Excluded systems receive **no orbit rows
  and no generated bodies in this generation** (fail-closed; the 2 current
  cases have no defensible mu anyway — their planets lack P *and* the host
  lacks mass). Records are never deleted or modified; the exclusion reason +
  basis hash are recorded durably (proposed `catalog_eligibility` table,
  schema-review §6.4) and in the run report/preview. Gating completion (vs
  completing via MU1-only paths) is OQ-6 — the proposed default is the
  fail-closed gate above.
- **R-ELIG-03 companion-mass independence (R07).** Generated companion
  masses are a separate case: a companion's *generated* mass never
  disqualifies an otherwise eligible host, and the host's eligibility never
  depends on companions existing.
- **R-ELIG-04 replacement candidates.** For future catalog imports,
  replacement-candidate selection is deterministic (architecture-proposal
  §2.1); the current 101 systems are a baseline, not a permanent ceiling.

### 2.1 Scale elements (a, P)

- **R-CMP-A1** — `pl_orbsmax` present (198/215):
  `a_m = pl_orbsmax · AU`. Observed value, preserved verbatim.
  Provenance: observed; `derived_from_observation_id` → the pl_orbsmax row.
- **R-CMP-A2** — `pl_orbsmax` absent, `pl_orbper` present (17/215; all 17
  hosts have `st_mass` — evidence file):
  `a = (mu · P² / (4π²))^{1/3}` (Kepler III, two-body; mu per R-CMP-MU).
  P in seconds, mu in m³/s². Provenance: **derived**; inputs recorded:
  pl_orbper observation (value + uncertainty), host st_mass observation
  (value + uncertainty), formula ID. `orbit_provenance='catalog_derived'`
  under R-CMP-PROV.
- **R-CMP-A3** — both absent: 0 cases today (`neither_period_nor_a = 0`).
  Unreachable; if a future catalog produces one, the rule **fails closed**:
  the planet gets no orbit row, is listed in the run report as
  `uncompleted`, and is never given a fabricated scale.

- **R-CMP-P1** — `pl_orbper` absent, `pl_orbsmax` present (16/215 of the
  18 have host `st_mass`):
  `P = 2π · sqrt(a³ / mu)` (mu per R-CMP-MU). Provenance: **derived**,
  inputs recorded as in R-CMP-A2.
- ~~**R-CMP-P2** — `pl_orbper` absent, `pl_orbsmax` present, host `st_mass`
  absent (2/215: planet `2MASS J11011926-7732383 b` and `KOINTREAU-4 b`,
  host `2MASS J16262785-2625152`): P derived as in R-CMP-P1 with
  `M_star = 1 M☉` placeholder, `mu_source='estimated'`, flagged in the run
  report (OD-8).~~ **[SUPERSEDED 2026-12-15 by REQ-006-R08 — conflict C02:
  no universal 1 M☉ placeholder.** These 2 planets' systems fail the §2.0
  eligibility gate (no host mass; no observed P ⇒ MU1 inapplicable ⇒ no
  defensible mu under any rule) and are excluded from playable selection
  with recorded reasons; their stored records are untouched. Replacement
  candidates for future catalogs: R-ELIG-04.]**
- **R-CMP-P3** — both absent: as R-CMP-A3 (fail closed).

### 2.2 Shape and orientation elements (e, i, Ω, ω, M0, epoch)

- **R-CMP-E1** — `pl_orbeccen` absent (37/215): `e = 0` (circular).
  **[REVISED R01]** The e=0 fill is a **generated assumption**, never an
  observed NASA value; it is labeled as such in provenance (class
  `generated`, assumption note "circular assumption"). Because periapsis
  direction is undefined for a circular orbit, the canonical convention
  **ω = 0** applies (config constant; `reference-frame-and-provenance.md`
  §2.4). Config alternative: sample e from the observed-e distribution of
  planets in the same system (when ≥ 1 observed e exists), seeded. **Distinct
  from observed reported e=0** (e.g., Kepler-1007 b): that value is preserved
  verbatim as an observation (R-CMP-E2) and is provenance-distinct from the
  generated assumption (R01; conflict C09).
- **R-CMP-E2** — `pl_orbeccen` present (178/215): preserved verbatim
  (catalog e is frequently 0-by-assumption for RV solutions; that is the
  reported value and is preserved as reported — class `observed`).
- **R-CMP-I1** — `pl_orbincl` absent (98/215): generated inclination in the
  **system reference plane** frame. **[REVISED R02]** The original flat
  "`i = 0°`" default is replaced by the configurable inclination-band policy
  (`reference-frame-and-provenance.md` §2.3): default ~90% of generated
  planets within 0–5° of the system plane, configurable remainder spread
  over moderate (5–40°), polar (near 90°), and retrograde (> 90°) bands;
  **all frequencies are config knobs and zero in any band is valid** (R05);
  mostly near-coplanar, nonmandatory excursions (R02).
- **R-CMP-I2** — `pl_orbincl` present (117/215): preserved verbatim.
  ~~[SUPERSEDED — conflict C04] "catalog inclination is sky-relative; the
  game stores it as the 3D inclination relative to the system reference
  plane" conflated the two frames.~~ **[REVISED R02]** The observed value is
  a **sky-frame** observable (line-of-sight convention: 0° face-on, 90°
  edge-on/transit, >90° retrograde-labeled branch) and is stored verbatim
  with its frame recorded; it is **never** reinterpreted as a system-plane
  angle. Kepler-1007 b's 89.94° = near-edge-on transit geometry as seen
  from Earth, *not* a nearly polar orbit relative to the system's other
  planets. The 6 reported values > 90° are preserved as reported. Star-spin
  misalignment is never equated with planet-to-planet mutual inclination —
  the snapshot contains no stellar spin data, and none is introduced as a
  proxy. Per-row frame composition: `reference-frame-and-provenance.md`
  §2.2.
- **R-CMP-OM1** — Ω: **always generated.** The source publishes no node
  column for any planet (0/215 — gap analysis §2), so `Ω ~ uniform[0, 360)`
  from the per-planet seeded stream. This is forced generation, not a
  preference. **[REVISED R02]** Deterministic handling of unknown Ω: the
  draw is recorded as `generated` with frame tag `unspecified-completion`
  for observed-completion rows (it is not an observation of the sky-frame
  node); ascending-node convention per `reference-frame-and-provenance.md`
  §2.2 (Murray & Dermott 1999 standard).
- **R-CMP-W1** — ω: **always generated** (same rationale):
  `ω ~ uniform[0, 360)`; canonical 0 when the row's e is the generated e=0
  assumption (R-CMP-E1 / R01).
- **R-CMP-M0-1** — `pl_orbtper` present (77/215) and the §3 time convention
  accepted: `M0 = 360 · frac((E0 − Tperi) / P)`, where Tperi is BJD (days),
  P in days, and `E0` is the config epoch-anchor constant (default
  2450000.0 BJD). **[REVISED R03]** Derivation is valid **iff** a phase
  anchor is reported and the time-scale/anomaly conventions are compatible
  (`reference-frame-and-provenance.md` §3.2–§3.3): the declared BJD↔
  `epoch_game_us` conversion (game time zero ⟺ BJD E0) is exactly what makes
  a reported Tperi constrain phase at game epoch. Inputs recorded (Tperi
  observation + uncertainty, P source); relative phases between planets
  sharing the E0 convention are preserved. Low-quality Tperi anchors (uncertainty
  exceeding a config fraction of P) are flagged in the run report.
- **R-CMP-M0-2** — `pl_orbtper` absent (138/215): `M0 ~ uniform[0, 360)`,
  seeded, labeled **generated**. ~~Rationale: a single periapsis time
  relative to BJD constrains no phase without a BJD↔game-clock mapping…~~
  **[REVISED R03 — the old rationale was self-contradictory with M0-1
  (conflict C07): with the §3 mapping declared, a reported Tperi *does*
  constrain phase. The corrected statement: a period alone never determines
  absolute phase — P fixes only the rate n = 360°/P; with no anchor, no
  derivation is attempted and inventing one per planet would be
  pseudo-derivation.]**
- **R-CMP-EP1** — epoch: `epoch_game_us = 0` for every completed row (D3).
  The game clock (K1007-003 §5.11) starts at 0; a common epoch keeps the
  relative-phase structure from R-CMP-M0-1 meaningful and satisfies
  `ck_orbit_epoch`. **[REVISED R03]** The BJD↔game-time mapping is now
  explicit: `epoch_game_us = (t_BJD − E0) · 86 400 · 10⁶` with game time
  zero ⟺ `t_BJD = E0` (config constant, default 2450000.0; owner-tunable —
  OQ-4). Game time zero means "the generation epoch E0", not a physical
  epoch claim; the convention and its linear nature are documented in
  `reference-frame-and-provenance.md` §3.1.

### 2.3 Gravitational parameter (mu)

Priority chain (agent decision D2), first applicable rule wins:

- **R-CMP-MU1** — both a and P observed (the largest observed group):
  `mu = 4π² · a³ / P²` — the exact two-body inversion of Kepler III; needs
  no mass at all. `mu_source='derived_from_relative_orbit'`.
  Cross-check (record, never modify): compare with `G·(M_star + M_pl)` when
  masses exist; a mismatch beyond the configured tolerance (default 10%) is
  flagged in the run report as a catalog-inconsistency note.
- **R-CMP-MU2** — host `st_mass` present: `mu = G · (M_star + M_pl)`
  (K1007-003 §6.4 rule 1, test-particle convention extended by the body
  mass when known). `mu_source='derived_from_parent_mass'`. Planet mass is
  the reported M·sin i value (caveat documented, K1007-004 §5.4); it is
  never inflated by an assumed sin i.
- ~~**R-CMP-MU3** — host `st_mass` absent (2 hosts) and MU1 not applicable:
  `M_star = 1 M☉` placeholder, `mu = G · (M☉ + M_pl)`,
  `mu_source='estimated'`, flagged (OD-8). A Teff-based mass relation exists
  in principle but is a heuristic; it is **not** proposed as default — the
  owner may opt in (OD-8).~~ **[SUPERSEDED 2026-12-15 by REQ-006-R08 —
  conflict C02: no universal placeholder.** The 2 affected systems fail the
  §2.0 eligibility gate and are excluded from playable selection (no mu is
  invented for them); the Teff-based relation is not promoted to a default
  (OQ-6 records the residual question). `mu_source='estimated'` remains in
  the DB enum for future documented uses but the generator never emits it
  under the current rules.]**

### 2.4 Row-level provenance composition — **[REVISED R10]**

- **R-CMP-PROV** — `orbit_provenance` is a single ENUM per row (coarse
  summary); mixed rows resolve deterministically:
  - any element observed or derived-from-observation ⇒ `'catalog_derived'`;
  - no element observation-derived (fully generated body) ⇒ `'generated'`;
  - `'adjusted'` is **never** produced by this design (it would mean an
    observed value was altered — prohibited);
  - `'manual'` is owner/operator territory, never produced by the generator.
  **[REVISED R10]** This ENUM is **not** the durable per-property record:
  R10 requires the four-way observed/derived/estimated/generated
  distinction per element, and forbids labeling mixed-source rows as wholly
  observed. The durable model is the proposed `orbit_element_provenance`
  table (schema-review §6.3; `reference-frame-and-provenance.md` §4; OQ-2).
  **Interim (pre-migration) behavior:** the run report carries the full
  per-element composition and the row ENUM remains the coarse summary —
  documented as an interim limitation, not as sufficient provenance.
- **R-CMP-REC** — `derived_from_observation_id` points at the **dominant**
  observed input, chosen deterministically as the first present observation
  in the fixed order [pl_orbsmax, pl_orbper, pl_orbtper, pl_orbeccen,
  pl_orbincl]. Every derivation additionally records its *full* input set
  (observation IDs, values, units, uncertainties) in the generation run
  report (architecture-proposal §5) **and**, once §6.3 is approved, one
  element-level row per derived element (source observations, formula ID,
  frame where applicable). The run report is complementary, never the sole
  durable record (R10).

### 2.5 Completion outcome bookkeeping

Every observed planet of an **eligible** system (213 today) must end in
exactly one state: `completed` (full orbit row), `uncompleted` (fail-closed,
R-CMP-A3/P3 — none today), or `blocked` (unexpected data condition). Planets
of **excluded** systems end in state `excluded` (R-ELIG-02 — 2 today, with
reason codes). The state + reason for each planet goes into the run report
and preview; the DB gets orbit rows only for `completed` planets (and
eligibility decisions durably once §6.4 is approved).

## 3. Planet generation rules (REQ-006-006)

Population limit: 0–15 planets per system — **game-design constraint, not a
physical law** (assignment §3.2). Observed planets are never deleted to
satisfy any limit; zero-planet systems are valid.

- **R-PLN-01 count.** `N_obs` = observed planets (live max = 6; distribution
  64×1 … 14×5, 6×6 — evidence file). `N_gen ~ seeded distribution over
  [0, 15 − N_obs]` (config v1 default: target 3–6 additional where the gap
  allows; **zero is always allowed** — R05: counts are configurable
  heuristics, never silent fill-to-cap). If `N_obs > 15` (impossible today;
  max observed = 6 — revision preflight DR-00c): **fail closed** — keep all
  observed planets, generate none, report. Never delete or modify observed
  bodies to satisfy a cap (R06). **[REVISED R06]** The 15-per-system limit
  is owner-confirmed and config-driven; the current `Limits{12,20,15}` code
  conflict is tracked in schema-review §4.2 item 2 (proposed change, not
  made here).
- **R-PLN-02 placement.** Sort all planets (observed + generated) by `a`.
  Each generated planet is placed in a gap satisfying R-STB-01 (mutual Hill
  spacing) against *all* existing neighbors. Candidate region:
  `[max(a_min_obs/3, inner_floor), outer_bound]` where `inner_floor` and
  `outer_bound` are config (defaults: 0.05 AU and 10 × a_max_obs —
  **game-design knobs, not physics**; the assignment forbids a fixed maximum
  system radius, so the outer bound is configurable and may be disabled).
  Bounded attempts (config, default 200 per planet); on exhaustion the
  planet is skipped and reported — never force-fitted.
- **R-PLN-03 mass.** Bimodal seeded draw (config): rocky class
  `M ~ logU[0.1, 10] M⊕`; giant class `M ~ logU[0.3, 12] M_J`. Class
  probability depends on position relative to the ice line (§5.3): inside →
  rocky-favored; outside → giant-favored. **Heuristic** (composition/
  occurrence shaping), labeled as such; the physics inputs (ice line) are
  cited, the distribution shapes are design knobs (OD-5).
- **R-PLN-04 radius.** From mass via the configured mass–radius relation
  (default: rocky `R = R⊕ · (M/M⊕)^0.3`; giant `R = 1.0 R_J · U[0.9, 1.1]`).
  **Heuristic** — a design knob standing in for real mass–radius relations;
  quality `radius_quality='generated'`.
- **R-PLN-05 e, i for generated planets.** `e ~ U[0, e_max)` (default
  `e_max = 0.1`). **[REVISED R02]** `i` follows the system-plane
  inclination-band policy (`reference-frame-and-provenance.md` §2.3):
  seeded band assignment — default ~90% within 0–5° of the system plane,
  configurable remainder over moderate (5–40°) / polar (near 90°) /
  retrograde (> 90°) bands; band frequencies are config knobs, **zero in
  any band is valid**, and the bands are game-design choices, not occurrence
  rates (R05). Ranges satisfy the `orbits` CHECKs (R-STB-04). Observed
  sky-frame inclinations take no part in this policy (preserved, not
  regenerated).
- **R-PLN-06 provenance.** Body: `body_provenance origin='generated'` +
  `generation_run_id` + `body_seed` (UNIQUE anchor); mass/radius quality
  `'generated'`. Orbit: `orbit_provenance='generated'`,
  `mu_source='derived_from_parent_mass'` (R-CMP-MU2 — generated planets
  always have a known host mass by construction; MU1/MU3 do not apply).
- **R-PLN-07 designation.** `local_designation`: next unused planet letter
  after the observed maximum (b, c, d, … skipping occupied), deterministic;
  `UNIQUE(system_id, local_designation)` fails closed on collision.
- **R-PLN-08 zero-planet systems.** Valid state; the generator produces
  nothing for them (no rule requires ≥ 1 planet). All 101 selected systems
  currently have ≥ 1 observed planet; the rule exists for future catalogs.

## 4. Moon and belt rules (REQ-006-007, REQ-006-008)

### 4.1 Moons

Limit: 0–20 moons **per planet** — game-representation limit only
(assignment §3.2; OD-6 reconciles the code's per-system `Limits`).

- **R-MOON-01 count.** Per planet: `N_moons ~ Bernoulli(p_class) · U[1, 20]`
  (config; default class probabilities: giant 0.8, sub-Saturn 0.4,
  terrestrial 0.1 — **heuristic** knobs, OD-5). Observed moons (none exist
  today) would be preserved and never deleted; the cap applies to the total.
- **R-MOON-02 Hill-bounded placement.** For planet (a_pl, e_pl, M_pl) around
  star mass M_star:
  `r_H = a_pl · (1 − e_pl) · (M_pl / (3 · M_star))^{1/3}` (Hill sphere;
  Murray & Dermott 1999).
  Outer stability bound (prograde):
  `a_crit = 0.4895 · r_H · (1 − 1.0305 · e_pl − 0.2738 · e_sat)`
  (Domingos, Winter & Yokoyama 2006; e_sat = generated moon eccentricity,
  default small, config).
  Inner bound: fluid Roche limit `d_R = 2.44 · R_pl · (ρ_pl / ρ_sat)^{1/3}`
  (classical fluid result; rigid variant 1.26·R_pl·(2ρ_pl/ρ_sat)^{1/3} is
  tighter — fluid chosen as the conservative exclusion).
  Moon semi-major axes drawn in `[max(d_R, f_in · r_H), min(a_crit, f_out ·
  r_H)]` (config f_in/f_out default 0.05/0.95 — heuristic shaping inside the
  physical window). If the window is empty (e.g., d_R ≥ a_crit, or r_H too
  small for any moon): the planet hosts **no moons** — skip + report; never
  place inside Roche or beyond a_crit.
- **R-MOON-03 mutual spacing.** With ≥ 2 moons: adjacent moons satisfy
  R-STB-01 computed moon–moon (Hill radius using planet mass). Bounded
  attempts; failure → fewer moons, reported.
- **R-MOON-04 mass/radius.** `M_moon ~ logU[1e-4, 1e-2] · M_pl` (config
  default — heuristic) with fallback `moon_mass_kg` when the planet mass is
  unknown; radius from configured density (default 2500 kg/m³ rocky —
  heuristic). Quality `'generated'`.
- **R-MOON-05 orbit.** Parent = planet (R1 allows moon→planet);
  `mu = G · (M_pl + M_moon)` (K1007-003 §6.4 rule 1),
  `mu_source='derived_from_parent_mass'`; `orbit_provenance='generated'`;
  angles/epoch per R-CMP-OM1/W1/M0-2/EP1 (all generated; no observations
  exist for moons).
- **R-MOON-06 designation.** `local_designation = "<system> <planet>
  moon-<k>"` (k from 1, deterministic); display name
  `"<planet display> <k>"`.

### 4.2 Asteroid belts — **[REVISED R04: Approach B chosen]**

Limits: **0–10 belts per system, 0–50 individual asteroids per belt**
(owner-confirmed caps, R06) — game-design constraints. Every belt, and every
asteroid, is generated content (no observed component exists — gap analysis
§6). ~~The A/B/C representation comparison and recommendation are in
`architecture-proposal.md` §4; the rules below assume the recommended
**Approach A**…~~ **[SUPERSEDED: the owner chose Approach B — conflict C01.
The rules below now specify Approach B; the superseded Approach A rules
R-BELT-04A/05A are retained struck-through for history.]**

- **R-BELT-01 count.** `N_belts ~ seeded distribution over [0, 10]` (config
  default: mostly 0–2, rarely more — heuristic, OD-5).
- **R-BELT-02 placement.** Candidate zones: dynamically empty gaps between
  adjacent planets (spacing ≥ R-STB-01 criterion from both edges) and the
  region beyond the outermost planet (up to the config outer bound). Belt
  reference orbit: `a_ref` = zone center; radial extent `[inner, outer]`
  from the zone (config fractions). Ice-line association (heuristic): belts
  whose extent straddles or lies beyond the ice line (§5.3) get icy
  composition (density config), interior belts rocky — recorded in
  `asteroid_field_properties.particle_density_per_m3` and the run report.
- **R-BELT-03 belt orbit row.** Body type `asteroid_field` (seeded type);
  orbit parent = star (R1 allows asteroid_field→star/barycenter);
  `mu = G · M_star` (belt mass unknown → test particle, K1007-003 §6.4),
  `mu_source='derived_from_parent_mass'`; `orbit_provenance='generated'`;
  e ~ U[0, 0.05), i ~ U[0, 2°] (config — heuristic); angles/epoch per
  R-CMP-OM1/W1/M0-2/EP1. Plus one `asteroid_field_properties` row
  (inner_radius_m, outer_radius_m, particle_density_per_m3 — all CHECKs
  satisfiable by construction: outer > inner > 0).
- **R-BELT-04 Individual asteroids (Approach B — [REVISED R04]).** N ≤ 50
  (config; cap enforced by planner + proposed `ck_bm_slot`). Each asteroid
  is a **persistent body**: a `celestial_bodies` row (type `asteroid` —
  requires the §6.1 seed DML) with its own `orbits` row, plus a `belt_members`
  row (proposed §6.2) binding it unambiguously to its belt. Generation:
  asteroid k (k = 0..N−1, stable `slot_index`) draws from the seeded stream
  keyed by (seed, belt_id, k):
  `a_k = inner + (outer − inner) · u_k` with `u_k = frac(hash_stream(seed,
  belt_id, k))`; `e_k ~ U[0, 0.05)`; `i_k ~ U[0, 2°]` about the belt plane;
  Ω/ω/M0 uniform. Orbit parent = star or system barycenter (R1 extension —
  **not** the belt body: the belt is a membership site, not a dynamical
  parent; making it the parent would conflate membership with dynamics and
  break mu semantics — OQ-1c rejected). `mu = G · M_parent` (test particle;
  asteroid mass negligible), `mu_source='derived_from_parent_mass'`;
  `orbit_provenance='generated'`; element classes `generated` (R10).
  Membership survives belt motion because `belt_members` references body
  ids, not positions (R04: "membership and relative positioning must be
  unambiguous as objects move"). Designations: `"<system> belt-<j>/ast-<k>"`
  deterministic, UNIQUE-safe.
- **R-BELT-05 belt as warpable site.** The belt body (type `asteroid_field`)
  keeps its reference orbit (R-BELT-03) and `asteroid_field_properties`
  extent; it is the persistent, identifiable, warpable site. Warp/mining/
  depletion/respawn/propagation are **not** implemented (future assignments —
  R04 explicitly defers them); the schema and membership model above are
  sufficient for them later without further DDL.
- ~~**R-BELT-04A (Approach A)** — asteroids as pure functions of (belt
  orbit, seed, k) with identity `(belt body_id, k)` and no per-asteroid DB
  rows.~~ ~~**R-BELT-05A upgrade paths A→B/A→C.**~~ **[SUPERSEDED 2026-12-15
  by R04 — retained for history only; see architecture-proposal §4 for the
  comparison table and the supersession rationale (conflict C01).]**

## 5. Stability screening, normalizations, heuristics, references

### 5.1 Screening rules (REQ-006-005)

Screening applies to **generated content only** (agent decision D5):

- **R-STB-01 mutual Hill spacing.** For adjacent orbits (inner/outer) about
  a common parent: mutual Hill radius
  `R_H,mix = ((m_in + m_out) / (3 · M_parent))^{1/3} · (a_in + a_out)/2`;
  require `Δ = (a_out − a_in) / R_H,mix ≥ K_min`. Default `K_min = 2√3 ≈
  3.464` — the Gladman (1993) critical spacing for Hill stability of two
  planets on initially circular coplanar orbits (equal-mass limit; the exact
  boundary depends on mass ratio, and long-term survival additionally depends
  on resonance overlap — a config design margin above K_min is available).
  Applied to: generated–observed and generated–generated planet pairs
  (R-PLN-02), moon–moon pairs (R-MOON-03), belt edges vs nearest planet
  (R-BELT-02/03).
- **R-STB-02 moon bounds.** Domingos prograde critical + Roche exclusion
  (R-MOON-02). Retrograde moons are not generated (prograde-only policy,
  config).
- **R-STB-03 resonance note.** Mean-motion resonance locations follow
  `a_out/a_in = (p/q)^{2/3}` (Murray & Dermott 1999). The design does **not**
  force resonant placement; the K_min criterion approximately excludes
  resonance-overlap zones for equal-mass neighbors. Optional config: reject
  generated planets within δ of a low-order MMR with an observed planet
  (default off — heuristic toggle).
- **R-STB-04 element normalization (generator invariant).** Before writing:
  angles `mod 360 → [0, 360)`; `e ∈ [0, 1)` strictly; `i ∈ [0, 180]`;
  `a > 0`; `mu > 0`; `epoch ≥ 0`. Every generated value is constructed to
  satisfy the `orbits` CHECKs by construction; the normalizer is a
  last-resort guard whose activation is logged (any activation = bug).
- **R-STB-05 observed orbits are never screened or adjusted.** An observed
  configuration that would fail K_min is preserved as reported and flagged in
  the run report (preservation outranks stability).
- **R-STB-06 screening is not proof (**[NEW, R11]**).** All analytic
  stability filters in these rules (mutual Hill spacing, Domingos bound,
  Holman–Wiegert critical axes) are **necessary-condition screening tools,
  not proof of long-term N-body stability**. Known limits: K_min is a
  near-coplanar/near-circular/equal-mass-leaning criterion — moderately or
  highly inclined hierarchies admit secular (Kozai–Lidov-type) oscillations
  that Hill spacing does not screen; resonance-overlap effects are only
  approximately excluded; multi-planet long-term integrations are out of
  scope. The preview/report states this limitation explicitly; long-term
  N-body verification is a future (K1007-007+) concern.

There is **no fixed maximum system radius** anywhere in these rules: the only
radial bounds are configurable game-design knobs (R-PLN-02 outer_bound,
R-BELT-02 zones), each labeled as such.

### 5.2 Heuristic register (explicit, REQ-006-005) — **[REVISED R05]**

The following are **game-design heuristics — not established astronomical
occurrence rates** — and are config-tunable: e=0 generated-assumption default
(R01); inclination-band frequencies (near-coplanar/moderate/polar/retrograde —
R02); bimodal planet mass distribution and its ice-line dependence (R-PLN-03);
mass–radius exponent (R-PLN-04); generated e range and Ω/ω/M0 uniform draws
(R-PLN-05, R-CMP-OM1/W1/M0-2); moon probability table (R-MOON-01); moon
mass-ratio window and density (R-MOON-04); inner/outer shaping fractions
f_in/f_out (R-MOON-02); belt count/zone placement and ice-line composition
association (R-BELT-01/02); asteroid per-belt e/i ranges (R-BELT-04);
K_min margin choice above 2√3 (R-STB-01); MMR-avoidance toggle (R-STB-03);
outer-bound multipliers (R-PLN-02); companion mass-ratio/separation/
eccentricity draw bounds (§6); epoch anchor E0 and the canonical ω=0
convention (R01/R03). **Zero is valid for planets, moons, and belts in every
distribution** (R05); no rule silently fills to a cap. Physics-based elements
(Kepler III, Hill sphere, Gladman criterion, Domingos bound, Holman–Wiegert
critical axes, Roche limit, radiative equilibrium) are cited below and are
not heuristics — their *application choices* (which bodies get screened, by
how much margin) remain design decisions.

### 5.3 Ice line / irradiation (used by R-PLN-03, R-BELT-02)

Primary (per-star, radiative equilibrium): water-ice condensation at
`T_ice = 170 K` (Hayashi 1981 MMSN snow-line temperature; Podolak & Zucker
2004 argue ~145 K — the config carries the threshold, default 170 K).
Solving the standard radiative-equilibrium temperature
`T_eq = T_star · sqrt(R_star / (2a)) · (1 − A)^{1/4}` (albedo A default 0)
for a gives the per-star ice line:
`a_ice = (R_star / 2) · (T_star / T_ice)² · sqrt(1 − A)`.
Self-consistency: for the Sun (T=5772 K, R=R☉, A=0) this yields ≈ 2.7 AU —
the classic Hayashi value. Fallback when `st_rad`/`st_teff` absent (5 hosts):
`a_ice ≈ 2.7 AU · sqrt(L_star / L☉)` (Hayashi-scaled heuristic), flagged.
Equilibrium-temperature cross-checks for observed planets use the same
formula with observed a (recorded in the run report; `pl_eqt` remains
observation-only per K1007-004 §6.3).

### 5.4 References

1. Murray, C. D. & Dermott, S. F., *Solar System Dynamics*, Cambridge
   University Press (1999) — Hill sphere and mutual Hill radius definitions;
   mean-motion resonance locations `(p/q)^{2/3}`.
2. Gladman, B., 1993, Icarus, 106, 247 — "Dynamics of systems of two close
   planets": Hill stability of compact two-planet systems; critical spacing
   ≈ 2√3 mutual Hill radii (circular/coplanar, equal-mass limit; boundary
   depends on mass ratio). Verified via secondary citations during this
   assignment (see progress log entry 3).
3. Domingos, R. C., Winter, O. C. & Yokoyama, T., 2006, MNRAS, 373, 1227 —
   long-term satellite stability: prograde critical semimajor axis
   `a_crit ≈ 0.4895 · r_H · (1 − 1.0305 e_p − 0.2738 e_sat)`. Verified via
   the ADS/arXiv record during this assignment.
4. Hayashi, C., 1981, Prog. Theor. Phys. Suppl., 70, 35 — MMSN snow line
   ≈ 2.7 AU at T ≈ 170 K; Podolak & Zucker 2004 (≈ 145 K variant) as the
   documented alternative threshold.
5. Fluid Roche limit `d = 2.44 · R_p · (ρ_p/ρ_s)^{1/3}` (rigid variant
   `1.26 · R_p · (2ρ_p/ρ_s)^{1/3}`) — classical result; verified against
   multiple standard references during this assignment.
6. Kepler's third law / two-body mu conventions — internal convention,
   K1007-003 `phase-a-proposal.md` §6.4 (mu = G(M_parent + M_body) when both
   known; relative-orbit inversion for binaries).
7. Radiative equilibrium temperature — standard stellar-irradiation balance;
   self-consistency against the solar value documented in §5.3.
8. Holman, M. J. & Wiegert, C. A., 1999, "Long-Term Stability of Planets in
   Binary Systems", Astronomical Journal 117:621–628 (arXiv:astro-ph/9809315)
   — fitted critical semimajor axes for S-type (circumstellar) and P-type
   (circumbinary) test particles as functions of binary mass ratio and
   eccentricity. Used by §6 companion screening. **Web-verified before
   citation** (revision preflight DR-00f).

Formulas 2–5 are physical results with cited provenance; their **application
choices** (which bodies get screened, by how much margin, for which game
purpose) are design decisions labeled in §5.2.

## 6. Companion-star generation (**[NEW, R07 — stage 4; runs before any planet/moon/belt generation]**)

Scope: the 15 multi-star systems (sy_snum ≥ 2) whose secondary components
were not imported (data-gap-analysis §5). The owner decision supersedes the
original deferral (OD-7; conflict C03): multi-star systems are **not**
categorically excluded.

- **R-CMPN-01 trigger and inputs.** For each eligible system with
  `sy_snum >= 2` and no imported secondary records: generate
  `sy_snum − 1` stellar components. Inputs: observed primary parameters
  (mass mandatory via eligibility; Teff/spectral type where reported),
  known observed planets (a, mass), config draw bounds.
- **R-CMPN-02 mass sampling.** Companion mass drawn from a seeded
  distribution constrained by (a) stellar-evolution consistency — the
  sampled pair must lie on plausible main-sequence/pre-main-sequence
  combinations for the system age proxy (config: primary-mass-anchored mass
  ratio `q ~ U[q_min, 1]`, default `q_min = 0.08`, the hydrogen-burning
  limit; exact bounds are config knobs, R05); (b) observational constraints
  where they exist (none in the current snapshot for secondaries — only
  sy_snum). Quality: `mass_quality='generated'`, never `'measured'`.
- **R-CMPN-03 orbital configuration.** Binary separation `a_bin` and
  eccentricity `e_bin` drawn within config bounds (defaults: a_bin such that
  the binary is resolved-but-bound, e_bin ~ U[0, 0.6]); hierarchy: system
  **barycenter** introduced; primary + companion(s) orbit it (R1 allows
  star→barycenter; no schema change — schema-review §4 row 15). Triples
  (4 systems, sy_snum = 3): hierarchical configuration (inner binary +
  outer companion) proposed — requires the R1 extension
  barycenter→barycenter (**code**, OQ-3); if the owner declines triples,
  those systems are flagged/skipped per R-CMPN-06.
- **R-CMPN-04 stability screening.** Existing observed/generated planet
  orbits are screened against the new binary using the Holman & Wiegert
  (1999) critical semimajor axes: S-type planets must sit outside the
  critical radius for the (q, e_bin) draw; P-type planets (orbiting the
  central barycenter) must sit beyond the P-type critical radius. Screening
  follows R-STB-06: necessary-condition filter, not proof. The binary's own
  mu uses the relative-orbit convention (K1007-003 §6.4) once (a_bin, P_bin)
  are drawn self-consistently via Kepler III.
- **R-CMPN-05 ordering (R09 dependency rule).** Companions exist **before**
  stage-5 bodies (planets/moons/belts/asteroids) are placed, so placements
  and Hill/mu computations can use the final hierarchy. Where companion
  dynamics affect an observed body's completion inputs (stage 3), the
  provisional primary-mass approximation is used first and finalized in
  stage 6 — no circular assumptions.
- **R-CMPN-06 fail-safe.** If no defensible stable configuration exists for
  the observed data (e.g., an observed planet deep inside the binary
  instability zone for every sampled (q, e_bin) — screened before drawing,
  or draws exhaust the config bounds without a stable solution), the
  affected generation is **flagged/skipped** for that system; observations
  are never falsified to force a configuration (R07).
- **R-CMPN-07 identity and provenance.** Companions are `star` bodies with
  internal generated designations (`"<host> companion-<n>"`, provenance-
  marked — OQ-5; real component letters are never fabricated because the
  snapshot contains none); `body_provenance origin='generated'` +
  `generation_run_id` + `body_seed`; orbit `orbit_provenance='generated'`,
  per-element classes `generated` (R10; `reference-frame-and-provenance.md`
  §5 example 4).
- **R-CMPN-08 eligibility independence (R08/R-ELIG-03).** Companion
  masses are generated values, not observations: their presence or absence
  never changes host eligibility, and an eligible host is never disqualified
  because a companion had to be generated.
