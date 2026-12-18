# K1007-014B — Stellar and Planetary Policy

Status: Phase 1 scientific design of record. The numerical policy is an
explicit P2 procedural model for synthetic game content, not a population
prediction and not NASA science. The implementation and permanent fixtures
must match this document; any output-affecting change requires a new
algorithm/policy identity.

## 1. Scope and preserved inputs

The generator is called only for V010-mapped synthetic systems. It does not
reselect or rewrite the observed 101 systems, the 215 NASA planets, any NASA
observation/provenance, the 211 activated observed planetary orbits, the two
deferred observed drafts, or the 617 K1007-013 moons.

V010's existing `SYN-<seven-digit-ordinal>-A` star remains the primary star
and retains its original v1 mass, radius, temperature, provenance and
canonical hash. V2 may read those values and add a documented binary
hierarchy/orbits, or add planets, under its distinct completion identity.
Generated planets/moons and their properties are always tagged generated or
explicitly labeled P2 assumptions; none is represented as an observation.

## 2. Versions, constants and deterministic identities

- Generator key: `synthetic-populate`.
- Algorithm version: `1.0.0`.
- Policy version: `k1007-stellar-planets-v1`.
- The configured seed is persisted as an unsigned value no greater than
  `INT64_MAX` for the installed SDK round-trip contract.
- `config_identity` is SHA-256 of canonical configuration text containing all
  output-affecting probabilities, ranges, hard limits, frame/epoch choices,
  constants, formulas/version labels, and parent/stability policies. Fixed
  policy coefficients (class mass/density bands, eccentricity/inclination
  bounds, stellar proxy exponents, binary inclination bound, and placement
  jitter) are included in the canonical policy text even when not operator
  tunable.
- System seed is derived with the existing K1007-007
  `generation::derive_system_subseed` and the stable V010 system key. Binary
  stars and each planet use separate named/domain-separated body streams.
  Never use `std::hash`, SQL IDs, requested target, batch size, iteration
  order, clock, environment or scheduling.
- `SYN-0000102-A`, `-B`, `-AB`, and `-P01`…`-P15` are stable designations;
  planet names and moons derive from the stable system/planet designation.
- Canonical system content includes the v1 primary-star values/hash, the v2
  configuration identity and subseeds, every output star/barycenter/planet
  property and orbit, classification/provenance, and all zero/reject/defer
  decisions. It excludes SQL IDs and timestamps.
- The core is pure C++20 with injected validated `GenerationConstants` read
  from existing V001 `game_constants`: G, solar/earth masses/radii,
  astronomical unit, solar luminosity, Stefan–Boltzmann constant and epoch.
  The constants are hashed into config identity. No DB, SDK, network, clock or
  global RNG enters the core.

The existing v1 stellar draws remain unmodified: primary mass
`U[0.55,1.35] M_sun`, radius `M^0.8 R_sun`, and temperature `U[3800,7200] K`.
The v2 primary luminosity is a supplemental derived proxy
`4 π R² σ T⁴`; it is not written back into the v1 body row. Spectral class is
a deterministic coarse temperature band, explicitly an approximation.

## 3. Binary-star policy

### Occurrence and candidate

- A named `binary_fraction = 0.15` is a design heuristic for this synthetic
  universe, not an observed multiplicity rate.
- A selected binary draws secondary/primary mass ratio `q` uniformly in
  `[max(0.20, 0.08 M_sun / M_A), 0.80]`. If the interval is empty, the binary
  candidate is rejected with `companion_mass_range_empty`; the stable system
  remains a single-star system.
- Relative binary separation is log-uniform in `[0.05, 20] AU` and
  eccentricity uniform in `[0,0.35]`. Inclination is 0–10 degrees; orientation
  angles and mean anomaly are deterministic uniform draws in `[0,360)`.
- The low-mass component uses `R = M^0.8 R_sun`, a versioned low-mass
  temperature proxy `T = 5772 K * (M/M_sun)^0.45`, and the Stefan–Boltzmann
  luminosity proxy. These are bounded generated approximations, not fitted
  stellar evolution models.

### Barycenter and orbits

