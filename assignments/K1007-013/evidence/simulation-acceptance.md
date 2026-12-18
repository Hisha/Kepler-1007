# K1007-013 Phase 3 — Simulation acceptance evidence

Date: 2026-12-16. Requirement: REQ-013-006 (hierarchical Keplerian
simulation integration) with the Phase 3 permanent-test additions of
REQ-013-007. Toolchain: CMake 4.2.3, GCC 15.2.0, build dir `build/debug`
(Debug). No HishaFramework SDK surface is used by this phase (pure C++
sim modules; the loader read path is pre-existing and unchanged).

## 1. Scope and design of record

- `hierarchical_position(chain_bottom_up, t_us, out, err)` added to
  `src/sim/kepler_propagation.{hpp,cpp}`: every link propagates with the
  production two-body operation order (K1007-008 §3) at its OWN
  `epoch_game_us`; relative offsets accumulate bottom-up in a fixed order
  (bit-reproducibility); fail closed on empty chain, any link failure, or
  non-finite sum. Frame contract (register D09) documented in the header:
  all 101 catalog systems carry `position_quality='unknown'`, so the only
  faithful frame is system-relative with the chain anchor as origin.
- New pure module `src/sim/hierarchical_positions.{hpp,cpp}`:
  - `build_orbit_chain(universe, body_id, ...)`: walks the attached-orbit
    parent chain bottom-up (body's own elements first), visited-set cycle
    guard, depth cap `kMaxOrbitChainDepth = 1024`, cross-system guard,
    reports the anchor body (the topmost link's focus with no orbit row).
  - `absolute_body_position(universe, body_id, t_us, ...)`: fails closed
    with an actionable diagnostic when the anchor is not the system star
    (deferred-parent case); otherwise delegates to `hierarchical_position`.
- Wiring (register D10): both linked into `kepler1007-server` and the
  `kepler_validation_server_orbits` test target. `src/server/universe_loader.cpp`
  and all migrations are UNCHANGED — the loader is fully generic and moon
  rows are ordinary orbit rows. No new runtime tick subsystem (K1007-012
  precedent: startup loads orbits; propagation is evaluated on demand).
- `kepler1007-orbit-positions` gains `--hierarchical`: two-pass chain walk
  over the 10-column orbit dump (a parent with no orbit row in the dump is
  the anchor), fail closed on cycles, duplicate `body_id`, and depth-cap
  violations. The default focus-relative mode is byte-identical to the
  K1007-012 behavior (single bad row still fails the whole run).
- Exit codes: 0 success; 2 usage; 3 input/parse/propagation failure.

## 2. Permanent tests (`tests/test_server_orbits.cpp`, HIER sections)

All database-free, network-free, environment-free, deterministic
(fake `IQuerySource` + compile-time fixtures). The suite now contains 81
named HIER check literals across these sections:

| Section | Property proven |
|---|---|
| `HIER-chain-*` | Moon chain = [moon, planet] bottom-up with anchor = star; single-link planet chains (including a second system's own star); star-without-orbit and unknown-body rejected fail-closed; chain elements bit-equal the loader-attached orbits |
| `HIER-zeromoon-*` | Zero-moon system startup: loader accepts a complete moonless system; its planet composes normally (single-link identity at uptime) |
| `HIER-deferred-parent-*` | Moon under an orbitless planet: loader ACCEPTS (startup tolerance); chain is the single moon link anchored at the deferred planet; `absolute_body_position` fails closed with an actionable diagnostic; output untouched |
| `HIER-identity-*` | Bit-exact composition identity `moon(t) = planet(t) + moon_focus_rel(t)` (and a second moon sharing the planet) at six timestamps: 0, 12 345 µs, P/4, P, 3P+7, and the 2y+14d+23min uptime case (64 282 980 000 000 µs); single-link planet identity; triangle bounds on the composed position |
| `HIER-epoch-*` | Per-link epochs: moon epoch 5e8 µs vs planet 0; chain carries per-link epochs; composition bit-exactly equals per-link propagation at each link's OWN epoch (an epoch-sharing implementation would disagree) |
| `HIER-high-ecc-*` | e = 0.9 fixture: exact periapsis a(1−e) and apoapsis a(1+e) radii at their exact mean-anomaly times (a circular-only shortcut cannot reproduce both); focus-relative radius bands; composed offset from the planet equals the focus-relative position; triangle bounds |
| `HIER-parent-motion-*` | Relative offset returns after one full moon period (≤ 1e-9·a); parent displacement non-vacuous (≥ 1e-3·a_p); moon ABSOLUTE displacement equals the parent's displacement over one moon period (≤ 1e-6·|Δp| + 1e-3 m) — a focus-relative-only implementation would be off by the whole parent displacement; moon stays inside the planet's eccentric band across 17 samples over two periods |
| `HIER-repeat-*` | Repeatability: same universe recomputed and fresh load from identical rows — `memcmp` bit-identical at uptime (covers signed zeros) |
| `HIER-gold-*` | GOLD cross-check of the committed REAL 11 Com b (body 4) / 11 Com-M01 (body 401) elements against the hand-composed K1007-008 §3 reference sum (`ref_star_position(planet) + ref_star_position(moon)`), bit-exact at six timestamps incl. uptime; per-link radius bands; triangle bounds; finiteness |

The 11 Com fixture literals in `kHier11Com` were verified bit-exact against
the stored doubles by SQL equality comparison on the live DB before use
(all 14 element comparisons returned OK: `a_planet_OK` … `mu_moon_OK`).

## 3. Commands and actual results

| Command | Result |
|---|---|
| `cmake --build build/debug --target kepler1007-server kepler1007-orbit-positions kepler_validation_server_orbits -j 8` | exit 0, no warnings |
| `timeout --kill-after=5s 60s ./build/debug/tests/kepler_validation_server_orbits` | `418/418 checks passed`, exit 0 |
| `timeout --kill-after=5s 600s ctest --test-dir build/debug --output-on-failure --timeout 120` | **17/17 PASS**, 0 failed, 41.96 s total |

## 4. Real-DB tool smoke (`--hierarchical` over the full catalog)

Input dump (read-only, retained as `evidence/k13-orbits-828.tsv`,
sha256 `b3091b4d…495a1d`), 828 rows:

```sql
SELECT body_id, parent_body_id, semi_major_axis_m, eccentricity,
       inclination_deg, lon_asc_node_deg, arg_periapsis_deg,
       mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2
FROM orbits ORDER BY body_id;
```

| Command (game time in µs) | Exit | Output |
|---|---|---|
| default mode, t = 64 282 980 000 000 | 0 | 828 rows, sha256 `0644dfc4…782` (working copy) |
| `--hierarchical`, t = 64 282 980 000 000 | 0 | 828 rows, sha256 `8f110ed7…7501` (retained `evidence/k13-out-hier-uptime.tsv`) |
| `--hierarchical` rerun, same t | 0 | byte-identical (sha256 match `8f110ed7…7501`) |
| `--hierarchical`, t = 0 | 0 | 828 rows |

Cross-mode comparison (exact field matching on `body_id`):

- The 211 planet rows are **bit-identical** between default and
  hierarchical modes — single-link composition is exact (the +0.0
  accumulation does not perturb values).
- All **617 moon rows differ** between modes — the composition adds the
  parent planet's motion, as required (no circular-only or focus-only
  shortcut).

Negative/fail-closed paths (actual exit codes):

| Input | Exit | Diagnostic |
|---|---|---|
| empty dump | 3 | `orbits dump is empty` |
| missing file | 3 | `cannot open orbits dump` |
| cyclic parent chain (10→11→10) | 3 | `parent chain contains a cycle` |
| duplicate `body_id` | 3 | `duplicate body_id 10 in the orbits dump` |
| missing `--game-time-us` | 2 | usage |
| no arguments | 2 | usage |

## 5. Database preservation (read-only re-verification)

| Query result | Value |
|---|---|
| orbits by parent-body type | 211 planet + 617 moon = 828 total |
| celestial_bodies | 933 |
| schema_migrations rows | 9 (V009 applied) |

No database writes were performed in Phase 3. V001–V009 migrations, the
protected NASA snapshots, the loader, and the 211 activated planetary orbit
rows are untouched (the 211 planet rows re-propagate bit-identically in both
tool modes; the deferred circumbinary cases remain orbitless and unchanged).

## 6. Limitations (candid)

- **Frame**: positions are system-relative with the chain anchor (system
  star) as origin. Galactic-absolute coordinates are not representable —
  every catalog system carries `position_quality='unknown'` (register D09).
  Nothing is fabricated for the unknown galactic offsets.
- **Deferred parents**: a moon under an orbitless parent loads fine but has
  no representable absolute system position; `absolute_body_position`
  fails closed with an actionable diagnostic rather than returning a
  meaningless sum.
- **Model**: pure two-body per link (Kepler), no N-body substitution, no
  circular-only shortcut (proved by the e = 0.9 exact
  periapsis/apoapsis checks). Moon orbits inherit their parent planet's
  epoch (0 for all 211 planet orbits from K1007-012); per-link epochs are
  nevertheless supported and tested.
- **Consumption vehicle**: the hierarchical stack is linked into the server
  binary and exercised by permanent tests plus the offline
  `kepler1007-orbit-positions --hierarchical` mode; the server does not
  evaluate positions during ticks (K1007-012 precedent, register D10).