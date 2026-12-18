# K1007-012 — Simulation / propagation test evidence (REQ-012-006, REQ-012-007 subset)

**Project:** Kepler-1007 · **Assignment:** K1007-012 · **Date:** 2026-12-16
**Toolchain:** CMake 4.2.3, GCC 15.2.0, HishaFramework SDK 0.2.1-mariadb.
**Suite:** `kepler_validation_server_orbits` (192 checks) + the production
propagator module `src/sim/kepler_propagation.{hpp,cpp}`. Nothing staged or
committed.

## 0. Verdict

**PASS.** The dedicated-server active-orbit read path and the Keplerian
propagator are validated by 192/192 deterministic checks (Debug **and**
Release): solver semantics, 3-1-3 rotation identities, propagation invariants,
bit-exact golden agreement with the K1007-008 §3 reference operation order over
five named real-orbit cases at six epochs including the 2-years + 14-days +
23-minutes uptime case, fail-closed input validation, and the loader's
SELECT-only orbits read path (zero/partial startup, hierarchy, invalid
references, schema-range, NULL/duplicate/drift, query failure). **REQ-012-006:
PASS.**

## 1. Production propagator module

`src/sim/kepler_propagation.{hpp,cpp}` is a pure, position-only two-body
Keplerian propagator implementing the K1007-008 §3 reference operation order:

- **Kepler solve:** Newton–Raphson on `E − e·sin E = M`, seed `E = M`,
  iteration cap 50, tolerance `1e-14`;
- **Mean-anomaly propagation:** `n = +360°/P`,
  `M(t) = normalize360(M0 + n·(t − t_epoch))`;
- **Frame:** perifocal radius rotated by **3-1-3** `R_z(Ω)·R_x(i)·R_z(ω)`
  (the sky-vs-system-plane distinction is preserved — `i` is used exactly as
  stored, never reinterpreted);
- **Time axis:** the stored `epoch_game_us` microsecond integer is converted to
  seconds for the epoch-delta computation (the one deliberate difference from
  the seconds-based reference, exact for integer-µs timestamps);
- **Fail-closed validation:** non-finite / non-positive / overflow inputs are
  rejected; position-only output (no velocity, no N-body, no circular shortcut).

There is **no automatic activation on startup** and **no N-body/circular
shortcut**: the loader reads already-active `orbits` rows and propagates them;
it never creates or activates an orbit.

## 2. Offline deterministic suite — `kepler_validation_server_orbits` (192 checks)

Database-free, network-free, environment-free, fully deterministic (the ONLY
inputs are compile-time fixture rows; live-MariaDB variants live in the opt-in
gated suites, never here). Every check is an explicit result inspection — **no
`assert`** — active in Release. Coverage:

- **PROP-*** Kepler solver semantics (Newton–Raphson seed/cap/tolerance,
  Kepler-equation residual), 3-1-3 rotation identities, propagation invariants
  (circular radius constancy, periapsis/apoapsis, period recovery,
  determinism), the 2-years + 14-days + 23-minutes uptime case, and fail-closed
  input validation (non-finite, non-positive, overflow);
- **GOLD-*** named-case golden propagation over **REAL activated-orbit
  elements** (Kepler-1007 b, BD-10 3166 b, Kepler-32 b, Kepler-32 c,
  BD+15 2375 b): **bit-exact** agreement with the K1007-008 §3 reference
  operation order at **six epochs including the uptime case**, plus
  radius-band invariants; plus the K1007-008 §6.3 element golden for
  Kepler-1007 b (inclination 89.94 verbatim, eccentricity zero, µ golden,
  epoch zero);
- **LOAD-*** the loader's orbits read path over a fake `IQuerySource`:
  **zero-orbit startup**, partial activation, parent hierarchy (including a
  deep chain), invalid references (unknown body/parent, self-orbit,
  cross-system parent, cycles), schema-range violations (V003 CHECK contract),
  NULL/duplicate/drift rows, query failure, and a **SELECT-only statement
  audit** proving the loader never activates anything at startup.

