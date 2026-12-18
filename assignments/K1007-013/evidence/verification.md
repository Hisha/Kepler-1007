# K1007-013 Phase 5 — Complete evidence and verification audit

Date: 2026-12-16. Requirement: REQ-013-009 (Debug/Release CTest, all relevant
existing tests, new offline tests, actual MariaDB migration/constraint/
persistence tests, server load and long-time propagation checks; exact
commands/exit codes/durations; confirmation that the 211 planetary active
orbits and NASA observation/snapshot/migration hashes are preserved; audit of
`git diff --check`, tracked/untracked scope, credential leaks and staged
changes; no staging/commits).

Toolchain: CMake 4.2.3, GCC 15.2.0 (Ubuntu 15.2.0-16ubuntu1), HishaFramework
SDK 0.2.1-mariadb (via `CMAKE_PREFIX_PATH` in build caches only), MariaDB
server/client 11.8.6 (client 15.2). Database: the existing local `kepler1007`
development database only (pre-LIVE disposable-DB policy); credentials
sourced from `.local/database.env`, never printed or committed.

All test executions used explicit timeouts (`timeout --kill-after=… …`
wrappers plus per-test CTest TIMEOUT properties). No test was skipped,
weakened or excluded.

## 1. Build and CTest matrix

| Configuration | Build command | Build exit | CTest command | Result |
|---|---|---|---|---|
| Debug (`build/debug`) | `cmake --build build/debug -j 8` | 0 | `timeout --kill-after=30s 900s ctest --test-dir build/debug --output-on-failure --timeout 120` | **17/17 PASS**, 0 failed, 41.52 s, exit 0 |
| Release (`build/release`) | `cmake --build build/release -j 8` (Phase 4) | 0 | same pattern, `--test-dir build/release` | **17/17 PASS**, 0 failed, 5.71 s, exit 0 |
| Integration (`build/integration`, `KEPLER_ENABLE_LIVE_DB_TESTS=ON`, `KEPLER_ENABLE_SCHEMA_TESTS=ON`) | `cmake --build build/integration -j 8` | 0 | `timeout --kill-after=30s 1800s ctest --test-dir build/integration --output-on-failure --timeout 300` (KEPLER_DB_* env exported) | **19/19 PASS**, 0 failed, 7.79 s, exit 0 |

Retained logs (sha256):

- `evidence/k13-debug-ctest.log` — `baff938ee2053a6b141c132dab3b8f6adbad0bed47a7ce34ce80b818cae9cae3`
- `evidence/k13-release-ctest.log` — `24e0151df6af550ee5e9131014bbe5c4149902e1bfa95e69ed564f87d90d9d89`
- `evidence/integration-ctest.log` — `48c2c230e7f8f1dba270b623ac760efbb1c902f675eddb090b597a65b53662cd`

The Debug/Release suites (17 tests) are the routine offline matrix: SDK
integration, negative host/package-discovery/database-configuration failure
paths, deterministic validators (orbit rules, persistence, activation,
review, catalog, generation, server core, server orbits incl. the Phase 3
HIER sections, **moons**, **moon apply**), negative server startup, and the
snapshot-generation / orbit-preview acceptance tests. The integration tree
adds 2 tests on top: `kepler_live_db_acceptance` and
`kepler_schema_live_integration`.

Key K1007-013 suites executed in all three trees (offline, no DB required):

- `kepler_validation_moons` — deterministic generation policy/stability/
  identity tests (REQ-013-007 positive + negative controls).
- `kepler_validation_moon_apply` — apply-engine acceptance: **1826 checks**
  (gate refusals, conflict refusal, rollback-to-zero, idempotence, FK and
  NASA-immutability paths, uint64 seed-bind and designation-numbering
  regressions D07/D08).
- `kepler_validation_server_orbits` — **418/418 checks** incl. the Phase 3
  HIER/PROP sections (parent hierarchy, zero-moon startup, deferred-parent
  tolerance, high-eccentricity bounds, long-time propagation, repeatability).

## 2. Actual MariaDB migration / constraint / persistence tests