The existing V002 `barycenter` type is reused. Its stable designation is
`<system>-AB`; its stored generated mass is `M_A + M_B`. The pre-existing
primary remains `<system>-A`, and the new companion is `<system>-B`.
Both component stars orbit the barycenter. Let `a_rel` be the relative binary
semi-major axis, `M = M_A + M_B`, `n = sqrt(G M / a_rel³)`,
`a_A = a_rel M_B/M`, and `a_B = a_rel M_A/M`. Each barycentric Kepler record
uses the corresponding `a_i` and effective `μ_i = n² a_i³`; the stars share
eccentricity, inclination, node and mean anomaly, while B's argument of
periapsis is A's plus 180 degrees. Rotating the periapsis direction, rather
than shifting mean anomaly, makes the component positions exactly opposite at
every time despite eccentricity. This ensures a common period and mass-weighted
zero center of mass in the documented two-body kinematic model. It is not an
N-body integration.

The primary's existing physical row is never updated. New barycenter,
companion, orbit and v2 metadata/provenance rows are additive.

### S-type and P-type stability boundaries

Use the Holman & Wiegert (1999) empirical critical radii, with
`μ = M_B/(M_A+M_B) ≤ 0.5`:

```
S: a_crit/a_rel =
     0.464 - 0.380 μ - 0.631 e + 0.586 μe + 0.150 e² - 0.198 μe²
P: a_crit/a_rel =
     1.60 + 5.10 e - 2.22 e² + 4.12 μ - 4.27 μe - 5.09 μ²
       + 4.61 μ²e²
```

The accepted mass ratio and eccentricity are within the fit's conservative
domain. Apply explicit safety margins: S-type outer boundary
`0.70 * a_crit`; P-type inner boundary `1.50 * a_crit`. No orbit is generated
across the unstable gap. The generator chooses among supported S/P modes by a
separate deterministic draw. If only one mode has a nonempty stable zone, that
mode is selected. If neither zone has usable width, the system is recorded
with zero planets and `binary_no_stable_zone`; it is not silently treated as a
single star. A selected binary candidate that fails finite/range/positive
checks is deferred with a reason and the system falls back to the unchanged
single-star root.

For S-type planets the host is component A and the outer boundary uses the S
fit. For P-type planets the host is the barycenter and the inner boundary uses
the P fit. P-type generated planets are marked as barycenter-hosted; the
existing moon generator must skip them as `host_hierarchy_ambiguous` until it
supports that host class.

Reference: Holman, M. J. & Wiegert, P. A. (1999), “Long-Term Stability of
 multiplanet Systems,” *The Astronomical Journal* 117, 621–628,
doi:10.1086/300695. These fitted boundaries are used conservatively, not
claimed as universal stability proofs.

## 4. Planet population and physical properties

### Evaluation and count

Every eligible v1 synthetic system receives a terminal v2 decision. The
deterministic count uses a Poisson inverse-CDF draw with the configured mean
and a hard cap of 15:

```
λ = clamp(0.6 + 1.25 ln(1 + W / 0.1 AU)
                 + 0.4 log2(1 + M_host / M_sun), 0.25, 10.0)
N_requested ~ Poisson(λ), N_requested ∈ [0,15]
```

`W` is the available stable semimajor-axis width in AU, and `M_host` is the
single-star/component mass for S-type or total binary mass for P-type. This
explicit heuristic ties population propensity to both host mass and stable
orbital real estate. It is not an exoplanet occurrence-rate fit. A zero draw,
or a stable zone too narrow for any candidate, is a completed and hashed
outcome, not an omitted system.

### Stable real estate and ordering

- Single-star zone: inner edge `max(0.03 AU, 5 R_star)`, outer edge
  `configured_single_star_outer_AU` (default 10 AU, validated no higher than
  1,000 AU).
- S-type binary: same inner-edge rule around component A and outer edge
  `0.70 a_crit,S`.
- P-type binary: inner edge `1.50 a_crit,P`, outer edge
  `min(20 AU, configured_binary_outer_AU)`.
- Require finite positive bounds, `outer > inner`, and every generated
  periapsis to clear the inner edge and every apoapsis to stay inside the
  outer edge.
