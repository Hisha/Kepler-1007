# K1007-013 — Moon generation policy (Phase 1 design of record)

Assignment: `assignments/K1007-013/assignment.md` (REQ-013-002, REQ-013-003).
Status: **DESIGN OF RECORD** for `src/moons/`; implementation must match this
document, and any deviation must be recorded here before code lands.

Authority: this assignment §0/§1 (0–20 moons per planet, P0–P3 scientific
policy, pre-LIVE rebuildability), K1007-006 generation-rules (data priority:
preserve observations > derive from observations > generate plausible
assumptions), K1007-008 frame/epoch conventions, K1007-009 hybrid
observation policy C, K1007-011 rebuild contract, K1007-012 activation
baseline (211 activated orbits, 2 deferred circumbinary drafts).

## 1. Scope and honesty statement

This policy generates **gameplay-oriented procedural content**: physically
constrained, deterministic synthetic moons for the 211 existing activated
NASA-derived planets. It is NOT a prediction of undiscovered real moons.
Every generated value is tagged `generated` (P2-equivalent) in the schema and
carries run/seed/canonical-hash provenance. No observed (P0) value is ever
invented, and no generated value is ever presented as observed.

Out of scope (assignment §0): asteroid fields, new planets/stars, changes to
existing observed orbits, the two deferred circumbinary cases, mining/combat/
economy, V009+ asteroid membership.

## 2. Inputs (read-only) and their identities

| Input | Source | Identity |
|---|---|---|
| Planet rows (215) | `celestial_bodies` type_key='planet' | body_id + local_designation (natural identity) |
| Planet active orbits (211) | `orbits` | element set + mu + epoch, activated by K1007-012 |
| Parent star masses | `celestial_bodies` type_key='star' | 99/101 known; all 97 orbit-parents known |
| Physical constants | `game_constants` (V001 seeds) | G, solar/earth/jupiter mass, earth radius, AU |
| Policy config | versioned `MoonConfig` (§3) | `config_identity()` sha256 |
| Seed | fixed constant (§4) | run triple (generator_key, version, seed) |

Planet natural identity for determinism is **(system internal_designation,
planet local_designation)** — never body_id, never SQL iteration order.
Processing order: systems by internal_designation (ascii collation), planets
within a system by local_designation. The generator is a pure function of
(sorted inputs, config, seed): row IDs and insertion order cannot affect
output (REQ-013-003).

## 3. Versioned configuration (`MoonConfig`, all knobs tunable)

Run identity triple (same convention as K1007-007 `GenerationConfig`):

- `generator_key = "moon-populate"`
- `algorithm_version = "0.1.0"` (bump on ANY output-affecting change)
- `policy_version = "k1007-moons-v1"` (eligibility policy version)
- `seed = 0x4B31303037` (ASCII "K1007", fixed documented constant)

Policy knobs (defaults below; every value participates in
`config_identity()` = sha256 of canonical text):

### 3.1 Population bands (count caps and distributions)

Planet population class is chosen by parent planet mass (Earth-mass units,
from `game_constants` earth_mass_kg):

| Class | Mass range [M_E] | Count cap | Count distribution (P(0), P(1), …) |
|---|---|---|---|
| rocky | < 2 | 2 | 0.70, 0.20, 0.10 |
| super_earth | [2, 20) | 3 | 0.30, 0.30, 0.20, 0.20 |
| neptunian | [20, 100) | 8 | 0.05, 0.15, 0.25, 0.25, 0.15, 0.08, 0.04, 0.03 |
| giant | ≥ 100 | 20 | 0.02, 0.03, 0.05, 0.08, 0.10, 0.12, 0.12, 0.10, 0.09, 0.07, 0.055, 0.05, 0.04, 0.03, 0.02, 0.01, 0.005, 0.005, 0.0025, 0.0025 |

Rationale (documented heuristic, not occurrence rates):

