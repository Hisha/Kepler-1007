# K1007-006 — Data gap analysis (REQ-006-002)

Classification of every orbital fact needed for game-ready orbits as
**observed**, **derivable from observations**, or **must be generated**,
measured against the pinned snapshot and the live observation inventory —
not asserted.

**Revision status (2026-12-15):** revised under the design-revision
assignment (REQ-006-R01…R12). §4 and §5 carry the substantive changes:
missing host masses now drive **catalog eligibility** (R08, no 1 M☉
placeholder), and multi-star systems now drive **companion generation**
(R07, deferral superseded). Frame/timing semantics:
`reference-frame-and-provenance.md`.

## 1. Method and reproducibility

- Input: the pinned uncompressed snapshot
  `build/catalog-cache/pscomppars-k1007-004.csv` (sha256
  `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`;
  committed `.gz` identity in `evidence/phase-0-preflight.md` R-006-00d),
  filtered to the 101 selected systems / 215 planets of
  `assignments/K1007-004/selection-manifest.csv`. No NASA network access.
- Scripts (preserved for reproducibility):
  - `evidence/scripts/gap-analysis.py` — per-column availability,
    completeness patterns, derivation feasibility, per-host star parameters,
    missing-value samples.
  - `evidence/scripts/gap-analysis-hosts.py` — host-side statistics.
- Recorded output: `evidence/phase-1-gap-statistics.txt` (complete, bounded).
- Cross-checked read-only against the live DB (`catalog_observations`
  `GROUP BY property_key`, preflight R-006-00c): the reported counts match
  the snapshot statistics exactly (e.g., pl_orbper 197 reported of 215).

## 2. Orbital facts required for a game-ready `orbits` row

The `orbits` table (V003) requires, per body: `semi_major_axis_m`,
`eccentricity`, `inclination_deg`, `lon_asc_node_deg`, `arg_periapsis_deg`,
`mean_anomaly_at_epoch_deg`, `epoch_game_us`, `mu_m3_s2`, `parent_body_id`.
Availability over the 215 selected planets:

| fact | observed (source column) | count / 215 | missing | classification of the missing part |
|---|---|---|---|---|
| semi-major axis `a` | `pl_orbsmax` | 198 | 17 | **derivable** from `pl_orbper` + host `st_mass` (Kepler III); all 17 hosts have `st_mass` |
| period `P` | `pl_orbper` | 197 | 18 | **derivable** from `pl_orbsmax` + host `st_mass`; 16/18 hosts have `st_mass` (2 need fallback, §4) |
| eccentricity `e` | `pl_orbeccen` | 178 | 37 | **must be generated** (no source column for a default; policy R-CMP-E1 — **[REVISED R01]** the e=0 fill is a *generated assumption*, never an observed NASA value, with the canonical ω=0 convention; observed reported e=0 — e.g., Kepler-1007 b — is preserved and provenance-distinct) |
| inclination `i` | `pl_orbincl` | 117 | 98 | **must be generated** (policy R-CMP-I1 — **[REVISED R02]** generated i is system-plane frame, near-coplanar default with configurable inclined/polar/retrograde bands); observed i is **sky-frame** and preserved verbatim (§2.1 note) |
| longitude of ascending node Ω | — | 0 | 215 | **must be generated** (column absent from source entirely; deterministic seeded handling — `reference-frame-and-provenance.md` §2.2) |
| argument of periapsis ω | — | 0 | 215 | **must be generated** (column absent from source entirely; canonical 0 when e=0 — R01) |
| mean anomaly M0 | — | 0 | 215 | **derived where possible**: 77 planets have `pl_orbtper` → M0 derivable under the documented BJD↔game-epoch conversion (**[REVISED R03]** `reference-frame-and-provenance.md` §3; period alone never determines phase); 138 **generated** uniform |
| epoch | — | 0 | 215 | **defined by convention**: `epoch_game_us = 0` for all rows (D3); **[REVISED R03]** game time zero ⟺ BJD epoch E0 (config constant, default 2450000.0), linear conversion `epoch_game_us = (t_BJD − E0)·86400·10⁶` |
| gravitational parameter mu | — | 0 | 215 | **derivable**: from observed (a, P) via `4π²a³/P²`, or from host mass via G·M (K1007-003 §6.4); **[REVISED R08]** the 2 hosts lacking `st_mass` whose planets also lack P are **excluded from playable selection** — no 1 M☉ placeholder (§4) |
| parent body | importer hierarchy | 215 | 0 | observed (star ↔ planet established by K1007-004 import) |
| body mass | `pl_bmasse` | 215 | 0 | observed as reported — **M·sin i lower bound** (caveat documented, K1007-004 §5.4); used as-is, never "corrected" |
| body radius | `pl_rade` | 188 | 27 | observed where present; not an orbital fact — gap noted only |

