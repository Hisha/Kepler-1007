# K1007-005 Phase 1 — Server architecture

Status: **proposed; fits the installed SDK and existing schema — no owner
approval gate triggered** (no SDK changes, no migration changes, no protected
component changes).

## 1. Component decomposition

| Concern | Component | Location | SDK dependency |
|---|---|---|---|
| Server lifecycle, signals, exit codes | `StandaloneRuntime` + `IStandaloneApplication` | `src/server/server_main.cpp` | `hisha/runtime/Runtime.hpp` (component `Runtime`) |
| Configuration | typed `Schema` + `load_and_validate` (via Runtime) | `src/server/server_config.hpp/.cpp` | `hisha/runtime/config/Configuration.hpp` |
| DB module wiring + connection | `DatabaseModule` + `MariaDbProvider` + `EnvironmentCredentialSource` | `src/server/server_application.cpp` | `DatabaseHost`, `MariaDB`; repo `src/db/db_config.hpp` |
| DB access (production) | `SdkQuerySource` (narrow read-only adapter over `IConnection`) | `src/server/sdk_query_source.hpp/.cpp` | `hisha/database/Database.hpp` |
| DB access (tests) | `FakeQuerySource` in the test binary | `tests/test_server_core.cpp` | none |
| Schema/catalog validation | `verify_startup_state()` | `src/server/db_startup.hpp/.cpp` | none (pure over `IQuerySource`) |
| Universe loading | `load_universe()` | `src/server/universe_loader.hpp/.cpp` | none (pure over `IQuerySource`) |
| In-memory universe | `Universe` + `SystemInfo`/`BodyInfo` | `src/sim/universe.hpp` | none |
| Simulation clock | `IClock`, `SteadyClock`, `ManualClock` | `src/sim/simulation_clock.hpp` | none |
| Simulation runtime | `FixedStepRuntime`, `ISimulationSystem` | `src/sim/fixed_step_runtime.hpp/.cpp` | none |
| Server module (orchestration) | `KeplerServerModule : IModule` | `src/server/server_application.hpp/.cpp` | `framework/IModule.hpp` |

Pure logic (sim + universe + loader + startup checks) has **no SDK include**;
only the server wiring touches the SDK. This mirrors the repository's
established pattern (`ICatalogConnection`/`SdkCatalogConnection`,
`IMigrationConnection` + fake connections in tests).

## 2. Runtime and lifecycle

`server_main.cpp` parses `--config PATH`, `--set KEY=VALUE`, `--help`
(installed `config-runtime-basic`/`persistent-server` pattern), builds the
schema, and runs one `StandaloneRuntime(RuntimeOptions{
manage_process_signals = true}).run(schema, request, factory)`.

- **Signals (R-005-06):** SIGINT/SIGTERM are handled by the SDK Runtime
  (opt-in, Linux, initial-thread policy owner — recipe
  `runtime/standalone-runtime.md`). No application signal handlers exist; no
  async-signal-safety concerns. A later observed signal escalates to immediate
  mode inside the SDK; the app only observes `StopToken`.
- **Startup (R-005-04):** `register_modules()` builds `DatabaseModuleConfig`
  from validated settings and registers `DatabaseModule` (id `database`,
  provider `database::mariadb::create_factory()`, no pool) plus
  `KeplerServerModule` (id `kepler-server`, dependency `database`). The
  server module performs, in `initialize()`: connect → verify DB identity
  (`SELECT DATABASE()` == configured name) → verify migrations V001–V003 →
  verify catalog initialized → load universe → construct `FixedStepRuntime`.
  Any failure returns a `framework::Status` failure with an actionable
  message → Runtime maps it to exit 3 (startup failure); Host tears down
  registered modules in order (partial-init cleanup is Host-managed).
- **Execution:** `run_once(max_wait)` steps `FixedStepRuntime`:
  - stop token requested → return `Complete` (Runtime performs bounded
    graceful shutdown; exit 0);
  - bounded tick limit reached → print summary, `RuntimeControl::
    request_stop(Graceful)`, return `Complete` (exit 0);
  - otherwise advance due ticks (bounded catch-up, §4) and return
    `Progress`/`Idle`; the wait is bounded by `min(max_wait, next tick
    deadline)` — no busy loop (R-005-16).
- **Shutdown:** module `stop()` stops the runtime; `cleanup()` shuts it down
  and closes the connection; `DatabaseModule::stop()` follows in Host order.
  No ticks are processed after `FixedStepRuntime` leaves `Running`
  (R-005-16).
