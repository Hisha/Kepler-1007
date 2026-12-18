# K1007-010 — Database acceptance plan (NOT EXECUTED)

**STATUS: NOT EXECUTED. This plan is authored, not run.** Per assignment
§0B, no SQL was executed and no MariaDB database was accessed or modified by
K1007-010 (including the disposable/development database). Every step below
requires a SEPARATE, EXPLICIT owner authorization before any part of it is
executed. Nothing in this plan may be treated as passing evidence.

Scope: verify, against a real MariaDB instance, the V004–V008 schema and
the gated apply engine as implemented in `src/persistence/`
(`persistence-implementation-contract.md`). Offline verification already
complete is in `evidence/verification.md`; this plan adds only the
real-database layer. Case IDs reference
`assignments/K1007-009/verification-plan.md`.

## 0. Authorization list (all required before ANY step)

1. Owner approval to create/use the disposable acceptance database (§1).
2. Owner approval for the migration execution commands (§4).
3. Owner approval for the apply-engine runs (§6–§9), including the exact
   batch identity to be approved (`--approved-batch`) and the environment
   in which it is supplied.
4. Confirmation of the credentials scope (§2) and backup (§3).
5. Approval of the teardown procedure (§11).

## 1. Database naming and isolation

- Use a DEDICATED disposable database, distinct from any data-bearing
  database. The configured development database name is `kepler1007`
  (`db::kDevelopmentDatabaseName`); the acceptance run must either use that
  name on a disposable SERVER INSTANCE or a dedicated acceptance database
  name supplied by the owner — the tool verifies the connected database name
  and refuses anything else.
- Isolation rules:
  - No other project database may share the instance during the run.
  - The run must not touch `build/integration`, `build/live-db`, or
    `build/test-db` trees except to build the gated test binary deliberately
    configured with `-DKEPLER_ENABLE_LIVE_DB_TESTS=ON` /
    `-DKEPLER_ENABLE_SCHEMA_TESTS=ON` (never the routine trees).
  - The NASA snapshot artifact is read-only input; no new NASA download.
- Precondition check: `SELECT @@version, @@hostname;` recorded in the
  evidence log; confirm it is the intended disposable instance.

## 2. Credentials scope

- Supplied exclusively via `KEPLER_DB_HOST`, `KEPLER_DB_PORT`, `KEPLER_DB_NAME`,
  `KEPLER_DB_USER`, `KEPLER_DB_PASSWORD`, `KEPLER_DB_CA_FILE` (never in
  files, command lines that get logged, or reports; values never printed).
- The account must be DML-only for the apply phase (no DDL privilege) —
  migrations run under a SEPARATE, owner-provided privileged account, and
  the DML account is used for everything after §4 succeeds. This mirrors the
  production separation and proves the engine never needs DDL.
- The CA file path is supplied via env; certificate validation is enabled
  (no `--ssl-verify=false` style shortcuts).

## 3. Backup / restore checkpoint

- Before any step: take a logical backup of the target database
  (`mariadb-dump` of the pre-existing V001–V003 state) and record its
  sha256 + size in the evidence log. On any failed phase, restore or drop
  the database per §11 rather than patching forward.
- Record `SHOW CREATE TABLE` for every pre-existing table (V001–V003
  objects) BEFORE and AFTER the whole run; the two captures must be
  byte-identical (originals-protection proof, §10).

## 4. Migration execution (V004–V008) — T-13

Prerequisite: empty database with only the migration runner's own bootstrap.

```
# Privileged (migration) account, disposable target:
KEPLER_DB_* (privileged) build/debug/src/kepler1007-schema-migrate migrations
```

Expected (record all):

1. First run applies V001→V008 in order, exit 0; `schema_migrations` has
   8 rows with the checksums pinned in `tests/test_orbit_rules.cpp`
   (V004 `ca63e515…`, V005 `8960b82c…`, V006 `0a8f4b7b…`, V007 `3a63e283…`,
   V008 `3c2f86a6…`).
2. Second run is idempotent: all versions checksum-skip, exit 0, no DDL
   re-executed (T-13).
3. Negative (T-13): tamper a COPY of a migration file (e.g. flip one byte)
   in a scratch copy of the tree → runner hard-fails with version +
   statement index, reports no skips, transaction state clean. (Run against
   a scratch database, then restore per §3.)
4. Introspection after apply (record full output):
   `information_schema.columns` for `orbit_solutions`,
   `orbit_element_provenance`, `orbit_scientific_warnings`,
   `catalog_eligibility`, `orbit_apply_batches`, `orbit_apply_entries`
   (names/types/nullability); `information_schema.table_constraints` and
   `check_constraints` for the `ck_*` families; foreign keys and their
   referenced columns; unique keys; ENUM definitions (confirm
   `reference_frame` includes `'n/a'` — M1 — and `mu_source` matches the
   V003 vocabulary — M2/T-11).

## 5. Engine prerequisites in the target database

Before any apply run, the target must contain the K1007-004 import state
(the same state the production importer would have created):

- `catalog_sources` row: `source_key='nasa-nexsci-pscomppars'`,
  `catalog_version='20261214T211546Z'` (the pinned snapshot identity).
  The engine resolves this row and FAILS CLOSED if absent — verify both
  branches (present → proceeds; absent → `Failed`, zero state).