| Vehicle | What it proves | Result |
|---|---|---|
| `kepler_schema_live_integration` (integration tree, labeled `schema-live`, 2.07 s) | Real migration runner against `kepler1007` (hard guards: refuses any other DB name; `SELECT DATABASE()` re-check), schema constraints, persistence round-trips, clock init/advance/reload, concurrency interleave — all fixtures `K1007-TEST`-prefixed and deleted by the test's own cleanup; destructive cases stay in the fake-connection harness | PASS |
| `kepler_live_db_acceptance` (`kepler1007-db-connect`, integration tree) | Real TLS connection to the owner-authorized development DB; read-only (`SELECT DATABASE()` + TLS-cipher status only) | PASS (`database=kepler1007`) |
| Rebuild script stage `migrate` (both Phase 4 rebuilds) | Real runner applies V001–V009 to an EMPTY `kepler1007`; all 9 checksums match the pinned values | exit 0 (logs `evidence/rebuild-run-1.log`, `evidence/rebuild-run-2.log`) |
| Rebuild script stages `apply` / `replay-apply` / `moon-apply` (both rebuilds) | Real gated transactional writes: orbit apply, K1007-012 activation replay, moon population apply | exit 0; committed batches; golden counts verified |

Post-integration-run DB state re-verified read-only (fixture cleanup proof):
828 orbits, 933 bodies, 617 moon entries, 7679 catalog observations,
9 migrations, **0** `K1007-TEST%` systems, 0 `simulation_clock` rows
(no seeded clock row exists in any migration; the test removes its own
singleton — 0 is the correct baseline).

## 3. Server load and long-time propagation

- **Server load (real DB startup)**:
  `timeout --kill-after=5s 60s build/release/src/kepler1007-server --set database.host=… --set database.port=… --set database.name=kepler1007 --set database.user=… --set database.ca_file=… --set simulation.bounded_ticks=5`
  → exit **0**; `universe loaded (systems=101, bodies=933, stars=101,
  planets=215, orbits=828, tick_rate_hz=20, bounded_ticks=5)`; Kepler-1007
  and Kepler-1007 b accessible; `startup complete`; final stats
  `ticks=5, simulated_time_ms=250, step_ms=50, skipped_ticks=0`.
  This exercises the dedicated-server active-orbit load path over the full
  moon population, including the 43 zero-moon planets and the orbitless
  (deferred) parent planets — REQ-013-006 startup tolerance confirmed on
  real data. Log retained: `evidence/k13-server-load.log`
  sha256 `8480be4cafd01db405ec600bcd7da5c4618a14116384470cd8a2aa3d6b63428b`.
- **Long-time propagation**: uptime case `t = 64 282 980 000 000 µs`
  (730 d + 14 d + 23 min) — permanent HIER/PROP sections (418/418 checks,
  all three trees) plus the offline 828-orbit tool at that exact timestamp
  on both rebuilds (bit-identical outputs, `evidence/rebuild-comparison.md`
  §4/§5; retained `evidence/k13-rb1-positions-uptime.tsv`).
  High-eccentricity bound checks (e=0.9 fixture: exact periapsis/apoapsis,
  radius bands) are permanent HIER checks.

## 4. Preservation of the 211 planetary orbits and NASA inputs

Confirmed by the rebuild script's own hard checks, executed identically in
both Phase 4 rebuilds (stage `verify-activated` and stage `verify-moons`):

- 211 planet orbits present; **planet_orbits_bitmatch = 0**: every planet
  orbit bit-matches its applied orbit solution across all element columns
  (semi-major axis, eccentricity, inclination, Ω, ω, M₀, epoch, μ, μ-source)
  — no implicit change by the moon write surface.
- Deferred candidates (`BEBOP-4 AB b`, `2MASS J01033563-5515561 AB b`)
  still orbitless (`deferred_candidates_orbits = 0`).
- NASA/source tables unchanged after all write surfaces ran:
  `catalog_observations = 7679`, `orbit_element_provenance = 1704`,
  `orbit_scientific_warnings = 22` (stage-9 immutability loop also re-run).
- Inputs stage (both runs): retained artifact
  `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` hash
  verified; snapshot `build/catalog-cache/pscomppars-k1007-004.csv`
  (15 296 268 bytes) sha256 verified; **9 migration files V001–V009, all
  checksums match pins**; K1007-012 decision artifact and review manifest
  sha256 verified.
- V001–V003 (tracked in HEAD) show no modification in `git status`; V004–V008
  are pre-existing untracked files of earlier assignments, untouched by
  K1007-013 and checksum-verified identical by both rebuild runs; V009 is
  the only new migration (additive).

