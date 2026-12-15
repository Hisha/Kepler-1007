# K1007-005 Final Report — Dedicated Server Foundation

Date: 2026-12-14 · Branch: `master` · Baseline HEAD: `211e4ff`
(K1007-004, committed; unchanged — nothing staged or committed by this
assignment).

## 1. Scope and outcome

`kepler1007-server`: a C++20 dedicated server executable built on the
installed HishaFramework 0.2.x SDK. It loads typed configuration, opens one
read-only TLS connection to the `kepler1007` development database, validates
startup state (identity, migrations, catalog), loads the universe into an
in-memory read-only model, and runs a deterministic fixed-step simulation
(default 20 Hz) under the SDK `StandaloneRuntime` lifecycle with
cooperative SIGINT/SIGTERM shutdown.

**All 24 requirement-register entries (R-005-00a..R-005-23) are VERIFIED**
with executed evidence (`assignment-progress.md`, `evidence/`). No approval
gates were triggered; no SDK, migration, or protected component was touched.

## 2. SDK and toolchain

- HishaFramework SDK 0.2.1 (`~/.local/hisha-sdk/0.2.1-mariadb`), discovered
  via external `CMAKE_PREFIX_PATH` (no machine-specific paths in tracked
  files): `find_package(HishaFramework 0.2 CONFIG REQUIRED COMPONENTS Core
  DatabaseHost MariaDB Runtime)`; tests additionally use the
  `HishaFramework::RuntimeConfig` target.
- Components used: `Runtime` (StandaloneRuntime, IStandaloneApplication,
  RuntimeControl/StopToken, process_exit_status), `RuntimeConfig`
  (Schema/load_and_validate/Override), `DatabaseHost` + `MariaDB`
  (DatabaseModule, IConnectionFactory, result cells), `Core` (Status/Host).
- g++ 15.2.0, CMake 4.2.3, MariaDB server 11.8.6, Connector/C 3.4.11.

## 3. Architecture (details: `architecture.md`)

- `src/server/server_config.{hpp,cpp}` — typed config schema
  (`database.host/port/name/user/ca_file/credential_environment`,
  `simulation.tick_rate_hz`, optional `simulation.bounded_ticks`),
  cross-validator pinning `database.name` to `kepler1007`, `--config`/`--set`
  CLI via SDK config loading. Invalid config → exit 2 before any I/O.
  No password key exists in the schema; credentials come only from the
  environment variable named by `database.credential_environment`
  (default `KEPLER_DB_PASSWORD`) via `EnvironmentCredentialSource`.
- `src/server/query_source.hpp` — narrow `IQuerySource` seam:
  `SdkQuerySource` (production, SELECT-only) vs `FakeQuerySource` (tests).
- `src/server/db_startup.{hpp,cpp}` — read-only startup validation:
  `SELECT DATABASE()` identity, V1–V3 migration presence/name consistency,
  catalog-initialized checks (systems > 0, catalog_sources > 0, ≥ 1 star;
  origin count reported, fails closed only if > 1 — see §8), actionable
  errors naming `kepler1007-schema-migrate` / `kepler1007-catalog import`.
- `src/server/universe_loader.{hpp,cpp}` + `src/sim/universe.hpp` —
  read-only universe load (body types, systems, celestial bodies) with
  faithful optional values (NULL stays absent, never coerced), generic
  lookups, rejection of orphan bodies / duplicate designations / unknown
  type keys / empty tables.
- `src/sim/simulation_clock.hpp` — injectable `IClock`
  (`SteadyClock`/`ManualClock`); `src/sim/fixed_step_runtime.{hpp,cpp}` —
  exact integer simulated time, configurable rate (1–1000 Hz, default 20),
  bounded tick mode, drift policy (catch-up capped at 256 ticks/step,
  discarded backlog counted in `skipped_ticks`), lifecycle gating (no ticks
  after stop/shutdown), bounded waits (no busy loops).
- `src/server/server_application.{hpp,cpp}` — `KeplerServerModule`
  (connection ownership; startup pipeline; print-once final summary from
  `run_once` or `stop()`) + `KeplerServerApplication`
  (module registration incl. SDK DatabaseModule; bounded `run_once`
  stepping that observes the StopToken and bounded completion).
- `src/server/server_main.cpp` — CLI, failure printing (safe messages,
  module attribution, no secrets), exit codes via SDK
  `process_exit_status()` (0 ok, 2 config, 3 startup, 4 execution,
  5 shutdown, 6 internal).

## 4. Changed files

Modified: `CMakeLists.txt` (Runtime component), `src/CMakeLists.txt`
(`kepler1007-server` target), `tests/CMakeLists.txt` (two new always-registered
tests with explicit TIMEOUTs).
New: `src/server/` (12 files incl. `example-server.conf`), `src/sim/`
(5 files), `tests/test_server_core.cpp`,
`tests/test_server_negative_startup.cpp`, `assignments/K1007-005/`
(assignment, progress, architecture, evidence/, this report).
Untouched: `migrations/`, `src/db/`, `src/catalog/`, SDK, `sessions/`,
`.local/` (sourced only).

## 5. Verification results (all executed)

| Check | Command | Result |
|-------|---------|--------|
| Debug build | `cmake --build build/debug` | exit 0, no warnings/errors |
| Release build | `cmake --build build/release` | exit 0, no warnings/errors |
| Debug default CTest | `ctest --timeout 120` (explicit per-test TIMEOUTs) | **8/8 passed** (6 baseline + `kepler_validation_server` + `kepler_server_negative_startup`); DB/network-free |
| Release default CTest | same | **8/8 passed** |
| `git diff --check` | — | clean |
| Hygiene | trailing whitespace / final-newline scan of all new files | clean (24 files normalized) |
| Secret scan | grep-based boolean checks over sources, tests, evidence, run outputs | no leakage (password value never printed) |
| Worktree | `git status --porcelain` | only the intended files; nothing staged/committed |

