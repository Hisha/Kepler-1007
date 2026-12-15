# K1007-005 — Dedicated Server Foundation

## 1. Authorization and objective

Implement, test, and verify a **C++20** dedicated-server foundation for
Kepler-1007: a `kepler1007-server` executable that loads and validates typed
configuration, initializes HishaFramework, connects to the owner-authorized
MariaDB development database through the installed SDK, validates the applied
schema and catalog-initialization state, loads a read-only in-memory universe,
runs a deterministic fixed-step simulation runtime, and shuts down cleanly on
request or supported process signals.

**Authorized:** inspect repository/docs/SDK and current development schema;
read-only queries against `kepler1007`; implement code/tests/docs inside
`src/`, `tests/`, and `assignments/K1007-005/`; run deterministic default
tests and opt-in live read-only acceptance. **Not authorized:** modify
HishaFramework, V001–V003 migrations, or catalog records; catalog
synchronization/re-import; orbital mechanics or physics; gameplay logic;
multiplayer networking; procedural generation; Docker; new third-party
dependencies; starting K1007-006; staging or committing changes.

The checked-in source, schema, and previous assignment decisions are
authoritative for existing contracts. Do not invent SDK interfaces or use
private headers. If a requirement cannot be met with the installed SDK and
existing schema, document the exact incompatibility and stop that portion for
owner review; do not silently weaken requirements.

## 2. Requirement register (stable IDs)

Tracked with statuses PENDING / IMPLEMENTED / VERIFIED / FAILED / BLOCKED /
OWNER-WAIVED in `assignment-progress.md`. Nothing is VERIFIED without
executed evidence in `evidence/`.

### Preflight (Phase 0)

- **R-005-00a** Branch/HEAD verified; K1007-004 committed; working tree clean
  at start (or pre-existing changes documented and preserved).
- **R-005-00b** Installed SDK version/location verified
  (`~/.local/hisha-sdk/0.2.1-mariadb`); required components
  (Core, RuntimeConfig/Runtime, DatabaseHost, MariaDB) confirmed in the
  installed package; public headers and relevant recipes/examples read.
- **R-005-00c** Live `kepler1007` database verified read-only: name is
  exactly `kepler1007`; 13 tables present; migration history V001–V003;
  catalog-initialization state (system/star/planet/body/provenance/
  observation counts; seeds) recorded. No credential values printed.
- **R-005-00d** Baseline Debug and Release builds and full default CTest run
  with recorded commands, exit codes, and results.

### Server lifecycle and configuration (Phase 2)

- **R-005-01** `kepler1007-server` executable exists, built from `src/` with
  project conventions (C++20, no compiler extensions, no hardcoded
  machine-specific paths).
- **R-005-02** Typed configuration (SDK `RuntimeConfig` schema/loader) covers
  at minimum: database endpoint identity (name), tick rate, bounded-run tick
  count; defaults documented; invalid values rejected with actionable
  diagnostics naming keys, never secret values.
- **R-005-03** Database credentials come exclusively from the established
  `KEPLER_DB_*` environment contract (`src/db/db_config.hpp`) via the SDK
  `ICredentialSource`/`SecretValue` path; no credentials in config files,
  command line, logs, or committed files.
- **R-005-04** Startup sequence: load/validate config → initialize
  framework → connect database → validate migrations applied and checksums →
  verify catalog initialized → load universe → initialize simulation runtime
  → running state. Failures at any startup step produce a non-zero exit code
  and an actionable message; partial initialization is cleaned up.
- **R-005-05** No automatic migrations, no importer invocation, and no schema
  modification during normal server operation.
- **R-005-06** Signal handling: SIGINT/SIGTERM request cooperative stop; no
  complex or non-async-signal-safe work in signal handlers; supported process
  signals are managed by the SDK Runtime where available, otherwise a minimal
  documented mechanism.

### Database validation and universe loading (Phases 3–4)

- **R-005-07** Read-only universe loader loads systems, host stars, and
  confirmed planets with stable identifiers, relationships, and physical
  properties from the K1007-003 schema (authoritative contract).
- **R-005-08** Unknown/missing values are represented faithfully (no
  fabricated data; NULL is not zero); invalid required relationships are
  rejected with actionable errors.
- **R-005-09** Loader does not assume exactly 101 systems; actual counts are
  reported. `Kepler-1007` (system) and `Kepler-1007 b` (planet) must be
  accessible by identity after load.