## 5. Git scope / hygiene audit

- `git diff --check` → exit **0** (no whitespace errors).
- Staged changes: **none** (`git diff --cached` empty). Nothing committed:
  HEAD remains `616b770` ("K1007-005: Implement dedicated server and
  simulation foundation"). No staging/commit performed (owner policy).
- Tracked modifications (cumulative uncommitted state of K1007-006…013 on
  top of HEAD; K1007-013 touched only the K1007-013-marked files below):
  `AGENTS.md`, `src/CMakeLists.txt`, `src/catalog/importer.hpp`,
  `src/catalog/sdk_connection.cpp`, `src/server/server_application.cpp`,
  `src/server/universe_loader.{cpp,hpp}`, `src/sim/universe.hpp`,
  `tests/CMakeLists.txt`, `tests/test_orbit_rules.cpp`,
  `tests/test_schema_live.cpp`, `tests/test_server_core.cpp`.
  K1007-013-attributable code changes: `src/moons/` (new),
  `src/sim/hierarchical_positions.{hpp,cpp}` (new),
  `src/sim/kepler_propagation.{hpp,cpp}` (Phase 3 `hierarchical_position`),
  `src/verification/orbit_positions_tool.cpp` (Phase 3 `--hierarchical`),
  `tests/test_moons.cpp`, `tests/test_moon_apply.cpp`,
  `tests/test_server_orbits.cpp` (HIER/PROP sections),
  `tests/rebuild-dev-db.sh` (Phase 4 moon stages), both `CMakeLists.txt`
  (new targets), `migrations/V009__moon_population.sql` (new).
- Untracked scope: new-assignment directories (`assignments/K1007-006/` …
  `K1007-013/`), earlier-assignment source/test additions, and the K1007-013
  files listed above. Build outputs live only under `build/` (git-ignored);
  no generated artifacts appear in the untracked list.
- Credential-leak audit: recursive scan of every K1007-013 assignment file,
  every changed/untracked file and all retained logs for the literal DB
  password value and for `KEPLER_DB_PASSWORD=` dereference patterns →
  **clean** (0 hits). Credentials are sourced from `.local/database.env` at
  run time only; tool/server contracts read the password from an environment
  variable name and never print it.
- `sessions/` and `.local/` untouched (owner-managed / secret).

## 6. Failures and fixes encountered during verification

- Phase 4 (pre-this-stage): the extended rebuild script initially inherited
  two stale V009 inventory spots (`schema_migrations:8` hard check and the
  "8 rows, versions 1-8" message) that would have failed against the current
  9-migration state; fixed before the rebuild runs (documented in
  `evidence/rebuild-comparison.md` §1). No other verification failures in
  Phase 5: all builds, all three CTest matrices, the server-load run and the
  audit checks passed on first execution after that fix.
- Phase 2 defects (uint64 seed bind D07, per-system designation numbering
  D08) were found earlier and carry permanent regression tests; they are not
  re-encountered here.

## 7. Numbers carried into the final report (read-only queries)

- Planets considered as moon candidates: **215** (all planets in the
  catalog, incl. the 4 without active orbits).
- Decisions: `moons_generated = 144`, `zero_moons = 43`, `skipped = 28`
  (skip reasons: `no_stable_slot = 24`, `parent_not_activated = 4`).
- Moons generated and activated (committed): **617**; per-planet moon count
  range **1–13** (policy ceiling 20 never exceeded).
- Systems: 101 total; **88 systems have ≥1 moon**, 13 have none.
  Per-system distribution (moons per system → systems): 1 → 4; 2 → 6;
  3–4 → 18; 5–9 → 42; 10–20 → 18 (per-system max 21 when summed across a
  system's planets; e.g. 47 UMa 21, HD 191939 21,
  2MASS J19383260+4603591 20, HD 181433 19, BD+20 2457 14). Mean 7.01.
- Warnings (1959 total): `density_assumed` info ×617,
  `inclination_plane_assumed` info ×617, `synthetic_phase` info ×617,
  `parent_radius_assumed` warn ×73, `large_satellite_exception` warn ×35
  (severity mapping per decision D05).
- Reproducibility: two independent clean rebuilds, seven canonical
  artifacts bit-identical (`evidence/rebuild-comparison.md`).