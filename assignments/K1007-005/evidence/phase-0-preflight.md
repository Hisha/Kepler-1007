# K1007-005 Phase 0 — Preflight evidence

Executed 2026-12-14 on the development machine. All commands run from the
repository root `/home/smithkt/git/Kepler-1007`.

## R-005-00a — Git baseline

```
$ git status --porcelain
(empty)
$ git log --oneline -1
211e4ff K1007-004: Implement NASA catalog initialization and offline snapshot
$ git branch --show-current
master
```

Result: K1007-004 is committed; working tree clean at assignment start.
PASS.

## R-005-00b — Installed SDK

- Location: `~/.local/hisha-sdk/0.2.1-mariadb` (SDK_VARIANT.md: version
  0.2.1, MariaDB-enabled variant).
- `lib/cmake/HishaFramework/HishaFrameworkConfig.cmake` known components:
  `Core Logging LoggingModule NetworkingBuffers Networking NetworkingModule
  RuntimeConfig Runtime Database DatabasePool DatabaseHost MariaDB`.
  Target file groups confirm `HishaFramework::Runtime`,
  `HishaFramework::RuntimeConfig`, `HishaFramework::DatabaseHost`,
  `HishaFramework::MariaDB`, and closure targets exist.
- Headers read (public only): `framework/Host.hpp`,
  `hisha/runtime/Runtime.hpp` (StandaloneRuntime, IStandaloneApplication,
  StopToken/RuntimeControl, StopCause SigInt/SigTerm,
  `process_exit_status`), `hisha/runtime/config/Configuration.hpp`
  (Schema/FieldSpec/load_and_validate), `hisha/database/host/DatabaseModule.hpp`
  (DatabaseModuleConfig with ConnectionOptions + ICredentialSource).
- Recipes/examples read: `recipes/README.md`,
  `recipes/runtime/standalone-runtime.md`,
  `recipes/configuration/typed-configuration.md`; installed examples
  `persistent-server` and `config-runtime-basic` (structure, config file
  layout, module registration, database module usage).
- Result: Runtime + RuntimeConfig components satisfy lifecycle/config needs;
  DatabaseHost + MariaDB satisfy DB access; no SDK changes required. PASS.

## R-005-00c — Live database state (read-only)

Credentials sourced from `.local/database.env` into the environment only;
no values printed. Commands (tab-separated output summarized):

```
SELECT DATABASE(), VERSION();            -> kepler1007, 11.8.6-MariaDB
SHOW TABLES;                             -> 13 tables (see below)
SELECT version, name FROM schema_migrations ORDER BY version;
  1 foundation
  2 bodies_and_orbits_core
  3 provenance_and_clock
```

Tables: asteroid_field_properties, body_provenance, body_types,
catalog_observations, catalog_sources, celestial_bodies, game_constants,
generation_runs, orbits, schema_migrations, simulation_clock,
system_catalog_ids, systems.

Counts (catalog initialized, per K1007-004 final dataset):

| table            | count |
|------------------|-------|
| systems          | 101   |
| system_catalog_ids | 101 |
| celestial_bodies | 316   |
| — stars          | 101   |
| — planets        | 215   |
| catalog_sources  | 1     |
| body_provenance  | 316   |
| catalog_observations | 7679 |
| orbits           | 0     |
| game_constants   | 12    |
| body_types       | 5     |
| schema_migrations | 3    |

Kepler-1007 identity: system_id 295 (`Kepler-1007`), star body_id 988
(`Kepler-1007`, mass 1.4515831e30 kg, radius 4.8699e8 m), planet body_id 989
(`Kepler-1007 b`, mass 1.5945774e25 kg, radius 9.17424e6 m). System ids span
295–395; 37 systems have >1 planet; max 7 bodies per system (HD 10180,
HD 191939, HIP 41378, Kepler-11, K2-138).

Note: the preflight `mariadb` invocation initially failed with access denied
because the password flag was omitted; corrected on the next invocation. No
writes were attempted at any point.

Result: database name exactly `kepler1007`; schema V001–V003 applied;
catalog initialized. PASS.

## R-005-00d — Baseline builds and tests

Existing Git-ignored build directories were reused (cache options verified:
`build/debug` Debug + live OFF, `build/release` Release + live OFF).

```
$ cmake --build build/debug -j$(nproc)     # exit 0
$ cmake --build build/release -j$(nproc)   # exit 0
$ timeout --kill-after=5s 120s ctest --test-dir build/debug --output-on-failure
  6/6 passed (kepler_negative_host_failure, kepler_positive_sdk_integration,
  kepler_negative_package_discovery, kepler_negative_database_configuration,
  kepler_validation_orbit_rules, kepler_validation_catalog)   # exit 0
$ timeout --kill-after=5s 120s ctest --test-dir build/release --output-on-failure
  6/6 passed (same set)                                          # exit 0
```

Result: baseline green in both configurations. PASS.

## Toolchain (recorded, unchanged)

- g++ 15.2.0; CMake 4.2.3; MariaDB server 11.8.6; Connector/C 3.4.11
  (prefixes supplied externally at configure time, never hardcoded).
