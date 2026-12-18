# K1007-013 — Final report (owner handoff)

Date: 2026-12-16. Assignment: `assignments/K1007-013/assignment.md`
(REQ-013-001 … REQ-013-010). Status: **all requirements implemented and
verified by execution; no blocked items. STOP — AWAITING OWNER REVIEW.**
No changes staged or committed (HEAD `616b770`, owner policy). No asteroid
generation started (out of scope; not begun).

## 1. What was delivered

Deterministic, physically constrained procedural moons for the Kepler-1007
catalog, end to end:

1. **Policy of record** (`moon-generation-policy.md`): versioned config
   (0–20 moons/planet, rocky-vs-giant bands, Hill/Roche/periapsis geometry,
   separation spacing, P0–P3 missing-data ladder), stable canonical identity
   and hashing, determinism architecture, candid limitations.
2. **Schema + persistence** (`schema-and-identity-contract.md`, V009,
   `src/moons/`): additive `moon_population_entries/outcomes/warnings`
   tables; moon bodies/orbits/provenance reuse existing tables unchanged;
   gated transactional apply with batch-identity gate, idempotence,
   conflict refusal, rollback-to-zero, FK and NASA-immutability guarantees.
3. **Simulation integration** (Phase 3): `hierarchical_position` propagator
   + pure `src/sim/hierarchical_positions` module (orbit-chain build with
   cycle guard/depth cap, star-anchor gating) + `kepler1007-orbit-positions
   --hierarchical`; the existing server loader is fully generic and unchanged
   — moon orbits load through the same dedicated-server active-orbit path as
   planets, with correct parent-child composition (moon → planet →
   star/barycenter).
4. **One-command reconstruction** (Phase 4): `tests/rebuild-dev-db.sh`
   extended with pinned-identity `moon-verify` → gated `moon-apply` →
   `verify-moons` stages; reproduces the K1007-012 activated baseline AND
   the moon population from an empty local `kepler1007` DB, no manual SQL,
   no network, fail-closed on any hash/seed/policy/schema drift.
5. **Permanent tests**: `kepler_validation_moons`,
   `kepler_validation_moon_apply` (1826 checks), HIER/PROP sections of
   `kepler_validation_server_orbits` (418/418 checks) — positive controls,
   failure paths with actual exit codes, offline/fake clearly separated from
   real-MariaDB acceptance.

## 2. Actual numbers (read-only DB queries, rebuilt state)

| Quantity | Value |
|---|---|
| Systems in catalog | 101 |
| Planets considered as moon candidates | 215 (incl. 4 without active orbits) |
| Planets with moons generated | **144** |
| Zero-moon planets (policy decision, not an error) | **43** |
| Skipped planets | **28** (`no_stable_slot` 24, `parent_not_activated` 4) |
| Moons generated and activated (committed) | **617** |
| Per-planet moon count range | 1–13 (policy ceiling 20 never reached) |
| Systems with ≥1 moon | 88 of 101 |
| Per-system distribution (moons/system → systems) | 1→4, 2→6, 3–4→18, 5–9→42, 10–20→18 (system totals up to 21 across multiple planets; mean 7.01) |
| Warnings | 1959: `density_assumed` info ×617, `inclination_plane_assumed` info ×617, `synthetic_phase` info ×617, `parent_radius_assumed` warn ×73, `large_satellite_exception` warn ×35 |
| Active planetary orbits | **211 preserved, bit-identical** to their applied solutions (hard check in both rebuilds) |
| Deferred circumbinary candidates | 2 (`BEBOP-4 AB b`, `2MASS J01033563-5515561 AB b`) still orbitless, untouched |
| Pre-LIVE DB policy | existing local `kepler1007` only; disposable/rebuildable; no second database |

## 3. Physical validation

- Every moon orbit is checked against Hill-radius stability, Roche-style
  inner limits where applicable, parent periapsis, and inter-moon separation
  spacing before acceptance; unstable candidates are trimmed (24 planets had
  no stable slot at all → `no_stable_slot`).
- Mass/radius of moons follow the policy's scaling model; missing planet
  attributes are handled under the documented P0–P3 ladder with explicit
  warning codes (73 assumed parent radii, 35 large-satellite exceptions,
  all flagged — never silent).
- High-eccentricity behavior is proven, not assumed: permanent tests verify
  exact periapsis `a(1−e)` / apoapsis `a(1+e)` at exact mean-anomaly times,
  radius bands, and composed-offset identities on an e=0.9 fixture; the
  committed real 11 Com b / 11 Com-M01 elements cross-check the hand-
  composed reference sum bit-exactly at six timestamps.

## 4. Reproducibility (REQ-013-008)