**[REVISED R02] Observed-inclination frame note.** `pl_orbincl` is the
standard exoplanet sky-frame convention (angle between orbit normal and line
of sight; 0° face-on, 90° edge-on/transit, >90° the retrograde-labeled
branch). Kepler-1007 b's 89.94° means "nearly edge-on as seen from Earth" —
**not** "nearly polar relative to the system's other planets". Six reported
values exceed 90° (HIP 41378 g 95°, HD 181433 c 111°, HD 145675 c 116.3°,
51 Eri b 141°, 14 Her b 146.7°, HD 181433 d 164.5° — revision preflight
DR-00c); all are preserved verbatim as sky-frame values, never reinterpreted
(`reference-frame-and-provenance.md` §1–§2).

Supporting facts (not required by `orbits` but relevant to generation
rules): host `st_teff` 99/101, `st_mass` 99/101, `st_rad` 96/101,
`st_lum` 96/101 (log₁₀(L/L☉), conversion per K1007-004 §8), `st_met` 82/101,
`st_spectype` 81/101; planet `pl_eqt` 200/215 (model-dependent, stays
observation-only per K1007-004 §6.3).

## 3. Completeness patterns (observed combinations)

From `evidence/phase-1-gap-statistics.txt` (selected subset):

| pattern (observed columns) | count | completion needed |
|---|---|---|
| per+as+ecc+incl | 86 | Ω, ω, M0, epoch, mu |
| per+as+ecc+tper | 47 | i, Ω, ω, M0 (derivable from tper), epoch, mu |
| per+as+ecc+tper+incl | 26 | Ω, ω, M0 (derivable), epoch, mu |
| as-only | 17 | P (derive), e, i, Ω, ω, M0, epoch, mu |
| per+as+ecc | 14 | i, Ω, ω, M0, epoch, mu |
| per-only | 13 | a (derive), e, i, Ω, ω, M0, epoch, mu |
| per+as | 5 | e, i, Ω, ω, M0, epoch, mu |
| per+ecc+tper | 2 | a (derive), i, Ω, ω, M0 (derivable), epoch, mu |
| as+ecc+incl | 1 | P (derive), Ω, ω, M0, epoch, mu |
| per+as+tper+incl | 1 | e, Ω, ω, M0 (derivable), epoch, mu |
| per+ecc+tper+incl | 1 | a (derive), Ω, ω, M0 (derivable), epoch, mu |
| per+ecc+incl | 1 | a (derive), Ω, ω, M0, epoch, mu |
| per+as+incl | 1 | e, Ω, ω, M0, epoch, mu |

Key structural findings:

1. **No planet has a complete observed orbit in the game-ready sense.** Even
   the 26 planets with all five observed orbital columns still lack Ω, ω,
   M0, and epoch — columns the source does not publish at all. Every one of
   the 215 orbit rows will therefore mix observed/derived/generated inputs;
   the per-row provenance composition rule (R-CMP-PROV) is mandatory.