## 3. Named-case fixture provenance (reproducibility)

The GOLD element rows are the draft `orbit_solutions` rows of the pinned review
snapshot — source `nasa-nexsci-pscomppars/20261214T211546Z`, generator
`universe-populate/0.1.0`, seed `20261215`, manifest `state_hash 433ba8d3…`
(K1007-012 `review-manifest-v1.json`). They are exactly the values the gated
activation engine writes to `orbits` for these five approved `P1_derived`
candidates, so the rebuild replay (REQ-012-008) reproduces them bit-for-bit —
confirmed by the byte-identical propagated-positions digest `4160050b…` across
the manual activation and all three clean rebuilds (see
`evidence/rebuild-comparison.md`).

The **two deferred named cases** (BEBOP-4 AB b, 2MASS J01033563-5515561 AB b,
blocker `BIND-CIRCUMBINARY-INCOMPLETE`) never receive an `orbits` row and
therefore have **no propagation fixture** here — deferred candidates are
covered by the activation tests (recorded blocker) and the final report, and no
orbit/position is invented for them.

## 4. Uptime convention (REQ-012-006 "2 years + 14 days + 23 minutes")

The repository defines game time as a **linear BJD day offset** with no
leap-year or Julian-year convention (`orbital_math.hpp` §epoch map). This
suite therefore defines **2 years := 2 × 365 days = 730 days**. The uptime case
is:

```
730 d + 14 d + 23 min = 744 d + 23 min
                      = 64 282 980 s
                      = 64 282 980 000 000 µs   (epoch_game_us axis)
```

This convention is documented here, in the `test_server_orbits.cpp` header, and
in `evidence/rebuild-comparison.md` §6; the retained `positions-uptime.txt`
artifact is produced at exactly this game-time value.

## 5. Server integration (progress entry 25)

- `Universe` gained `OrbitInfo` / `set_orbit` / `counts.orbits`
  (`src/sim/universe.hpp`);
- the dedicated-server loader's orbits read path is SELECT-only with three
  passes (`src/server/universe_loader.{hpp,cpp}`); zero/partial orbits load
  successfully; hierarchy checks are structural only;
- the server summary reports an `orbits=` count
  (`src/server/server_application.cpp`);
- the pure/offline vehicle `kepler1007-orbit-positions`
  (`src/verification/orbit_positions_tool.cpp`) reads a TSV dump of `orbits`
  and propagates every row with the production propagator, emitting
  byte-stable full-precision positions (no SDK/DB/network); any bad row fails
  the whole run (exit 3, fail closed). It is the positions source for the
  rebuild comparison.

## 6. Commands and observed results

```bash
cmake --build build/release -j"$(nproc)"   # exit 0, no warnings
timeout --kill-after=5s 300s ctest --test-dir build/release --output-on-failure  # 15/15 passed
./build/release/tests/kepler_validation_server_orbits   # 192/192 checks passed

# propagated positions at the uptime epoch (from the retained orbits dump)
./build/release/src/kepler1007-orbit-positions \
    --orbits assignments/K1007-012/evidence/orbits-activated.tsv \
    --game-time-us 64282980000000 \
    > assignments/K1007-012/evidence/positions-uptime.txt   # sha256 4160050b…
```

Observed: `kepler_validation_server_orbits: 192/192 checks passed`; Debug CTest
15/15; Release CTest 15/15.

## 7. Conclusion

The dedicated-server loader consumes already-active orbits read-only and
propagates them with a fail-closed, position-only Keplerian propagator that is
bit-exact against the K1007-008 reference operation order, including at the
required 2-years + 14-days + 23-minutes uptime. No activation occurs at
startup, and no orbit or position is invented for deferred candidates.
**Simulation / propagation tests: PASS.**