- **Exit codes (R-005-04):** delegated to `process_exit_status()`:
  0 success/handled stop, 2 invalid configuration (before any resource),
  3 startup failure, 4 execution failure, 5 shutdown failure, 6 internal.

## 3. Configuration (R-005-02/03)

Keys (file `key=value` lines + `--set` overrides + defaults; the Runtime adds
its own step-wait/shutdown-timeout keys):

| key | type | default | constraints |
|---|---|---|---|
| `database.host` | string | `127.0.0.1` | ≤ 255 bytes |
| `database.port` | uint64 | `3306` | 1–65535 |
| `database.name` | string | *(required)* | ≤ 64 bytes; cross-validator: **must equal `kepler1007`** (`kDevelopmentDatabaseName`) |
| `database.user` | string | *(required)* | 1–64 bytes |
| `database.ca_file` | string | *(required)* | 1–4096 bytes |
| `database.credential_environment` | string | `KEPLER_DB_PASSWORD` | 1–64 bytes (variable NAME only) |
| `simulation.tick_rate_hz` | uint64 | `20` | 1–1000 |
| `simulation.bounded_ticks` | uint64 | *(absent = unbounded)* | ≥ 1 when present |

- The password is **never** a config key. It is loaded only from the
  environment variable named by `database.credential_environment` (default
  `KEPLER_DB_PASSWORD`) through the SDK `ICredentialSource`/`SecretValue`
  contract, reusing the repository's `EnvironmentCredentialSource`
  (`src/db/db_config.hpp`). Diagnostics name variables, never values (R-005-03).
- Invalid configuration (bad tick rate, wrong DB name, missing required key)
  is rejected by the loader **before any module registration or I/O** →
  exit 2 (R-005-18).
- `src/server/example-server.conf` documents the keys with non-secret values.

## 4. Simulation runtime (R-005-11..16)

`FixedStepRuntime` (pure C++, injectable `IClock`):

- Step duration = 1 s / tick_rate_hz exactly; simulated time of tick *k* is
  exactly *k* × step (integer nanoseconds; no floating accumulation).
- State machine: `Initialized → Running → Stopped → Shutdown` (+ bounded
  completion). `start()`/`stop()`/`shutdown()` are explicit; ticks only occur
  in `Running`; `Shutdown` permanently refuses ticks.
- `step(now)` executes all due ticks (bounded catch-up per call, default cap
  256; if still behind, the deadline is fast-forwarded to `now` and the skip
  is reported in stats — production drift policy; with `ManualClock` tests
  control time exactly, so behavior is deterministic).
- Stats: `tick_count`, `simulated_time` (exact), last observed wall time from
  the injected clock (distinct, R-005-12), `skipped_ticks` (drift).
- Bounded mode: `set_tick_limit(n)` → `step()` reports `Complete` once
  `tick_count == n`.
- `ISimulationSystem` (empty virtual `on_tick(tick_index, sim_time)`) is the
  future extension point for orbital mechanics/pausing/time acceleration;
  none are registered in this assignment (R-005-15). Pausing maps to
  stop/start; acceleration maps to rate changes — interfaces only.
- Default 20 Hz = 50 ms step; rates outside 1–1000 Hz are rejected at
  configuration and at runtime construction.

## 5. Universe model and loader (R-005-07..10)

`Universe` (pure in-memory snapshot, `src/sim/universe.hpp`):

- `SystemInfo`: system_id, internal_designation, display_name?, is_origin,
  position_quality, position x/y/z (optional, `unknown` ⇒ NULL).
- `BodyInfo`: body_id, system_id, type_key, local_designation?,
  display_name?, mass_kg?/mass_quality, radius_m?/radius_quality.
- Lookups: by system id / internal_designation; bodies by system, by
  display_name. `Kepler-1007` and `Kepler-1007 b` accessibility is verified
  generically (designation/display-name lookup), not by hardcoding ids (R-005-09).
- Counts are reported from the actual load; nothing assumes 101.

`load_universe(IQuerySource&, Universe&, report&)` executes read-only
`SELECT`s (ordered by primary key) over `systems`, `celestial_bodies`,
`body_types` and validates:

- every body's `system_id` references a loaded system (otherwise actionable
  error naming body_id — R-005-08);
- `type_key` exists in `body_types`;
- ids are unique and non-zero; required identity fields
  (`internal_designation`, `type_key`) are present;
- NULL mass/radius/positions are preserved as absent values with their
  quality columns (`unknown`); NULL is never coerced to zero;