2. **Every planet has at least one of (P, a)** — 0 planets have neither
   (`neither_period_nor_a = 0`), so Kepler III always yields the missing
   scale element when host mass is available.
3. **`pl_bmasse` is universal (215/215)** but is M·sin i; for RV systems the
   true mass can exceed it substantially. It is preserved as reported and
   used for mu per the documented convention; sin i is *not* used to inflate
   masses (that would fabricate data in the other direction).
4. Derivation feasibility conditioned on host mass (evidence file):
   - period known, a missing: 17 planets; host `st_mass` available: **17/17**.
   - a known, period missing: 18 planets; host `st_mass` available: **16/18**
     (missing: host `2MASS J11011926-7732383` — also missing st_teff/st_rad/
     st_lum; host `2MASS J16262785-2625152`, planet `KOINTREAU-4 b` — has
     st_teff 3252 K and spectral type M4.5 reported, but no mass/rad/lum).
     **[REVISED R08]** These 2 planets have no MU1 path (no P observed) and
     no MU2 path (no host mass); the 1 M☉ placeholder is prohibited ⇒
     **no defensible mu exists**; both systems are excluded from playable
     selection at the eligibility stage (§4) — their stored records are not
     modified.

## 4. Host-star gaps (affecting derivation)

Among the 101 selected hosts (evidence file, per-host lists):

| parameter | available | missing hosts |
|---|---|---|
| st_teff | 99 | 2MASS J01033563-5515561 A, 2MASS J11011926-7732383 |
| st_mass | 99 | 2MASS J11011926-7732383, 2MASS J16262785-2625152 |
| st_rad / st_lum | 96 | the two above + AT2021ueyL, CFBDSIR J145829+101343 |
| st_met | 82 | 19 hosts (full list in evidence file) |
| st_spectype | 81 | 20 hosts incl. **Kepler-1007 itself** |

Consequences: (a) **[REVISED R08]** two hosts cannot support mass-based
derivation — the original "flagged `estimated` 1 M☉ fallback" (D2 step 3,
R-CMP-MU3) is **superseded**: there is no universal placeholder. These two
systems fail catalog eligibility (host mass neither directly observed nor
defensibly derivable from sufficient observations) and are **excluded from
playable selection**; their NASA records and DB rows are untouched; exclusion
reason + provenance are recorded (generation-rules §2.3; proposed
`catalog_eligibility` table, schema-review §6.4). The Teff-based mass
relation remains a documented heuristic that is *not* promoted to a default —
promoting it would be exactly the placeholder the owner rejected (OQ-6
records the residual question). (b) the ice-line/irradiation rules
(generation-rules §5.3) need a fallback when st_rad/st_lum are absent (5
hosts); (c) spectral class absence (20 hosts) does not block any orbital
computation — composition heuristics that use it degrade gracefully.

## 5. Multi-star systems (**[REVISED R07]** — companion generation, deferral superseded)

15 of the 101 selected systems have `sy_snum >= 2` (evidence file; revision
preflight DR-00c: distribution 1→86, 2→11, 3→4; hosts: 11 Com, 16 Cyg B,
18 Del, 2MASS J01033563-5515561 A, 2MASS J0249-0557 A,
2MASS J19383260+4603591, 51 Eri, 55 Cnc B, 75 Cet, 91 Aqr, BD-14 3065 A,
BD+05 4868 A, BEBOP-3, BEBOP-4 A, CD-35 2722 B). Per K1007-004 §6.2: second
stellar components are **not parameterized** in `pscomppars` and were **not
imported** — only the `sy_snum` observation exists.

**~~The single imported star is treated as the sole mass source … recorded
as owner decision OD-7 (defer stellar population generation)~~ [SUPERSEDED
2026-12-15 by REQ-006-R07 — conflict C03].** Multi-star systems are no
longer categorically excluded or approximated away. The revised design:

- **Companion generation (stage 4, before planets/moons/belts — R09):** for
  each multi-star system, deterministically generate plausible missing
  stellar components constrained by the observed primary (mass, Teff where
  reported), known planets, stellar-evolution consistency (main-sequence
  mass–luminosity relations for the sampled mass ratio), and orbital dynamics
  (mass-ratio/separation/eccentricity draws within config bounds).
- **Hierarchy:** a system barycenter is introduced; the observed primary and
  the generated companion(s) orbit it (R1 already allows star→barycenter);
  generated planets/moons/belts/asteroids anchor to the appropriate level
  (S-type: around a component; P-type: around the central barycenter where
  the configuration is stable).
- **Stability screening:** planet orbits are screened against the new binary
  using the Holman & Wiegert (1999) critical semimajor axes for S-type and
  P-type test particles (function of binary mass ratio and eccentricity —
  web-verified, revision preflight DR-00f); analytic screening is a
  necessary-condition filter, not proof (R11).
- **Fail-safe:** where observations do not permit a defensible stable
  configuration (e.g., a planet already observed deep inside the binary's
  instability zone), the affected generation is **flagged/skipped** — the
  design never falsifies observations to force a configuration.
- **Naming:** generated companions carry internal generated designations
  (provenance-marked), never fabricated real component letters (OQ-5).
- **Schema:** the existing schema supports barycenters and multi-star
  hierarchies (star/barycenter types seeded; star→barycenter orbit allowed);
  the only gap is hierarchical triples (barycenter→barycenter needs an R1
  extension — code, not DDL; OQ-3). Assessment in `schema-review.md` §4
  row 15 (revised) and §5.
- The single-star-as-sole-mass approximation for mu/Kepler-III in these 15
  systems survives only as the **provisional** stage-3 inference that stage 6
  finalizes after companions exist (R09 non-circular ordering); it is no
  longer the end state.

## 6. Moons, belts, asteroids

Live DB: 0 moons, 0 asteroid fields, 0 individual asteroids; `body_types`
seeds 5 types (star, planet, moon, barycenter, asteroid_field — no
`asteroid`). The pinned snapshot contains no satellite or debris-column data
for the selected systems. **Every moon, belt, and asteroid is therefore
generated content** — there is no observed component to preserve, classify,
or protect. Their rules (generation-rules §4) and the per-asteroid
representation question (architecture-proposal §4) apply uniformly.
**[REVISED R04]** The owner chose Approach B: every asteroid is an
individually persisted body with its own orbit (requires the `asteroid`
body_types seed — DML — plus the proposed `belt_members` DDL; see
schema-review §6). The 0–10 belts/system and 0–50 asteroids/belt caps (R06)
apply uniformly to generated content.

## 7. Classification summary

| class | facts |
|---|---|
| **Observed (preserved verbatim)** | a (198), P (197), e (178, incl. reported e=0 — R01 distinction), i (117, **sky frame** — R02), Tperi (77), mass M·sin i (215), radius (188), parent hierarchy (215), all host stellar parameters as imported |
| **Derivable (recorded with inputs)** | a from P (17), P from a (16), mu from (a, P) or from host mass (**up to 213** — the 2 mass-less-host planets are excluded at eligibility, R08), M0 from Tperi under the §3 conversion (**[REVISED R03]** up to 77; period alone never determines phase), T_eq cross-check where a and stellar parameters exist |
| **Must be generated (seeded, flagged)** | Ω (215), ω (215, canonical 0 when e=0 — R01), M0 where Tperi absent (138), epoch (convention + BJD conversion, 215 — R03), e where absent (37, generated assumption — R01), i where absent (98, system-plane bands — R02), **all** moons/belts/asteroids, and — **[REVISED R07]** — missing stellar companions for the 15 multi-star systems. **[REVISED R08]** mu is *not* generated for the 2 mass-less hosts: those systems are excluded from playable selection instead. |

No observed value is replaced by any derivation or generation rule in this
design; derivations only fill gaps, and every generated value carries
generation metadata (REQ-006-004 mapping in `architecture-proposal.md` §5).
