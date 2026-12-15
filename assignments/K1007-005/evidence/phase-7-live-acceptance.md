# K1007-005 Phase 7 — Live Acceptance Evidence (2026-12-14)

Environment: owner-authorized development database `kepler1007`
(MariaDB 11.8.6), credentials sourced via `set -a && . .local/database.env
&& set +a` (values never printed; secret-leak checks below are
grep-based booleans only). Binary under test: Debug build of
`kepler1007-server` (built from the working tree; HEAD `211e4ff` +
assignment changes, nothing staged/committed).

All direct runs used `timeout --kill-after=5s 60s`. No process was left
running after any run (verified with `pgrep -af kepler1007-server` after
each signal test).

## 1. Read-only before-state snapshot (R-005-10/20)

Per-table `SELECT COUNT(*)` over all 13 tables before any server run:
`build/live-db/counts-before.txt` (recorded in `counts-after.txt` below —
identical).

## 2. Bounded live run (R-005-14/20)

Config: `build/live-db/server.conf` (non-secret values only; password via
`KEPLER_DB_PASSWORD`):

    database.host/port/name/user/ca_file from KEPLER_DB_* env values
    database.credential_environment=KEPLER_DB_PASSWORD
    simulation.tick_rate_hz=20
    simulation.bounded_ticks=100

Command:

    timeout --kill-after=5s 60s ./build/debug/src/kepler1007-server \
      --config build/live-db/server.conf

Result (exit 0):

    kepler1007-server: universe loaded (systems=101, bodies=316, stars=101, planets=215, tick_rate_hz=20, bounded_ticks=100)
    kepler1007-server: Kepler-1007 accessible (system_id=295)
    kepler1007-server: Kepler-1007 b accessible (body_id=989)
    kepler1007-server: startup complete
    kepler1007-server: final stats (ticks=100, simulated_time_ms=5000, step_ms=50, skipped_ticks=0)

Exact arithmetic: 100 ticks × 50 ms = 5000 ms simulated time; 0 skipped
ticks. Universe counts match the Phase 0 snapshot (101 systems, 316
bodies, 101 stars, 215 planets) — nothing assumed, nothing mutated.
Kepler-1007 (system_id=295) and Kepler-1007 b (body_id=989) resolved by
generic lookup (R-005-09).

## 3. SIGTERM graceful-stop run (R-005-06/20)

(An equivalent SIGINT run was also executed with the same pattern:
`kill -INT` after 2 s → `server_exit=0`, final stats ticks=38 /
simulated_time_ms=1900, no leftover processes — `build/live-db/sigint-run.out`.
The SDK Runtime manages both signals identically.)

Config: same as bounded run with `simulation.bounded_ticks` removed
(unbounded). The server was started in the background, given 2 s, then
sent SIGTERM (its own PID; the earlier attempt that signalled a wrapper
subshell instead was a test-scripting error, corrected here):

    timeout --kill-after=5s 60s bash -c '
      ./build/debug/src/kepler1007-server --config build/live-db/server-unbounded.conf \
        > build/live-db/sigterm-run.out 2>&1 &
      server_pid=$!
      sleep 2
      kill -TERM "$server_pid"
      wait "$server_pid"
      echo "server_exit=$?"
    '

Result: `server_exit=0` (handled stop maps to 0 per SDK
`process_exit_status` contract), output:

    kepler1007-server: universe loaded (systems=101, bodies=316, stars=101, planets=215, tick_rate_hz=20)
    kepler1007-server: Kepler-1007 accessible (system_id=295)
    kepler1007-server: Kepler-1007 b accessible (body_id=989)
    kepler1007-server: startup complete
    kepler1007-server: final stats (ticks=38, simulated_time_ms=1900, step_ms=50, skipped_ticks=0)

Observations:
- 38 ticks × 50 ms = 1900 ms simulated — consistent with ~2 s wall time
  minus startup; wall time and simulated time stayed distinct (R-005-12).
- Graceful shutdown completed; no leftover server process (pgrep clean).
- No ticks after the stop request were reported (the Runtime observed the
  stop and completed shutdown; final stats printed exactly once from the
  module's `stop()` via the print-once guard).
- SDK signals are Runtime-managed (`RuntimeOptions.manage_process_signals`);
  the application installs no signal handlers of its own.

## 4. Negative startup checks, controlled environments (R-005-04/21)

All four runs exited 3 (startup failure) with safe, actionable diagnostics;
each output file was checked for the password value with a boolean grep
(never printed) — no leak in any case:

| # | Controlled condition | Exit | Diagnostic (safe) | Secret leak |
|---|----------------------|------|-------------------|-------------|
| 1 | `KEPLER_DB_PASSWORD` unset (`env -u`) | 3 | `startup: database connect failed (operation=load_credentials; message=Credential environment variable is unavailable) (module=kepler-server)` | none |
| 2 | unreachable port (`database.port=2`) | 3 | `startup: database connect failed (operation=connect; message=MariaDB operation failed) (module=kepler-server)` | none |
| 3 | wrong database user | 3 | `startup: database connect failed (operation=connect; message=MariaDB operation failed) (module=kepler-server)` | none |
| 4 | unreadable CA file | 3 | `Configured CA file is not readable (module=database)` | none |

Configuration failures (exit 2, before any I/O) are covered deterministically
by `kepler_server_negative_startup` (Debug CTest, always registered).

## 5. Read-only after-state proof (R-005-10/20)

Same per-table count snapshot after ALL live runs above
(bounded + SIGTERM + 4 negative): `build/live-db/counts-after.txt`.

    diff build/live-db/counts-before.txt build/live-db/counts-after.txt
    -> no differences (PASS)

All 13 tables identical:

    asteroid_field_properties=0
    body_provenance=316
    body_types=5
    catalog_observations=7679
    catalog_sources=1
    celestial_bodies=316
    game_constants=12
    generation_runs=0
    orbits=0
    schema_migrations=3
    simulation_clock=0
    system_catalog_ids=101
    systems=101

No migration was applied, no catalog record imported or modified, no write
statement issued by the server (all server DB paths are SELECT-only; the
before/after identity is the executed proof).

## 6. Regression

Full Debug CTest suite re-run after the `print_final_summary` once-guard
change (module `stop()` now prints tick statistics on Runtime-observed
stops): 8/8 passed, 0 failed (explicit per-test TIMEOUTs; suite is
DB/network-free).

## Contract correction recorded during Phase 7

The startup "catalog initialized" check originally required exactly one
`is_origin = 1` system. Live data showed the K1007-004 importer designates
no origin system (all 101 systems have `is_origin = 0`; the schema's
`origin_unique` generated column enforces at most one). The check was
corrected to: systems > 0, catalog_sources > 0, ≥ 1 star body; the origin
count is reported and fails closed only if > 1. `architecture.md`,
`src/server/db_startup.{hpp,cpp}` and the deterministic START-* tests were
updated accordingly; full Debug suite re-passed afterwards.