- the report carries actual per-table counts.

`verify_startup_state(IQuerySource&, expected_name&, report&)`
(`src/server/db_startup.hpp/.cpp`), read-only:

1. `SELECT DATABASE()` == configured database name (identity re-verified
   inside the connection, importer pattern);
2. `schema_migrations` contains versions 1/2/3 named `foundation`,
   `bodies_and_orbits_core`, `provenance_and_clock` — otherwise actionable
   "run kepler1007-schema-migrate" error (missing schema, R-005-04);
3. catalog initialized: `systems` count > 0, `catalog_sources` count > 0,
   and ≥ 1 star body — otherwise actionable "run kepler1007-catalog import"
   error. (The K1007-004 importer left no marker row and designates no
   origin system: every imported system has `is_origin = 0`; origin
   designation is a future concern and the schema's `origin_unique`
   constraint enforces at most one. The server reports the origin count and
   fails closed only if it exceeds 1 — corrected 2026-12-14 after live
   acceptance showed the initial "exactly one origin" draft requirement
   over-constrained the actual dataset contract.)

`SdkQuerySource` is the only production DB path: prepares statements on the
open `IConnection`, fully consumes each result inside the call, copies cells
to `QueryValue` (binary-collated `Bytes` normalized via the `db_cell.hpp`
pattern), and converts SDK errors to safe text (no credentials). No writes:
the loader issues `SELECT`/`SHOW` statements only; there is no transaction
and no DDL/DML path in the server binary (R-005-05/10).

## 6. Build integration

- Root `CMakeLists.txt`: `find_package(HishaFramework 0.2 CONFIG REQUIRED
  COMPONENTS Core DatabaseHost MariaDB Runtime)` (Runtime verified present
  in the installed package; closure includes RuntimeConfig + Core).
- `src/CMakeLists.txt`: new executable `kepler1007-server` from
  `server/server_main.cpp server/server_config.cpp server/server_application.cpp
  server/sdk_query_source.cpp server/db_startup.cpp server/universe_loader.cpp
  sim/fixed_step_runtime.cpp`, linking `HishaFramework::Runtime`,
  `HishaFramework::DatabaseHost`, `HishaFramework::MariaDB`.
- `tests/CMakeLists.txt`: new always-registered deterministic test
  `kepler_validation_server` (test_server_core.cpp + pure sources +
  `server_config.cpp`; links `HishaFramework::RuntimeConfig` for
  load_and_validate only — no DB, no network, explicit TIMEOUT 60).
- Live acceptance reuses the existing opt-in pattern: the server itself is
  the acceptance vehicle against `kepler1007` with
  `simulation.bounded_ticks`; no new CTest options are introduced (the
  default suite never touches the DB). Negative live checks run the binary
  with deliberately invalid configurations/environments (exit 2/3 before or
  at connect; loopback port 1 for connection refusal).

## 7. Testing strategy (R-005-17..19)

Deterministic default tests (`tests/test_server_core.cpp`):

- **Sim:** 20 Hz default → 50 ms steps; tick counting with `ManualClock`;
  simulated elapsed exactness; distinct wall vs sim time; configurable rate
  (e.g. 10 Hz); invalid rates rejected; start/stop gating; shutdown refuses
  ticks; bounded completion; catch-up + drift policy.
- **Universe:** fixture rows through `FakeQuerySource`: happy path with NULLs;
  Kepler-1007/Kepler-1007 b lookup; orphan body rejected; duplicate id
  rejected; unknown type rejected; missing designation rejected; counts.
- **Startup checks:** identity mismatch; missing migration; uninitialized
  catalog; happy path.
- **Config:** defaults; missing required key; invalid tick rate (0, 1001);
  wrong `database.name`; unknown key; `--set` override provenance.
- **CLI/binary negative checks (ctest, deterministic):** `--help` exit 0;
  invalid `--set` → exit 2; missing config file → exit 2; unset credential
  env → exit 3 (fails at connect, no DB needed); loopback port 1 → exit 3.

Live acceptance (Phase 7, read-only): bounded run (100 ticks ≈ 5 s at 20 Hz)
against `kepler1007`; SIGTERM graceful-stop run; before/after full table-count
comparison proving zero mutation (R-005-10/20).

## 8. Out of scope (restated)

No orbital mechanics, pausing UI, time acceleration implementations, ECS,
gameplay, networking, catalog sync, migrations, importer changes, Docker, new
dependencies, K1007-006 work, or commits.
