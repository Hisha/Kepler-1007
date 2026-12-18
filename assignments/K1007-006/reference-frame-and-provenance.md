# K1007-006 (revised) — Reference frames and provenance (REQ-006-R02, R03, R10)

Focused specification for the two cross-cutting semantics the revision
touches across every document: **orbital reference frames / time** (R02,
R03) and **per-property provenance** (R10). Rule identifiers (R-CMP-*,
R-STB-*, …) stay in `generation-rules.md`; schema mappings stay in
`schema-review.md`; this document defines the contracts they reference. It
does not compete with any other specification — where another document
needs frame or provenance semantics, it points here.

## 1. Reference-frame model (REQ-006-R02)

Two frames exist in this design and must never be conflated:

1. **Sky frame (observational).** The frame of the published NASA
   observables. Catalog `pl_orbincl` is the inclination in the standard
   exoplanet convention: the angle between the orbit normal and the line of
   sight, i.e., `i = 0°` means the orbital plane is parallel to the plane of
   the sky (face-on), `i = 90°` means edge-on (transit geometry), and
   `i > 90°` is the retrograde-labeled branch of the same convention. These
   values are **frame-qualified observables**: 89.94° for Kepler-1007 b means
   "nearly edge-on as seen from Earth" — it does **not** mean "nearly polar
   relative to the system's other planets" (owner decision R02, explicit).
2. **System reference plane (game/dynamical).** A declared local plane per
   system used to generate new content. For this design it is a game
   construct: generated planets are placed near-coplanar with it by default,
   with configurable, nonmandatory excursions (§2.3). It is **not** claimed
   to be any observable plane: the pinned snapshot contains no stellar spin
   axis, no disk orientation, and no mutual-inclination data for any system
   (verified column inventory, preflight R-006-00d; re-verified in revision
   preflight DR-00b). Consequently the design never equates star-spin
   misalignment with planet-to-planet mutual inclination (R02) — stellar spin
   is simply absent from the data and is not introduced as a proxy.

**No implicit conversion exists or is permitted.** Converting an observed
sky-frame inclination into a system-plane-relative angle would require the
unknown orientation of the system's plane in sky coordinates; fabricating it
would violate the data-priority rule. Observed inclinations are stored
verbatim with their frame recorded (R10, §4); generated inclinations are
stored in the system-plane frame. A row may therefore mix frames per element
(§2.2), and the mix is recorded, never hidden.

## 2. Storage semantics, node conventions, and generation policy

### 2.1 What `orbits.inclination_deg` holds

The column holds the value in the element's recorded frame:

- observed planets: the reported `pl_orbincl` (sky frame), verbatim,
  including the 6 reported values > 90° in the current snapshot (HIP 41378 g
  95°, HD 181433 c 111°, HD 145675 c 116.3°, 51 Eri b 141°, 14 Her b
  146.7°, HD 181433 d 164.5° — revision preflight DR-00c). These are
  preserved as reported; they are **not** relabeled as system-plane polar or
  retrograde states.
- generated bodies: the generated inclination, system-plane frame. System-
  plane `i = 90°` would mean a genuinely polar orbit (plane perpendicular to
  the system plane); `i > 90°` a retrograde one — the meanings differ by
  frame and the frame tag disambiguates.

Both satisfy the `orbits` CHECK (`0 ≤ i ≤ 180`); no CHECK change is needed.

### 2.2 Per-row frame composition (deterministic handling of unknown Ω)

The snapshot publishes **no** Ω, ω, M0, or epoch columns at all (0/215), so
every completed observed orbit row mixes frames/sources per element. The
deterministic composition rule (supersedes the old R-CMP-I2 conflation,
conflict C04):