- `catalog_observations` / system/observation rows for the 101 selected
  systems, as the K1007-004 importer would have written them (or, for a
  minimal acceptance run, the owner may supply the importer run; either way
  record how the state was created).

## 6. Preview (offline) — re-verify on the acceptance host

```
build/<cfg>/src/kepler1007-orbit-apply \
  --snapshot <pinned csv> \
  --metadata assignments/K1007-004/evidence/pscomppars-k1007-004.meta
```

Expected (must match `evidence/verification.md` §4 exactly):

- 213 solutions / 1,704 provenance / 22 warnings / 101 eligibility
  (99+2) — T-26 golden counts;
- `manifest_hash ef2c9f63…0d3bf`,
  `batch_hash bbf4fdda…9e4a`;
- NO database connection on this path (verify: no new connections in the
  server status log during the preview).

## 7. Gated apply — happy path (E3)

```
build/<cfg>/src/kepler1007-orbit-apply \
  --snapshot <pinned csv> --metadata <meta> \
  --apply --approved-batch bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c9e4a
```

Expected: exit 0, status `Committed`; row counts exactly matching §6
(T-26); batch row state `committed`; all solution rows lifecycle `draft`;
ledger entries = 213 + 1704 + 22 + 101 = 2,040; `generation_runs` has one
row with the parameters JSON pins; `catalog_sources`/`catalog_observations`
untouched (statement-level: the tool prints every statement shape it allows
via the engine audit; cross-check with the general log or
`performance_schema.events_statements_summary_by_digest` if enabled).

Negative gates (all BEFORE any connection use):

- `--apply` without `--approved-batch` → exit 6, refusal message, zero
  connections (already proven offline; re-prove on the acceptance host).
- `--approved-batch` with a wrong hash → engine refuses/conflicts with zero
  writes (T-17 tool-logic half).

## 8. Idempotent re-apply — T-22, T-07

Re-run the exact §7 command. Expected: exit 0, status `Committed`,
`written = 0`, `skipped = 2040`, zero new rows in every table, zero status
changes; solution `canonical_hash` values byte-identical (T-07 store-side).

## 9. Fault injection and rollback — T-20 (disposable instance ONLY)

On the disposable database, with the owner's approval, inject failures at
write boundaries by revoking/withholding privileges or killing the
connection mid-transaction (preferred: use the DML account and revoke one
INSERT privilege per run, or `KILL` the connection after observing the
first INSERT):

- Failure after batch insert, before/during solution inserts ⇒ ROLLBACK:
  zero solution/provenance/warning/eligibility rows, zero ledger entries,
  batch row absent or restored; second run classifies every target
  write/skip correctly.
- Commit-failure injection ⇒ never reported `Committed`; zero state.
- Concurrency (T-21, if the instance allows two clients): two apply
  processes with the same batch ⇒ serialized, one commits, the other skips
  or conflicts per §5 of the contract; no partial hierarchy.

## 10. Originals protection — T-23, T-25

- Before/after ANY apply run: `catalog_observations` and `catalog_sources`
  row counts + checksums (e.g. `CHECKSUM TABLE` or a sha256 over an ordered
  dump) identical.
- Re-run against a solution row manually moved to lifecycle `reviewed` ⇒
  conflict report, locked row byte-identical afterwards, new draft created
  per contract §5 (T-25).
- `orbits` table: row count and content unchanged by every apply run in
  this plan (the engine has no `orbits` write path; statement audit proves
  it).

## 11. Teardown

- Drop the acceptance database (or restore the §3 backup), drop the
  temporary accounts, remove scratch files; record the teardown commands
  and their exit statuses. No artifact of the run may remain in any
  data-bearing database.

## 12. Expected evidence to collect

1. Command log with exact commands, exit codes, timestamps.
2. `schema_migrations` dump (8 rows + checksums).
3. `information_schema` captures (§4.4).
4. Row-count/checksum captures before/after each phase.
5. Tool stdout/stderr for every run (preview, apply, negative gates) —
   with the guarantee that no credential values appear.
6. General-log/digest extracts proving statement shapes (no UPDATE/DELETE
   on protected tables; sole UPDATE = batch state).
7. Teardown record.

## 13. Thread-bound note

HishaFramework connections are thread-bound; the apply tool uses one
connection on the main thread for the whole transaction (the engine never
opens/closes connections and never crosses threads). The acceptance run
must not introduce parallel statement execution against one connection.

## 14. Follow-ups required BEFORE/DURING the acceptance run

- **`tests/test_schema_live.cpp` P1 count**: the gated live test still
  asserts "exactly three versions" (lines ~469/476: `total == 3`,
  `history.size() == 3`). After V004–V008 this is stale. The acceptance
  run that enables `-DKEPLER_ENABLE_SCHEMA_TESTS=ON` MUST first update
  those assertions to 8 versions (additive change; no assertion removed).
  This was deliberately NOT changed in K1007-010 because the file is only
  compiled in the owner-gated schema-live configuration.
- The K1007-009 verification-plan rows for E3/E4 (T-09, T-11, T-13…T-28
  as mapped above) remain NOT RUN until this plan is executed and its
  evidence collected.
