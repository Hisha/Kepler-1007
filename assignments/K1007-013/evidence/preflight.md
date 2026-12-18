# K1007-013 — Phase 0 preflight evidence

Date: 2026-12-16. Assignment: `assignments/K1007-013/assignment.md`
(REQ-013-001). All values below were observed directly; commands and actual
results are recorded. Nothing was modified before this document.

## 1. Repository state

- Branch: `master`; HEAD: `616b7709fda144c2c52ceeb2c93fca7deebf8fd2`
  ("K1007-005: Implement dedicated server and simulation foundation").
  All work from K1007-006…K1007-012 is uncommitted by owner policy.
- Staged changes: none (`git diff --cached --name-only` empty).
- Working tree: 10 modified tracked files and 37 untracked paths, all
  pre-existing from earlier assignments (AGENTS.md, src/CMakeLists.txt,
  src/server/*, src/sim/universe.hpp, tests/CMakeLists.txt,
  tests/test_orbit_rules.cpp, tests/test_schema_live.cpp,
  tests/test_server_core.cpp + assignments/K1007-006…K1007-013 trees).
  All preserved; no reset/clean/stage/commit performed.
- Toolchain: CMake 4.2.3, GCC 15.2.0 (Ubuntu 15.2.0-16ubuntu1),
  Ninja 1.13.2, MariaDB client 11.8.6.

## 2. Installed HishaFramework SDK

- `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb` present with
  `lib/cmake/HishaFramework/HishaFrameworkConfig.cmake` and per-component
  targets (Core, DatabaseHost, DatabasePool, MariaDB, Runtime, …), plus
  `FindMariaDBConnectorC.cmake`. Version requested by the project:
  `find_package(HishaFramework 0.2 CONFIG REQUIRED COMPONENTS Core
  DatabaseHost MariaDB Runtime)` (root CMakeLists.txt).
- Builds in this repository resolve the SDK via externally supplied
  `CMAKE_PREFIX_PATH` (build caches record
  `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb`); no SDK path is hardcoded
  in tracked files. MariaDB Connector/C 3.4.11 resolved from the SDK
  dependency closure (`MariaDBConnectorC_INCLUDE_DIR` in build caches).

## 3. Migration tree and pins

- `migrations/` contains exactly V001–V008; DB `schema_migrations` count = 8.
  **V009 is the next free version** for the additive moon migration.
- Recomputed sha256 of every migration file matches the pins recorded in
  `tests/rebuild-dev-db.sh` (MIGRATION_PINS):
  - V001__foundation.sql `1fd74db2…b2af2f` ✓
  - V002__bodies_and_orbits_core.sql `94994b67…2da62` ✓
  - V003__provenance_and_clock.sql `3994a817…aa1340d` ✓
  - V004__orbit_solutions.sql `ca63e515…9caed` ✓
  - V005__orbit_element_provenance.sql `0903efc4…36690` ✓
  - V006__orbit_scientific_warnings.sql `0a8f4b7b…afeb544a` ✓
  - V007__catalog_eligibility.sql `3a63e283…f5d980` ✓
  - V008__orbit_apply_ledger.sql `3c2f86a6…f5fa6` ✓

## 4. Pinned NASA snapshot

- `build/catalog-cache/pscomppars-k1007-004.csv`:
  sha256 `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`,
  bytes 15296268 — matches the rebuild-script pin exactly. The retained
  compressed artifact pin (gz sha256 `6a049dd7…e3ea49e3`) is unchanged.

## 5. Current database state (local `kepler1007` @ 127.0.0.1)

Read-only queries via the `KEPLER_DB_*` environment contract
(`.local/database.env`; credentials never recorded here). Verified counts:

| Table | Count | Note |
|---|---|---|
| celestial_bodies | 316 | 101 stars, 215 planets, 0 moons |
| orbits | 211 | all parents are stars (97 distinct) |
| orbit_solutions | 213 | 211 applied (P1_derived), 2 draft (deferred) |
| catalog_observations | 7679 | NASA source rows (protected) |
| catalog_eligibility | 101 | 99 eligible, 2 excluded (host_mass_unavailable) |
| generation_runs | 1 | universe-populate run |
| orbit_apply_batches / entries | 2 / 2462 | K1007-010 apply state |
| schema_migrations | 8 | V001–V008 applied |
| asteroid_field_properties | 0 | schema placeholder only (out of scope) |

Baseline reconciliation with K1007-012 (verified, not assumed):

- 215 planets = 211 with activated orbits + 4 without:
  - body 26 `2MASS J01033563-5515561 AB b` — draft solution 13, deferred
    (circumbinary);
  - body 150 `BEBOP-4 AB b` — draft solution 76, deferred (circumbinary);
  - body 40 `2MASS J11011926-7732383 b` — host `2MASS J11011926-7732383`
    excluded at eligibility (`host_mass_unavailable`), never drafted;
  - body 46 `KOINTREAU-4 b` — no eligibility row and no solution row
    (host star mass also NULL); never drafted.
- The two deferred circumbinary drafts are the documented K1007-012
  deferrals; they must remain unapplied and moon-less.
- Planet attribute coverage (moon-generation inputs):
  - 215/215 planets have `mass_kg` (non-NULL);
  - 188/215 planets have `radius_m` (27 NULL — moon policy must handle
    missing radius with a documented assumption tier or skip);
  - 99/101 stars have `mass_kg` (NULL: bodies 39, 45 — both hosts of
    excluded/draft-less planets, so every planet WITH an active orbit has a
    mass-known parent);
  - 0 existing moons (`type_key='moon'` count 0) — no collisions possible
    at start; the additive pipeline must still be collision-safe on rerun.
- `game_constants` (seeded V001) provides G = 6.6743e-11, solar/earth/jupiter
  masses, earth radius, AU, moon mass — the pure moon core must receive these
  via injected constants, never hardcode them (K1007-006/007 pattern).

## 6. Schema surfaces relevant to moons (inspected in V001–V008)

- `celestial_bodies`: type_key FK to `body_types` (seed includes `moon`),
  mass/radius with quality enums (`measured|estimated|generated|unknown`),
  UNIQUE (system_id, local_designation), CHECK shapes enforced.
- `orbits` (V003): body_id UNIQUE, parent_body_id FK, element CHECK ranges,
  `mu_source` enum includes `generated`, `orbit_provenance` enum includes
  `generated`, `derived_from_observation_id` nullable. Fits moon orbits
  without modification.
- `body_provenance` (V003): origin enum includes `generated` with required
  (generation_run_id, body_seed) shape and UNIQUE (run, seed). Fits moons.
- `generation_runs` (V001): UNIQUE (generator_key, generator_version, seed),
  JSON `parameters`. Fits a moon-populate run identity.
- `orbit_scientific_warnings` (V006) is bound to `orbit_solutions`
  (FK solution_id NOT NULL) — it does NOT fit generated moons; a moon-specific
  additive warning table is required (documented in the schema contract).
- `catalog_eligibility` is hostname-keyed and catalog-run-scoped; moon
  planet-level skip decisions need their own additive outcome table.

## 7. Existing simulation/loader surface (inspected)

- `src/sim/universe.hpp`: BodyInfo/OrbitInfo/Universe with generic
  hierarchy (`parent_body_id`, per-body orbit attachment); `UniverseCounts`
  tracks systems/bodies/stars/planets/orbits.
- `src/server/universe_loader.cpp`: loads bodies + orbits generically;
  validates parent loaded/same-system/no-self/acyclic; empty and partial
  `orbits` are valid. Moon rows will satisfy this contract unchanged; the
  loader needs only additive reporting (moon count) and hierarchy-position
  support for absolute positions.
- `src/sim/kepler_propagation.{hpp,cpp}`: two-body relative-to-focus
  propagator (K1007-012, K1007-008 §3 operation order). Absolute moon
  positions require composing the parent chain — new additive hierarchy code
  (Phase 3), not a change to the two-body solver.
- `src/verification/orbit_positions_tool.cpp`: offline TSV-driven relative
  position dumper used for K1007-012 rebuild comparison; the dump already
  carries parent_body_id, so absolute hierarchical positions can be added
  additively for the K1007-013 rebuild comparison.
- `src/catalog/importer.hpp` `ICatalogConnection` + `SdkCatalogConnection`:
  the established narrow-connection/fake-testable pattern for the moon
  apply engine (K1007-010/012 precedent).
- Deterministic generation infrastructure to reuse: `generation/config.hpp`
  (versioned config + config_identity sha256), `generation/rng.hpp`
  (splitmix64/FNV-1a subseed derivation, SeededStream), `generation/
  orbital_math.hpp` (Kepler III, mu rules, epoch mapping).

## 8. Baseline test results (actual, this session)

All commands run from the repository root with explicit timeouts.

| Suite | Build dir | Command | Result |
|---|---|---|---|
| Debug build | build/debug | `cmake --build build/debug -j` | exit 0 |
| Debug CTest | build/debug | `timeout --kill-after=5s 900s ctest --output-on-failure` | exit 0 — **15/15 passed**, 42.54 s |
| Release build | build/release | `cmake --build build/release -j` | exit 0 |
| Release CTest | build/release | same pattern | exit 0 — **15/15 passed**, 5.85 s |
| Integration build | build/integration (LIVE_DB=ON, SCHEMA=ON) | `cmake --build build/integration -j` | exit 0 |
| Integration CTest (real MariaDB) | build/integration | same pattern, `KEPLER_DB_*` from `.local/database.env` | exit 0 — **17/17 passed**, 8.02 s (incl. schema-live 2.27 s) |

No pre-existing failures. Logs retained under `/tmp/opencode/`
(`k13-baseline-*.log`) for this session only; durable evidence is this file
and the Phase 4/5 evidence documents.

## 9. Rebuild pipeline (inspected)

`tests/rebuild-dev-db.sh` (K1007-011 contract): fail-closed target identity
(`kepler1007` @ `127.0.0.1` only), input pins (snapshot gz/csv sha256,
migration pins, batch hash `bbf4fdda…`, activation pins
`07d8e14d…`/`46819d6e…`/state-hash `433ba8d3…`/activation batch
`401a041d…`), golden counts (211 orbits, 211 solutions, 2 deferred, 422
ledger entries). K1007-013 extends it with a moon stage + V009 pin +
moon golden counts after the activation stage (Phase 4), preserving every
existing stage and pin.

## 10. Phase 0 conclusion

- Baseline verified: 211 activated planetary orbits, 2 deferred
  circumbinary drafts, 2 never-drafted excluded planets, 0 moons.
- All hashes/pins match; SDK installed and resolvable; baselines green.
- No blockers. Proceeding to Phase 1 (scientific design documents).