Two independent clean rebuilds via the extended script (each DROP/CREATEs
only `kepler1007` from empty; exit 0; 16 s / 14 s; logs
`evidence/rebuild-run-{1,2}.log`). All seven canonical comparison artifacts
— moon canonical content (617 rows), per-planet outcomes (215), warning
distribution, 211 planet orbits, full 828-orbit dump, hierarchical
propagated positions at the 2y+14d+23min uptime case and at t=0 — are
**bit-for-bit identical** between the two runs
(`evidence/rebuild-comparison.md`, sha256 recorded per artifact). Only
non-semantic IDs/timestamps are excluded; body_ids turned out deterministic
too. Fail-closed gates re-verified live: wrong approved batch → exit 4,
zero writes; idempotent reapply → zero new rows.

## 5. Simulation acceptance (REQ-013-006)

- Moons load through the existing dedicated-server active-orbit path; real
  server startup on the rebuilt DB: exit 0,
  `universe loaded (systems=101, bodies=933, stars=101, planets=215,
  orbits=828)`, 5 bounded ticks clean — including zero-moon systems and
  orbitless (deferred) parents.
- Absolute moon positions = planet-relative + moon-relative composition via
  the orbit chain, units/time/frame consistent (µs game time, SI lengths);
  verified at multiple timestamps incl. the uptime case, high-eccentricity
  bounds, parent motion (relative offset periodicity, non-vacuous parent
  displacement) and repeatability (`memcmp` bit-identical across recomputes
  and fresh loads).
- No N-body substitution and no circular-only shortcut anywhere in the
  stack; hierarchy is a pure, permanently tested module.

## 6. Verification matrix (REQ-013-009; `evidence/verification.md`)

| Suite | Config | Result |
|---|---|---|
| Routine CTest (17 tests) | Debug | 17/17 PASS, 41.52 s |
| Routine CTest (17 tests) | Release | 17/17 PASS, 5.71 s |
| Integration CTest (19 tests, LIVE_DB+SCHEMA_TESTS) | Release | 19/19 PASS, 7.79 s |
| `kepler_schema_live_integration` (real MariaDB migration/constraints/persistence, K1007-TEST fixtures self-cleaned) | integration | PASS, 2.07 s |
| `kepler_live_db_acceptance` (real TLS connection, read-only) | integration | PASS |
| Server load + long-time propagation | real DB | exit 0 (above) |
| `kepler_validation_moon_apply` | all | PASS, 1826 checks |
| `kepler_validation_server_orbits` (HIER/PROP) | all | PASS, 418/418 checks |
| `git diff --check` / staged / HEAD | repo | clean / none / `616b770` |
| Credential-leak scan (recursive, literal + deref patterns) | repo + evidence | clean |

Failures encountered and fixed during the assignment (all with permanent
regression coverage): uint64 seed bind (D07), per-system designation
numbering (D08), and two stale V009 inventory spots in the rebuild script
found while extending it (Phase 4). No verification step failed in Phase 5.

## 7. Limitations (candid)

- **Gameplay-oriented procedural content, not science prediction**: the moon
  populations are heuristic, stability-constrained content for the game;
  they are not predictions of undiscovered real moons.
- **Approximations flagged, not hidden**: synthetic mean anomalies, assumed
  densities/inclination planes and assumed parent radii are recorded as
  info/warn codes on every affected moon (1959 warnings).
- **Coordinates are system-origin-relative**: all 101 catalog systems carry
  NULL position (`position_quality='unknown'`), so hierarchical positions
  compose from the chain-terminating star as origin; galactic-absolute
  coordinates are unavailable and were not fabricated (D09).
- **Server consumption model**: startup loads the full orbit universe and
  propagation is evaluated on demand (K1007-012 precedent); no runtime tick
  subsystem was invented for this assignment.
- **Two rebuilds, not N**: the requirement is "at least two"; both passed.
  Rebuilds ran sequentially against the same server/build tree — "independent"
  means reconstruction from an empty DB with no reliance on previous state.
- 4 candidate planets have no active orbit (2 deferred circumbinary cases +
  2 others); their moons are correctly withheld (`parent_not_activated`).

## 8. Deliverables index

- `assignments/K1007-013/assignment-progress.md` — requirement/decision
  register (R001–R010, D01–D10), full action log.
- `moon-generation-policy.md`, `schema-and-identity-contract.md`.
- `evidence/preflight.md`, `evidence/generation-preview.md`,
  `evidence/database-acceptance.md`, `evidence/simulation-acceptance.md`,
  `evidence/rebuild-comparison.md`, `evidence/verification.md`.
- Retained data/logs: rebuild logs, three CTest logs, server-load log,
  canonical TSV artifacts, 828-orbit dumps, position outputs.
- Code: `src/moons/`, `src/sim/hierarchical_positions.*`,
  `src/sim/kepler_propagation.*` (Phase 3 addition),
  `src/verification/orbit_positions_tool.cpp` (`--hierarchical`),
  `migrations/V009__moon_population.sql`, tests, `tests/rebuild-dev-db.sh`.

**STOP — AWAITING OWNER REVIEW.**