| element | observed planet (gap filled) | generated body | frame tag recorded |
|---|---|---|---|
| a | observed `pl_orbsmax`, or derived (Kepler III, R-CMP-A2) | seeded draw | n/a (scalar) |
| e | observed `pl_orbeccen`, or generated e=0 assumption (R-CMP-E1, R01) | seeded draw (R-PLN-05) | n/a |
| i | observed `pl_orbincl` verbatim | seeded draw near system plane (R-PLN-05 / §2.3) | **sky** (observed) / **system_plane** (generated) |
| Ω | generated uniform[0,360), seeded (R-CMP-OM1) | generated uniform or clustered (R-PLN-05) | generated; convention: measured in the element's frame plane from the frame's reference direction, ascending-node standard (Murray & Dermott 1999); for sky-frame rows Ω is an unconstrained completion — recorded as generated, frame `unspecified-completion` |
| ω | generated uniform[0,360), or canonical 0 when e=0 (R01, §2.4) | generated | same convention as Ω |
| M0 | derived from Tperi under the §3 convention, or generated | generated | §3 |
| epoch | `epoch_game_us = 0` (convention, §3) | same | §3 |
| mu | derived (R-CMP-MU chain) | derived from parent mass | n/a |

Unknown Ω is handled deterministically (seeded uniform draw, recorded as
generated) — never fabricated as "observed", never left implicit. The
frame-mix per row is queryable once the per-element provenance model of §4
is adopted; until then it lives in the run report (documented interim
limitation).

### 2.3 Inclination generation policy (R02, R05)

Mostly near-coplanar, configurable excursions, nonmandatory frequencies:

- default (config v1): generated planets draw `|i − i_system|` from a seeded
  distribution with ~90% probability inside 0–5°, a configurable remainder
  spread over moderate (5–40°), polar (near 90°), and retrograde (> 90°)
  bands. All frequencies are config knobs; **zero** in any band is valid;
  the bands are game-design choices, not occurrence rates (R05).
- The observed planets' sky-frame inclinations take no part in this
  distribution (they are preserved, not regenerated).
- Generated moons/belts/asteroids follow the same policy anchored to their
  parent's plane (planet equatorial approximation for moons: the system
  plane, documented simplification; no planetary spin data exists either).

### 2.4 Canonical circular-orbit convention (R01)

For a circular orbit (e = 0) the periapsis direction is undefined. Canonical
convention: `ω = 0` (config constant, documented), phase carried by
`Ω + M0` (mean longitude at epoch). This applies identically to generated
e=0 assumptions (R-CMP-E1) and to observed reported e=0 (kept as reported —
its ω is not forced, but ω is an unconstrained generated element for such
rows anyway). The convention is recorded in the provenance note so consumers
never infer a physical periapsis direction from a circular orbit.

## 3. Epoch and time model (REQ-006-R03)

### 3.1 Game time zero and the BJD conversion (defined)

- **Game time zero** is defined as: `epoch_game_us = 0` ⟺ astronomical
  epoch `t_BJD = E0`, where `E0` is the documented epoch-anchor constant in
  the generation config (default **2450000.0** BJD — a fixed conventional
  anchor day; it carries no physical significance and is owner-tunable, OQ-4).
- Conversion (linear, exact under the convention):
  `epoch_game_us = (t_BJD − E0) · 86 400 · 10⁶`, and the inverse
  `t_BJD = E0 + epoch_game_us / (86 400 · 10⁶)`.
- BJD is a barycentric-corrected day count; the convention treats it as a
  plain day offset from E0 (the game clock is a day count, not a relativistic
  timescale). This is recorded as an assumption, not hidden; if a future
  assignment introduces absolute dating, the conversion extends linearly and
  timescale subtleties (TDB/UTC) become that assignment's problem.
- All orbit rows use `epoch_game_us = 0` (D3 stands): every stored mean
  anomaly refers to the same game epoch, so relative-phase structure is
  meaningful system-wide. `ck_orbit_epoch` (≥ 0) is satisfied.

### 3.2 When phase may be derived from observations (R03)

A phase anchor exists **only** when the observation supplies one. The rule
set, corrected for the internal inconsistency of the old R-CMP-M0-1/M0-2
pair (conflict C07):