Deterministic coverage (no DB/network/env): SIM-* (step size, exact sim
time, wall/sim separation, 10 Hz, invalid rates, lifecycle gating, bounded
completion, drift accounting, wait bounds), UNI-* (happy path with NULLs,
lookups, orphan/duplicate/unknown-type/empty rejection, SELECT-only
contract), START-* (identity, migration presence/name, catalog state,
origin-count policy), CFG-* (defaults, required keys, ranges,
cross-validator, unknown keys, `--set` precedence + provenance, file
handling, no password key). Negative startup test asserts BOTH exit status
and safe diagnostics for six CLI/config failure paths.

## 6. Live acceptance (owner-authorized `kepler1007`, read-only)

Evidence: `evidence/phase-7-live-acceptance.md`. All runs under
`timeout --kill-after=5s 60s`; credentials sourced from
`.local/database.env`, never printed.

- **Bounded run** (20 Hz, `bounded_ticks=100`): exit 0;
  `ticks=100, simulated_time_ms=5000, step_ms=50, skipped_ticks=0` — exact.
- **Universe counts (actual, not assumed):** systems=101, bodies=316,
  stars=101, planets=215; `Kepler-1007` (system_id=295) and
  `Kepler-1007 b` (body_id=989) resolved by generic lookup.
- **SIGTERM run:** `server_exit=0`, graceful shutdown, final stats
  (ticks=38, simulated_time_ms=1900) consistent with the 2 s window; no
  ticks after the stop; no leftover processes. **SIGINT run:** identical
  behavior (exit 0).
- **Negative startup checks (controlled environments):** credential env
  unset, unreachable port, wrong user, unreadable CA → all exit 3 with safe
  actionable diagnostics, no secret leakage. Missing/invalid config and
  wrong database name → exit 2 deterministically (registered test).
  Missing-schema/catalog detection is covered by the deterministic START-*
  checks (a live destructive test would violate the read-only constraint).
- **Read-only proof:** per-table counts over all 13 tables identical before
  and after every live run (`counts-before.txt` vs `counts-after.txt` and
  `counts-final.txt`; diffs empty). No migration applied, no catalog record
  changed, no write statement issued.

## 7. Shutdown verification (R-005-06/16)

Signals are managed by the SDK Runtime
(`RuntimeOptions.manage_process_signals`); the application installs no
signal handlers. Observed stop path: Runtime requests stop → `run_once`
returns `Complete` (or Runtime completes shutdown directly) → Host tears
down modules in order (`stop()` prints final stats once; `cleanup()` shuts
the sim runtime down permanently and closes the connection). Verified live
for SIGTERM and SIGINT (exit 0, no leftovers) and deterministically
(`SIM-stopped-refuses-ticks`, `SIM-shutdown-refuses-ticks`,
`SIM-shutdown-not-restartable`).

## 8. Decisions and corrections

- **Origin-system contract (corrected during Phase 7):** the initial draft
  required exactly one `is_origin = 1` system. Live data showed the
  K1007-004 importer designates no origin system (all 101 systems have
  `is_origin = 0`; the schema's `origin_unique` generated column enforces at
  most one). The check now requires systems > 0, catalog_sources > 0, ≥ 1
  star; the origin count is reported and fails closed only if > 1. Recorded
  in `architecture.md`, code, tests, and evidence.
- **Opt-in live tests (R-005-22):** the default suites contain no live
  tests. `kepler_live_db_acceptance` and `kepler_schema_live_integration`
  remain opt-in from earlier assignments; the schema integration test was
  NOT re-run here because it writes to the database (INSERT/UPDATE/DELETE)
  and K1007-005 is strictly read-only. This assignment's live verification
  was performed directly against the server binary instead.
- **Test-scripting error corrected:** the first SIGTERM attempt signalled a
  wrapper subshell instead of the server (shell `&` precedence), orphaning
  the process; both processes were cleaned up and the test was re-executed
  correctly (nested `bash -c`, direct PID). Documented in evidence.

## 9. Limitations

- Single read-only connection; no connection pooling (by design for this
  assignment; SDK pool config exists for future work).
- No simulation systems are registered (R-005-15: extension interface only;
  gameplay/physics/ECS are future assignments).
- Drift catch-up is capped at 256 ticks per `step()` call with the discarded
  backlog counted; very large wall-clock jumps therefore advance simulated
  time less than wall time (deterministic, documented policy).
- SIGINT/SIGTERM coalescing semantics are the SDK's (a later observed
  signal escalates to immediate mode); not independently re-verified beyond
  the SDK contract.
- Raw live-run artifacts (configs containing host/port/user, outputs,
  counts) live in the Git-ignored `build/live-db/`; evidence files quote
  only non-secret results.

## 10. Requirement coverage

All entries R-005-00a..R-005-23: **VERIFIED** — see the register in
`assignment-progress.md` (each row cites its evidence file/test).

## 11. Worktree status (end of assignment)

```
 M CMakeLists.txt
 M src/CMakeLists.txt
 M tests/CMakeLists.txt
?? assignments/K1007-005/
?? src/server/
?? src/sim/
?? tests/test_server_core.cpp
?? tests/test_server_negative_startup.cpp
```

Nothing staged, nothing committed. Stopped for owner review; K1007-006 not
started.