- Initial semimajor axes are ordered, logarithmically distributed in the
  allowed interval, with bounded deterministic jitter. At most 16 candidate
  placements are tried per requested population. Adjacent planets must satisfy
  both non-crossing clearance
  `a_outer(1-e_outer) - a_inner(1+e_inner) >= 10 R_H,mut` and
  `Δa >= 10 R_H,mut`, where
  `R_H,mut = (a_inner+a_outer)/2 * ((m_inner+m_outer)/(3 M_host))^(1/3)`.
  Invalid outer candidates are trimmed with an explicit reason; nothing is
  compressed into an unstable zone.
- Planet eccentricity is uniform `[0,0.08]`; inclination is uniform
  `[0,5]` degrees relative to the selected host plane. Angles are normalized
  to schema ranges. All share generated epoch `0` microseconds. The mean
  anomaly, node and periapsis are deterministic procedural phase/orientation,
  not observations.
- Orbital `μ = G(M_host + M_planet)`; period is
  `2π sqrt(a³/μ)`. Cross-check both values for finite positive output.

### Classes, mass, radius and temperature proxy

Class weights vary with host mass; let `h = clamp(M_host/M_sun,0.25,2.0)`:

| Class | Probability weight before normalization | Mass range | Density proxy |
|---|---:|---:|---:|
| rocky | `0.48 - 0.08 log2(h)` | 0.1–2 Earth masses, log-uniform | 5,500 kg/m³ |
| super-Earth | 0.27 | 2–10 Earth masses, log-uniform | 4,500 kg/m³ |
| neptunian | 0.18 | 10–100 Earth masses, log-uniform | 1,600 kg/m³ |
| giant | `0.07 + 0.08 log2(h)` | 100–1,000 Earth masses, log-uniform | 1,300 kg/m³ |

Weights are clamped nonnegative and normalized. Radius is the uniform-density
proxy `cbrt(3 M/(4 π ρ))`; these class densities are explicit bounded P2
assumptions, not measured composition. The optional equilibrium-temperature
proxy uses
`T_eq = ((1 - A) L/(16 π σ a²))^(1/4)`, configured Bond albedo `A=0.30`,
single-star/component luminosity for S-type and combined luminosity for
P-type. It is recorded as estimated procedural metadata, not surface
temperature or habitability. Composition is only the class label.

The generated-body provenance records the confidence tier, class/density
assumption, mass/radius/temperature formulas and constants hash. The existing
`celestial_bodies` row stores generated mass and radius; the primary v1 star
row remains untouched.

## 5. Deferral, warning and canonical rules

Stable machine-readable reasons include:

- `companion_mass_range_empty`
- `binary_orbit_invalid`
- `binary_no_stable_zone`
- `single_star_no_stable_zone`
- `planet_population_zero`
- `planet_candidate_nonfinite`
- `planet_mass_out_of_range`
- `planet_orbit_crossing`
- `planet_mutual_hill_clearance`
- `planet_candidate_budget_exhausted`
- `planet_population_trimmed`

The design distinguishes an evaluated zero count from an invalid candidate
and a documented binary/zone deferral. Reasons and warnings are bounded and
stored in the per-system ledger/warning relation. A system failure never
aborts an unrelated system batch unless the failure is an infrastructure or
database consistency error.

Canonical text uses fixed field order, line-oriented `key=value\n`, UTF-8
identity escaping consistent with `generation/canonical.hpp`, and
`std::format` shortest-round-trip double rendering. Each body/orbit and the
aggregate system output has a SHA-256. Canonical output is byte-identical on
the same toolchain for identical stable input/config; cross-platform libm
differences remain an explicit limitation, as in K1007-007/013.

## 6. Required permanent pure tests

The offline suite must pin and check:

- single and binary output, stable component masses/barycentric periods and
  phases, and S/P boundary margins;
- a zero-planet result, a 15-planet result, close binary with no S-type zone,
  valid P-type fallback/selection, and a binary with neither stable region;
- finite positive mass/radius/μ/period, host mass consistency, ordering,
  mutual-Hill and non-crossing inequalities;
- NaN/infinity, negative/zero constants, invalid primary properties,
  out-of-range binary/planet inputs, and bounded-attempt exhaustion;
- deterministic repeat, shuffled systems, target and batch invariance,
  stable identities and canonical hashes;
- prefix equality for 101/1,000/10,000/100,000 synthetic systems where
  feasible and bounded batch memory.

These are acceptance tests for the implementation, not evidence that the
policy has already been implemented or executed.