- Mercury/Venus have 0 moons, Earth 1, Mars 2: rocky cap 2 with 70% zeros
  keeps small rocky planets moon-less or nearly so (assignment: "small rocky
  planets should not acquire implausibly large moon populations").
- Solar-system giants carry 16–146 known moons but the assignment caps at
  20; the giant distribution is weighted toward multi-moon systems while
  retaining a 2% zero chance (close-in tidal truncation is handled by the
  stability gates, §5, which trim counts further).
- Every distribution is a config table (like K1007-007 inclination bands):
  zero in any bucket is legal; frequencies must sum to 1.0 within 1e-9;
  cap ≤ 20 enforced by `validate()` (hard assignment limit).

### 3.2 Stability geometry

- Hill radius at periapsis (conservative):
  `r_H = a_p (1 - e_p) (m_p / (3 M_host))^{1/3}` using the planet's activated
  orbit `a_p, e_p` and parent-star mass `M_host`.
- Outer stability limit: `r_out = f_out · r_H`, `f_out = 0.35` (prograde
  long-term stability margin; the Domingos et al. critical prograde limit is
  ≈ 0.4895 r_H, so 0.35 leaves ≈ 29% margin — conservative by design).
- Inner limit (Roche): fluid Roche distance
  `d_Roche = 2.456 · R_p · (ρ_p / ρ_m)^{1/3}` with the moon's assumed
  density (§6). Require moon periapsis `a_m (1 - e_m) ≥ f_roche · d_Roche`
  with `f_roche = 1.25` clearance factor.
- Sibling separation: moons are placed on a geometric semimajor-axis ladder
  with factor `f_spacing = 1.35` per index (mutual-Hill-style separation
  grows outward; guarantees non-crossing even at max eccentricity because
  `a_{i+1}(1-e) > a_i(1+e)` whenever `f_spacing > (1+e)/(1-e)`, satisfied
  for e ≤ 0.06 with factor ≥ 1.13 — enforced by config validation).
  The outermost slot is anchored at `a_outer = r_out / u` with
  `u ~ U[1.05, 1.25]` (versioned margins `outer_anchor_margin_min/max`),
  leaving 5–25% clearance below `r_out`; the ladder extends inward from
  the anchor, index 0 = innermost, `a_i = a_outer / f_spacing^(n-1-i)`
  computed by repeated division (only correctly rounded ops, no `pow`).
- Eccentricity: uniform draw in `[0, e_max]`, `e_max = 0.06` (regular
  satellites are near-circular; small e keeps periapsis clearance robust).
- Inclination: uniform draw in `[0, i_max]` degrees relative to the planet's
  orbital plane, `i_max = 5.0`. **Documented P2 approximation:** planet
  obliquity is not in the dataset; regular moons orbit near the planet's
  equator, which is generally tilted to the orbital plane. Using the orbital
  plane as reference with small inclinations is the defensible bounded
  assumption; recorded per moon as warning `inclination_plane_assumed`.
- Node (`lon_asc_node`) and argument of periapsis: uniform in [0, 360);
  mean anomaly at epoch: uniform in [0, 360). All three are **synthetic
  procedural phase/orientation** (warning `synthetic_phase`), never
  attributed to NASA (REQ-013-002).

### 3.3 Moon mass/radius model

- Mass ratio `q = m_moon / m_planet`, two documented bands:
  - regular band (95% probability): log-uniform in `[1e-8, 3e-4]`
    (covers Phobos-like up to Ganymede-like q ≈ 7.8e-5);
  - large-satellite exception (5%): log-uniform in `[3e-4, 1.5e-2]`
    (Earth's Moon q ≈ 1.23e-2 is the physical upper anchor; this is the
    "documented defensible exception" path — warning
    `large_satellite_exception`).
- Moon density (P2 assumption, warning `density_assumed`):
  - planet mass < `icy_moon_threshold_earth` (default 20 M_E, the
    neptunian-band floor) → ρ_moon = 3000 kg/m³ (rocky);
  - planet mass ≥ threshold → ρ_moon = 1800 kg/m³ (ice-rich regular
    satellites; Galilean/Saturnian range).
  The tier is decided by the versioned config knob, not by band names, so
  re-banding cannot silently change moon densities.
- Radius from `R = (3 m / (4 π ρ))^{1/3}`; sanity gate `R_moon < R_planet`
  (fail-closed → retry/skip, §5).
- Gravitational parameter: `μ_moon = G (M_planet + M_moon)` recorded as
  `mu_source='generated'` (the moon mass itself is generated; the formula is
  exact two-body).

### 3.4 Missing-attribute tiers (P0→P3 mapping)

| Input state | Tier | Action |
|---|---|---|
| Planet mass known (all 211 active-orbit planets) | P1-derived (NASA mass) | used directly |
| Planet radius known (188/215 overall; subset of active) | P0/P1 | used directly |
| Planet radius NULL | P2 | estimate `R_p = (3 M_p / (4 π ρ_est))^{1/3}` with ρ_est = 5500 kg/m³ (rocky) or 1300 kg/m³ (giant ≥ 100 M_E) by mass class; warning `parent_radius_assumed`; stored quality stays NULL in `celestial_bodies` (never fabricated into the observed table) |
| Planet mass NULL | P3 | skip planet, reason `parent_mass_unavailable` (currently zero cases) |
| Parent-star mass NULL | P3 | skip planet, reason `host_mass_unavailable` (currently zero among active-orbit planets) |
| Parent is barycenter / unresolved binary | P3 | skip, reason `host_hierarchy_ambiguous` (currently zero: all 211 parents are single stars; the 2 circumbinary drafts are already deferred upstream and have no active orbit) |
| No active orbit (deferred/excluded) | P3 | skip, reason `parent_not_activated` — bodies 26, 40, 46, 150 (REQ-013-002: never generate for unbound/excluded/deferred planets) |

Gate evaluation order (deterministic; the first violation decides the
recorded reason code): `parent_not_activated` → `parent_mass_unavailable`
→ `host_mass_unavailable` → `host_hierarchy_ambiguous` →
`parent_orbit_invalid` (non-finite or out-of-range active-orbit elements,
μ ≤ 0, or negative epoch) → band classification (`no_population_band` if
no band window contains the mass — structurally unreachable with the
default unbounded giant band) → `hill_sphere_too_small` →
`parent_radius_invalid` (defensive: assumed-radius derivation failed) →
`no_stable_slot` (the outer Hill limit does not clear the Roche limit, so
not even one moon fits). A bad planet never fails the run: it produces one
skipped outcome and processing continues (REQ-013-003).

## 4. Determinism architecture

Reuses the K1007-007 pinned machinery (`generation/rng.hpp`):

- Engine `std::mt19937_64`; domain separation via FNV-1a + splitmix64.
- Per-planet subseed:
  `subseed(planet) = derive_system_subseed(seed, "k1007-moons-v1",
  generator_key, algorithm_version, config_identity + "|" + system + "|" +
  planet)` — the pinned K1007-007 derivation
  `splitmix64(seed ^ splitmix64(FNV1a(prefix|key|version|identity)))`.
- Per-moon stream: `derive_body_subseed(subseed(planet), moon_index)` =
  `splitmix64(subseed(planet) ^ moon_index)` with a 0-based moon_index
  (the pinned body-stream derivation, reused rather than reinvented).
  Fixed draw order per attempt (part of algorithm_version): count draw
  and anchor draw on the planet stream first; then per moon — q-band draw
  → q draw → e draw → i draw → node → argp → mean anomaly. Redraws after
  a validation failure continue the same moon stream (deterministic).
- Same (inputs, config, seed) ⇒ byte-equivalent canonical moon definitions
  across runs, independent of row IDs, SQL order, threads, wall clock
  (REQ-013-003). Verified by permanent double-run + shuffled-input tests.

## 5. Candidate generation, validation budget, and trimming

Separation of concerns (REQ-013-003):

1. **Candidate generation** (pure): per eligible planet, draw count and moon
   candidates from the planet's subseed streams.
2. **Validation** (pure, fail-closed per moon): finite values;
   `d_Roche·f_roche ≤ a_m(1-e_m)`; `a_m(1+e_m) ≤ r_out`;
   `R_moon < R_planet`; `0 ≤ q < 1`; sibling ladder ordering; period finite
   positive.
3. **Bounded deterministic retry**: a failing candidate is redrawn at most
   `max_candidate_retries = 3` additional times from the same moon stream
   (fixed budget, documented; 4 total attempts); after the budget the moon
   is dropped and the planet continues with fewer moons (note
   `dropped_after_retry_budget:count=D`). If the ladder cannot fit the
   drawn count between the inner and outer limits, the count is **trimmed**
   to the largest n whose innermost slot clears the Roche limit (note
   `trimmed_to_fit_stability:requested=N;kept=K`) — never crammed, never
   padded to hit a number. Zero moons is a valid terminal result: the
   outcome decision is `zero_moons` (reason_code NULL) and the notes carry
   the trim/drop record; the structural case where not even one slot fits
   inside the Hill limit is the skip reason `no_stable_slot`.

Skip/trim reason codes (stable identifiers, recorded per planet):
`parent_not_activated`, `parent_mass_unavailable`, `host_mass_unavailable`,
`host_hierarchy_ambiguous`, `parent_orbit_invalid`, `no_population_band`,
`hill_sphere_too_small`, `parent_radius_invalid`, `no_stable_slot`.
Per-moon drop notes: `dropped_after_retry_budget`,
`trimmed_to_fit_stability` (outcome notes, VARCHAR(255)-bounded).

## 6. Canonical identity and hashing

Per-moon canonical text (fixed field order, shortest-round-trip doubles,
sha256 — same convention as K1007-007 canonical.cpp):

```
moon-canonical-v1
policy=<policy_version>
algorithm=<algorithm_version>
config=<config_identity>
system=<system internal_designation>
parent=<planet local_designation>
index=<i>
moon_seed=<u64>
mass_kg=<m>
radius_m=<R>
semi_major_axis_m=<a>
eccentricity=<e>
inclination_deg=<i>
lon_asc_node_deg=<node>
arg_periapsis_deg=<argp>
mean_anomaly_at_epoch_deg=<M0>
epoch_game_us=<E>
mu_m3_s2=<mu>
parent_semi_major_axis_m=<a_p>
parent_eccentricity=<e_p>
parent_mass_kg=<m_p>
parent_radius_m=<R_p or 'assumed:R'>
parent_mu_m3_s2=<mu_p>
host_mass_kg=<M_host>
```

- `moon_seed` = per-moon subseed (stable natural identity inside the run).
- Batch hash = sha256 of the concatenated per-moon canonical texts in
  (system, planet, index) order, prefixed `"k1007-moon-batch-v1\n"` (same
  gate pattern as K1007-010/012 batch identities). The apply gate requires
  this exact hash.
- Moon `local_designation = "<system_designation>-M<k>"` (k = 1-based,
  zero-padded to 2, **contiguous over surviving moons in ladder order** —
  retry gaps in the ladder index are not reflected in names; the stable
  run identity is `moon_seed`). ASCII, ≤ 64 chars (system designations are
  VARCHAR(32)), UNIQUE within system by the existing
  `uq_bodies_system_designation`; clearly distinct from NASA planet-letter
  designations. `display_name` is set to `"<system_designation> moon <k>"`.

Per-moon warning codes and fixed emission order:
`parent_radius_assumed` (only when the P2 radius tier was used),
`large_satellite_exception` (only for the large-q band),
`density_assumed`, `inclination_plane_assumed`, `synthetic_phase`.

## 7. Reproducibility acceptance tolerances

- Two runs on identical inputs: canonical texts byte-identical (exact, not
  tolerance-based).
- Propagated positions (Phase 3/4): bit-identical doubles across rebuilds
  (the K1007-012 precedent: same operation order ⇒ same bits).
- Any config/seed change produces a different run identity by construction
  (new generation_runs row; never overwrites an existing moon population).

## 8. Limitations (candid)

- Moon counts and the q-band mixture are gameplay-oriented heuristics anchored
  to solar-system scale, not fitted occurrence rates.
- Planet obliquity, moon composition, and tidal evolution are not modeled;
  inclinations reference the planet's orbital plane (documented assumption).
- The Hill-sphere treatment is two-body instantaneous; stellar tides and
  long-term perturbations are out of scope (consistent with the project's
  two-body-only simulation contract).
- 27 planets lack NASA radius; the assumed-radius tier is used for the Roche
  geometry only and is recorded as a warning; it never fabricates an observed
  value.