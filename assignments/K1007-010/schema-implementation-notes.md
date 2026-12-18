# K1007-010 — Schema implementation notes (V004–V008)

Status: **AUTHORED, NOT EXECUTED.** No SQL in this assignment was executed
against any database (assignment §0B). These files are grammar-compatible
with `kepler::db::split_sql_statements` / `discover_migration_files`
(verified by the offline `kepler_validation_orbit_rules` suite, which now
discovers and fake-applies all eight migrations and pins every checksum).

## 1. Files authored

| File | Tables | sha256 |
|---|---|---|
| `migrations/V004__orbit_solutions.sql` | orbit_solutions | `ca63e51526ac3f80fdfab457babe2575d44328b7e8766346db9d333d2919caed` |
| `migrations/V005__orbit_element_provenance.sql` | orbit_element_provenance | `8960b82c0460226b578b0bc51408b3c4ae20911f96e4eb3028a2b3c061624cb0` |
| `migrations/V006__orbit_scientific_warnings.sql` | orbit_scientific_warnings | `0a8f4b7bf96e40f0114ed6e71fb5ec05b29fd2b108ac2a3762cbfb33afeb544a` |
| `migrations/V007__catalog_eligibility.sql` | catalog_eligibility | `3a63e28395f7d05839f0c5c84090832cf394f2b9f802158b3ec76d8e39f5d980` |
| `migrations/V008__orbit_apply_ledger.sql` | orbit_apply_batches, orbit_apply_entries | `3c2f86a61b72c757efb9861f740d437be88128506a269ae20698b29e709f5fa6` |

DDL bodies are **byte-for-byte identical** to the owner-approved fenced
blocks in `assignments/K1007-009/migration-proposal.md` §2–§6 (verified by
`diff` against the proposal blocks during authoring; only the file header
comments differ, following the V001–V003 convention and recording the
NOT-EXECUTED status).

## 2. Convention reconciliation (REQ-010-002b)

Checked against V001–V003 and `persistence-contracts.md` §12 (data
dictionary):

- **Naming/grammar**: `V(\d{3})__name.sql`, one statement per `;`, no
  procedural SQL, `--` comments only — matches the runner splitter
  (`migration_runner.cpp` `split_sql_statements` handles `--`, `/* */`,
  quotes, backticks).
- **Identity columns**: all surrogate keys `BIGINT UNSIGNED AUTO_INCREMENT`;
  all human-facing keys `VARCHAR`/`CHAR` with `CHARACTER SET ascii COLLATE
  ascii_bin` — matches V001–V003 (binary-collation incident regression
  guard in `test_orbit_rules.cpp` `test_cell_to_text` stays relevant).
- **Timestamps**: `DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6)`;
  `ON UPDATE` only where V003 precedent exists (`orbit_apply_entries`).
- **Engine/charset**: `ENGINE=InnoDB` on every table (V001–V003 pattern).
- **JSON CHECKs**: `json_valid(...)` on `inputs_json` / `diagnostics_json`
  (proposal-specified; MariaDB 10.4+ supports `json_valid`).
- **FK targets verified present** in V001–V003: `generation_runs(run_id)`,
  `systems(system_id)`, `catalog_sources(source_id)`,
  `catalog_observations(observation_id)`, `celestial_bodies(body_id)`.
- **FK delete rules** follow the proposal exactly: RESTRICT for run/source
  history anchors, CASCADE for dependent draft children
  (provenance/warnings/entries under their solution/batch), SET NULL for
  optional bindings (system, dominant observation, supersedes, applied
  body).
- **Enum vocabularies**: `mu_source` reuses the exact V003 `orbits.mu_source`
  vocabulary (one vocabulary, no parallel enum). `reference_frame` adds
  `'n/a'` (mismatch M1, DTO parity with `ReferenceFrame::NotApplicable`) —
  the only enum extension, explicitly approved in the proposal §3.
- **Range CHECKs**: V004 `ck_sol_*` mirror the V003 `orbits` R6 constraints
  (a>0, 0≤e<1, 0≤i≤180, [0,360) angles, epoch≥0, μ>0), null-tolerant
  because draft elements may be absent per rung.
- **No ALTER of any V001–V003 object; no DROP/DELETE/TRUNCATE; no backfill;
  no V009** (asteroid deferral, assignment §0). The offline
  `test_no_destructive_sql` scan passes for all eight files.

### Documented deviations

**None.** Every table, column, constraint, key and index matches the
approved proposal. The only judgment calls were file header comments
(documentation, not schema).

## 3. Dependency order

V004 depends on generation_runs/systems/catalog_sources/catalog_
observations/celestial_bodies (V001–V003) and self-references for
`supersedes_solution_id` (allowed in MariaDB/InnoDB). V005–V007 depend on
V004 (`orbit_solutions`) and V001–V003. V008 depends on V001
(`generation_runs`) and self-references (entries→batches). Version order
4→5→6→7→8 satisfies every FK; the runner applies in version order.

## 4. Test-impact reconciliation (existing suites)

`tests/test_orbit_rules.cpp` (offline, always-on) hard-coded "exactly three
migration files" against the real `migrations/` directory. Adding V004–V008
is an authorized schema change, so those counts were updated **additively**
(3→8 files, V004–V008 parse-name checks, eight-entry checksum map, re-run
skip count 3→8). No assertion was removed or weakened; the negative paths
(malformed filename, missing directory, tampered checksum, injected
statement failure) are unchanged. Verified: `kepler_validation_orbit_rules`
passes in Debug after the change.

`tests/test_schema_live.cpp` (gated behind `KEPLER_ENABLE_SCHEMA_TESTS`,
requires a live DB — NOT runnable under this assignment) still asserts the
K1007-003-era "exactly three versions" in its P1 block. It was deliberately
**not modified** here because it cannot be executed offline and modifying
it without execution evidence would be unverifiable. The unexecuted
`database-acceptance-plan.md` records the exact follow-up edit required
before/with the owner-authorized disposable-DB acceptance run.

## 5. Not-executed statement (REQ-010-002c)

- No migration was applied anywhere; `schema_migrations` was not touched.
- No MariaDB server, database, connector session, or credential was used
  by this assignment (offline builds run with
  `KEPLER_ENABLE_LIVE_DB_TESTS=OFF`/`KEPLER_ENABLE_SCHEMA_TESTS=OFF`).
- All DB-required verification cases are recorded NOT RUN / BLOCKED in
  `evidence/verification.md` and planned (unexecuted) in
  `database-acceptance-plan.md`.