- **R-005-10** No database mutation during normal server operation
  (read-only queries only; verified by before/after state).

### Simulation runtime (Phase 5)

- **R-005-11** Deterministic fixed-step simulation runtime; default 20 ticks/s
  (50 ms step) with configurable tick rate; invalid tick rate rejected.
- **R-005-12** Distinct wall-clock time, simulated elapsed time, and tick
  count are tracked and reported separately.
- **R-005-13** Clock is injectable for deterministic tests; no real-time
  sleeps are required for deterministic correctness.
- **R-005-14** Lifecycle: initialize → start → tick → stop → shutdown;
  bounded execution mode (run N ticks then exit) exists for acceptance and
  tests.
- **R-005-15** Interfaces permit future orbital mechanics, pausing, and time
  acceleration without implementing them; no speculative physics engine, ECS,
  or gameplay systems.
- **R-005-16** No ticks are processed after shutdown; no busy-loop spinning
  (bounded waits, cooperative stop).

### Permanent tests (Phase 6)

- **R-005-17** Deterministic default-suite tests (no DB, no network) cover:
  server lifecycle states, universe loading against fixtures/fakes,
  simulation determinism (tick counting, fixed timestep, elapsed time,
  configurable rate, start/stop, bounded execution, no ticks after shutdown).
- **R-005-18** Negative tests: missing/invalid configuration, invalid tick
  rate, DB connection failure path (configuration-level, deterministic).
- **R-005-19** All new CTest entries carry explicit timeouts; default suite
  remains database-free and network-free; existing tests keep passing.

### Live acceptance (Phase 7)

- **R-005-20** Against live `kepler1007` (read-only): connection succeeds via
  SDK, migrations verified applied, catalog verified initialized, all systems
  load, `Kepler-1007` + `Kepler-1007 b` present, simulation starts, bounded
  ticks execute, clean stop, and database state is unchanged before/after.
  No reset, delete, or re-import.
- **R-005-21** Negative startup checks against controlled environments:
  missing config, invalid config, wrong database name refusal, DB
  connection failure, missing schema/catalog detection — each exits non-zero
  with actionable diagnostics.

### Final verification and hygiene (Phase 8)

- **R-005-22** Debug and Release builds; full default CTest; opt-in live
  tests; secret scans of changed files; `git diff --check` clean; nothing
  staged or committed; worktree status recorded.
- **R-005-23** `final-report.md` records branch/HEAD, SDK version/components,
  architecture, changed files, DB validation, actual universe counts,
  simulation results, Debug/Release results, live results, shutdown
  verification, limitations, worktree status, and requirement coverage.

## 3. Phases and approval boundaries

- **Phase 0 — Preflight:** R-005-00a..d. Stop and report if K1007-004 is
  uncommitted, the tree contains unexpected changes, or baseline state is
  inconsistent.
- **Phase 1 — Architecture:** component decomposition (server lifecycle,
  configuration, DB access/validation, universe loading, in-memory universe,
  simulation clock, simulation runtime, shutdown management) mapped to
  installed SDK components. Document in `architecture.md`. Stop for owner
  approval only if SDK changes, migrations, or protected components would be
  required; otherwise proceed.
- **Phase 2 — Server skeleton and configuration:** R-005-01..06.
- **Phase 3 — Universe loading:** R-005-07..10.
- **Phase 4 — Simulation runtime:** R-005-11..16.
- **Phase 5 — Lifecycle/failure verification:** R-005-18, R-005-21.
- **Phase 6 — Permanent tests:** R-005-17, R-005-19.
- **Phase 7 — Live acceptance:** R-005-20.
- **Phase 8 — Final verification and report:** R-005-22, R-005-23. Stop for
  owner review; do not start K1007-006.

## 4. Verification conventions

- Builds: dedicated Git-ignored directories under `build/`; SDK prefix and
  MariaDB Connector/C prefix supplied externally at configure time.
- Direct test executions use `timeout --kill-after=5s 60s` (longer only with
  justification); every CTest entry has an explicit TIMEOUT.
- Timed-out tests are treated as failures; no orphaned processes remain.
- Evidence (commands, exit codes, outputs) is stored under `evidence/`;
  credential values are never recorded.

## 5. Completion criteria

All requirements VERIFIED with executed evidence, or an exact statement of
BLOCKED/FAILED requirements with supporting evidence. When all pass:
"**K1007-005 READY FOR OWNER ACCEPTANCE**". Otherwise the report names the
precise blockers. The assignment then stops for owner review.