- **Period alone never determines absolute phase.** P fixes only the rate
  `n = 360°/P`. The old M0-2 rationale ("a single periapsis time … constrains
  no phase without a BJD↔game-clock mapping") was self-contradictory with
  M0-1, which relies on exactly such a mapping: with the §3.1 mapping
  *declared*, a reported Tperi **does** constrain the phase at game epoch.
  The corrected statement: phase at game epoch is derivable **iff** a phase
  anchor (Tperi or equivalent) is reported and the time-scale/anomaly
  conventions are compatible (§3.3).
- **R-CMP-M0-1 (revised)** — `pl_orbtper` reported (77/215) and P available
  (observed, or derived with its own recorded provenance):
  `M0 = 360 · frac((E0 − Tperi) / P_days)`. This is exact for the two-body
  problem (mean anomaly is linear in time; Tperi is the M = 0 passage).
  Derived, inputs recorded (Tperi observation + uncertainty, P source),
  `orbit_provenance` per the §4 composition rule. Relative phases between
  planets sharing the E0 convention are preserved.
- **R-CMP-M0-2 (revised)** — Tperi not reported (138/215): `M0 ~ uniform[0,
  360)` from the per-body seeded stream, labeled **generated**. No derivation
  is attempted; inventing a per-planet anchor would be pseudo-derivation.
- Kepler-1007 b illustrates both: reported `pl_orbeccen = 0` (observed e=0,
  R01 distinction) and `pl_orbtper` not_reported ⇒ its M0 is generated
  (revision preflight DR-00c).

### 3.3 Compatibility conditions and quality caveats

Derivation requires all of: (1) `value_status = 'reported'` and finite
Tperi; (2) P in days on a compatible day scale (the observation rows carry
unit `BJD`/`day` — verified in the live inventory); (3) the §3.1 convention
accepted in config. Quality caveats, recorded not hidden: catalog periapsis
times vary in fit quality (their uncertainty columns are preserved and
propagate to phase uncertainty); for circular fits the reported Tperi is the
fit's reference epoch — using it as the M = 0 anchor is consistent with the
fit's own definition. Low-quality anchors reduce phase fidelity; the run
report flags any Tperi whose uncertainty exceeds a config fraction of P.

## 4. Durable per-property provenance model (REQ-006-R10)

### 4.1 Sufficiency review of the current model

| current structure | verdict under R10 |
|---|---|
| `orbits.orbit_provenance` (single ENUM/row) | **Insufficient.** Cannot express per-element mixed sources; `catalog_derived` does not say *which* elements are observed vs derived vs generated. Mixed-source rows must never be labeled wholly observed (R10) — the ENUM cannot even express "partly". |
| `orbits.derived_from_observation_id` (single FK) | **Insufficient alone.** A completed orbit uses up to ~6 observations; one slot records one. |
| `orbits.mu_source` | **Sufficient for mu** (one value per row; enum covers all derivation paths). |
| `body_provenance` (per-body origin/run/seed) | **Sufficient for body-level** origin (catalog/generated/manual) — unchanged. |
| `generation_runs.parameters` + run report file | **Complementary only.** R10 forbids ephemeral logs as the sole durable record; the file report stays as the full-input artifact, not the queryable record. |

Conclusion: the current model is **not sufficient** for R10; the following
additive proposals are made for future owner approval (no DDL is executed by
this assignment; see `schema-review.md` §6 for exact proposed DDL).

### 4.2 Proposed: `orbit_element_provenance` (DDL, future approval — OQ-2)

One row per (orbit, element): `orbit_id` (FK CASCADE), `element_key` (one of
the eight `orbits` element columns), `provenance_class` ENUM(**observed**,
**derived**, **estimated**, **generated**) — the R10 four-way distinction —,
`source_observation_id` (FK, SET NULL; required when observed),
`formula_id` (required when derived; e.g., `kepler3-relative-orbit`,
`R-CMP-A2`), `reference_frame` (nullable frame tag: `sky`, `system_plane`,
`unspecified-completion` — §1–§2), `assumption_note` (VARCHAR 255; e.g.,
"circular assumption, ω canonical 0"), `uncertainty_double`/`uncertainty_kind`
(optional carried uncertainty), PRIMARY KEY (orbit_id, element_key), shape
CHECKs mirroring the `body_provenance` discipline (observed ⇒ source
required; derived ⇒ formula required; generated ⇒ neither). Seed/generator
version linkage is inherited from the body's `body_provenance`
(generation_run_id, body_seed) and `generation_runs.parameters` (config
hash) — no duplication.

### 4.3 Proposed: `catalog_eligibility` (DDL, future approval — R08)

One row per evaluated system: `system_id` (FK CASCADE), `decision`
ENUM(eligible, excluded), `reason_code` (e.g., `host_mass_unavailable`,
`host_mass_undeterminable_from_observations`), `reason_detail`,
`basis_hash` (sha256 of the observation basis evaluated), `updated_at`.
Deterministic: same observations + same rules ⇒ same decision; changes only
via a re-evaluation recorded with its basis. This makes R08 exclusions
queryable without the server or a future loader parsing run reports.

### 4.4 What must never happen (R10 invariants)

- No mixed-source orbit row is labeled wholly observed (per-element classes
  make this structurally checkable once §4.2 exists; in the interim the run
  report carries the composition and `orbit_provenance` resolves per
  R-CMP-PROV as documented).
- No generated value is stored with `mass_quality`/provenance implying
  measurement (existing quality-column CHECKs help; the generator never
  writes `measured`).
- No exclusion is silent (R08: reason + provenance recorded; §4.3).
- No derivation input or assumption is discarded (run report keeps the full
  input set with values, units, uncertainties; the DB keeps the queryable
  summary).

## 5. Worked examples

1. **Kepler-1007 b** (system 295, body 989): i = 89.94° stored verbatim,
   frame `sky` — nearly edge-on transit geometry, *not* polar relative to
   anything in-system; e = 0 reported (observed, distinct from a generated
   e=0 assumption); Ω/ω generated (no columns in source), ω canonical-0
   n/a (e ≠ assumption — it is reported 0; ω generated uniform, recorded);
   M0 generated (Tperi not_reported, §3.2); epoch 0; mu from observed
   (a = 0.048 AU, P = 5.185 d) by relative-orbit inversion.
2. **Generated near-coplanar planet** in the same system: all elements
   system-plane frame; i ~ small excursion around the system plane (§2.3);
   mu = G·(M_star + M_pl) with the observed stellar mass; provenance
   `generated` at body and element level.
3. **Generated polar example**: a config-permitted excursion could place a
   generated planet at system-plane i = 90° — genuinely polar *in the system
   frame*; this statement would be false if the same number were a sky-frame
   observable. The frame tag is what makes the difference unambiguous.
4. **Generated binary companion** (R07): new star body, mass
   `mass_quality='generated'`, orbit parent = system barycenter
   (star→barycenter allowed by R1), mu self-consistent with the sampled
   (a_bin, P_bin) (`derived_from_relative_orbit`), orbit_provenance
   `generated`, per-element classes `generated` under §4.2; internal
   designation per OQ-5 (never a fabricated real component letter).

## 6. Stability-screening limitations (frames and analytic criteria)

- Mutual-inclination screening: the mutual-Hill-spacing criterion (R-STB-01)
  is a near-coplanar, near-circular, equal-mass-leaning necessary condition
  (Gladman 1993). Moderately/highly inclined hierarchies admit secular
  (Kozai–Lidov-type) oscillations that Hill spacing does not screen; the
  design states plainly that analytic filters are **screening tools, not
  proof** of long-term stability (R11), and long-term N-body integration is a
  future (K1007-007+) concern.
- Frame-mixed rows (observed sky-frame i + generated elements) must not be
  used for collision/crossing geometry between an observed planet and a
  generated planet as if both were in one frame; such comparisons are
  flagged, not silently computed. Spacing criteria use a and masses only,
  which are frame-neutral — that part remains valid.
