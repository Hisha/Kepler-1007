# K1007-011 — Database acceptance evidence

Assignment: `assignments/K1007-011/assignment.md` (owner-approved).
Register: `assignment-progress.md` (R022–R029, R036–R054, R057, R059, R068).

**Target (only):** local development MariaDB `kepler1007` at 127.0.0.1:3306,
account `kepler1007_app@127.0.0.1` (full DDL+DML on `kepler1007.*` only;
no PROCESS privilege). No other database, host, or schema was touched at any
point (re-confirmed at scope audit: `SHOW DATABASES` + git audit, see
`evidence/verification.md`).

**Environment:** MariaDB 11.8.6-MariaDB-5ubuntu0.1 (Ubuntu); HishaFramework
0.2.1-mariadb SDK (`~/.local/hisha-sdk/0.2.1-mariadb`); CMake 4.2.3;
GCC 15.2.0; bash 5.3.9. Credentials sourced from git-ignored
`.local/database.env` via `MYSQL_PWD`; never printed. Every execution below
ran under `timeout --kill-after=…` per the test-safety policy.

**Pinned identities (unchanged throughout):**

| Item | Value |
|---|---|
| manifest_hash | `ef2c9f63f59c81fd929d2156edbf88198ba9b2b54ed52eb570b87e55f210d3bf` |
| approved batch_hash | `bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a` |
| snapshot csv | `build/catalog-cache/pscomppars-k1007-004.csv` sha256 `0ce2537e…a42c` (15,296,268 B) |
| retained gz | `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` sha256 `6a049dd7…` |
| catalog_version | `20261214T211546Z` |

---

## A. Schema & constraint acceptance (REQ-011-003; R022–R029, R052, R053)

Script: `tests/live-db-constraints.sh` (new, retained).
Run: `timeout --kill-after=10s 300s bash tests/live-db-constraints.sh`
→ **exit 0, 33/33 probes passed, 0 failed, 1.6 s**.
Log: `evidence/constraints-run.log`
(sha256 `92ac8cc4197af73c61c75167ef063d58d42ad16d5c947a0d74a5ece714eff6d3`;
byte-identical across two independent invocations).

### A.1 Structural capture (R022)

`information_schema` capture on the rebuilt database:

- **19 tables** present (V001–V008 full schema map, matches
  `rebuild-contract.md`).
- **55 CHECK constraints** present.
- FK inventory with delete rules, including the revised
  `fk_oep_obs … ON DELETE RESTRICT` (K1007-011 V005 fix — see §E.1).
- Unique keys verified present: `orbit_solutions.uq_sol_run_subject`,
  `orbit_apply_batches.uq_batch_hash`,
  `catalog_eligibility.uq_elig_run_hostname`,
  `orbit_apply_entries.uq_entry_batch_target`,
  `orbit_scientific_warnings.uq_warn_solution_code`.
- ENUM definitions captured; `reference_frame` includes `'n/a'`
  (M1 DTO parity check).
- Migration history: 8 rows, checksums match the pinned files (§R014/R021).

### A.2 Negative probes (R023–R028, R052)

Each probe is a real INSERT/UPDATE against the live database inside an
explicit transaction that is always ROLLBACKed (client uses `--force` so the
ROLLBACK executes even after the probe statement fails). All were rejected:

| Reg | Probe | Result |
|---|---|---|
| R023 | invalid FK `orbit_solutions.generation_run_id` | rejected (rc=1) |
| R023 | invalid FK `orbit_element_provenance.solution_id` | rejected (rc=1) |
| R023 | RESTRICT delete of a referenced NASA observation (`fk_oep_obs`) | rejected (rc=1) |
| R024 | invalid `lifecycle_status` enum | rejected |
| R024 | invalid `selected_rung` enum | rejected |
| R024 | invalid `reference_frame` enum | rejected |
| R024 | invalid eligibility `decision` enum | rejected |
| R025 | `ck_sol_a` (sma ≤ 0) | rejected |
| R025 | `ck_sol_e` (eccentricity < 0) | rejected |
| R025 | `ck_sol_mu_shape` (null mu) | rejected |
| R025 | `ck_sol_p3_null` (populated P3 with null) | rejected |
| R025 | `ck_oep_observed` (observed row without source) | rejected |
| R025 | `ck_oep_derived` (derived row without formula) | rejected |
| R026 | duplicate `uq_sol_run_subject` | rejected (1062) |
| R026 | duplicate `uq_batch_hash` | rejected (1062) |
| R026 | duplicate `uq_elig_run_hostname` | rejected (1062) |
| R026 | duplicate `uq_entry_batch_target` | rejected (1062) |
| R026 | duplicate `uq_warn_solution_code` | rejected (1062) |
| R027 | `ck_oep_sky_i` non-inclination sky frame | rejected |
| R028 | `ck_oep_inputs_json` invalid JSON | rejected |
| R028 | `ck_warn_diag_json` invalid JSON | rejected |

Positive control (guards against false negatives): a VALID mutation inside a
transaction is accepted (`ROW_COUNT=1`) and rolled back — proves the probes
fail for the right reasons (constraint rejection, not broken connection or
permissions).

### A.3 Zero-residue proof (R029, R053)

Whole-table row counts **and** content digests were captured before and
after all 33 probes and compared: **byte-identical** (log line
`PASS R029/R053 zero residue`). Actual row counts after every negative were
asserted, not just error messages (R053).

---

## B. Persistence acceptance — non-destructive half (REQ-011-005; R036–R045, R047)

Script: `tests/live-db-persistence.sh` (new, retained).
Run: `timeout --kill-after=10s 300s bash tests/live-db-persistence.sh`
→ **exit 0, 22/22 probes passed, 0 failed, 3.4 s**.
Log: `evidence/persistence-run.log`
(sha256 `708bfdb066f6b698a6c52bffdfa599a43a6957a84ef9ef6fef7a5166e74ee4ea`;
byte-identical across two independent invocations).

All probes exercise the **real** HishaFramework-backed path
(`kepler1007-orbit-apply` over `SdkCatalogConnection` + MariaDB provider —
R036, R047); none is mocked.

| Reg | Probe | Result |
|---|---|---|
| R037a | preview with NO DB env at all | rc=0; prints `preview (NO DATABASE ACCESSED)`; reproduces both pinned hashes |
| R037b | preview with dead DB port (127.0.0.1:33999) | rc=0; no connection attempted |
| R038a | `--apply` without `--approved-batch` | rc=6; `APPLY REFUSED before any database access` |
| R038b | `--apply` with wrong approved batch | rc=6; `apply refused: approved batch identity does not match` |
| R042a | truncated snapshot | rc=3; `snapshot identity mismatch` |
| R042b–d | tampered metadata (`catalog_version` drift) | batch identity drift → gate refusal rc=6 |
| R038/R042 | refused operations | zero writes (batches/entries/solutions unchanged 1/2040/213) |
| R041 | idempotent re-apply of committed batch | rc=0 committed; **written=0, skipped=2040**; byte-identical state |
| R043 | manually altered solution row (`canonical_hash` ffff…, lifecycle `reviewed`) | re-apply **conflict** rc=6 (`recorded canonical_hash=ffff…` vs computed); row **never overwritten**, locked byte-identical; refused apply wrote nothing; golden row then restored byte-identically |
| R044 | write-target audit + counts | engine write targets = {catalog_eligibility, generation_runs, orbit_apply_batches, orbit_apply_entries, orbit_element_provenance, orbit_scientific_warnings, orbit_solutions}; **no protected table**; `orbits` stays 0, `celestial_bodies` stays 316, all solutions stay `draft` |
| R045 | protected source data | `catalog_observations` / `catalog_sources` digests unchanged; final full-state comparison before/after **byte-identical** (zero net state change) |

The conflict message (R043) is the engine's documented semantics: rows are
never overwritten; owner review required. This is the "conflict with
approved/manual rows" case of REQ-011-005.

---

## C. Fault / rollback / concurrency acceptance (REQ-011-006; R048–R054)

Script: `tests/live-db-faults.sh` (new, retained).
Run: `timeout --kill-after=10s 240s bash tests/live-db-faults.sh`
→ **exit 0, 54/54 probes passed, 0 failed, 32.4 s**.
Log: `evidence/faults-run.log`
(sha256 `cfaaf3197ded324bfea9e70ad8bf33dd90ce2447d80320c29a5911c8c6ecfe12`).

The script resets the database (drop/recreate + migrate + import) before
each stage, so every stage starts from a known state; the database ends
golden.

### C.1 F1 — catalog importer interrupted import (R050)

- Deterministic fault hook `KEPLER_CATALOG_IMPORT_FAULT_AFTER=1` aborts the
  importer after its FIRST write statement.
- Result: exit 1; diagnostic `fault injection: import aborted after 1 write
  statement(s)`.
- Rollback verified by **actual row counts**: all 6 catalog tables
  (`catalog_sources`, `systems`, `celestial_bodies`, `body_provenance`,
  `system_catalog_ids`, `catalog_observations`) = **0 rows**.
- Clean retry: 101 systems / 316 bodies / 7,679 observations, committed.

### C.2 F2 — apply interrupted mid-transaction (R048, R049)

Mechanism (all live, none simulated):

1. This script takes `LOCK TABLES orbit_element_provenance WRITE` in a
   dedicated session. `orbit_element_provenance` is the FK **child** of
   `orbit_solutions` (`fk_oep_solution`), so the exclusive metadata lock
   blocks the apply engine's **first** `INSERT INTO orbit_solutions` (FK
   validation must lock the child table).
2. The block was confirmed live via `PROCESSLIST` state
   `Waiting for table metadata lock`; the **blocked statement text was
   captured from `PROCESSLIST.INFO`** (log line 25: `INSERT INTO
   orbit_solutions (generation_run_id, system_id, source_id, subject_key,
   solution_key, …`). At that moment `generation_runs` + batch rows were
   already inserted but **uncommitted** — a genuine mid-transaction state.
3. Interruption: the apply is NOT killed out-of-band. The app account has
   no PROCESS privilege (KILL by thread id unavailable), so the faithful
   interruption event is the client's own **10 s read timeout**
   (`src/db/db_config.hpp:162`): connection error native=2013 → the engine
   maps the failure to exit 6, and the server rolls back the open
   transaction when the connection closes.

Results:

- `PASS R048a` — blocked mid-transaction + interrupted, exit 6, block
  confirmed via PROCESSLIST (blocked_detected=1).
- Interrupted session cleaned up (PROCESSLIST row_count=0).
- `PASS R048b` — rollback: **generation_runs=0, orbit_apply_batches=0,
  orbit_apply_entries=0, orbit_solutions=0, orbit_element_provenance=0,
  orbit_scientific_warnings=0, catalog_eligibility=0**; catalog intact
  (observations=7679). Zero partial state in EVERY apply target table,
  asserted by row counts (R053).
- `PASS R049a/b` — clean re-apply recovers: exit 0, `apply status:
  committed`, written=2040, skipped=0; all 14 golden counts exact
  (runs=1, batches=1, committed=1, entries=2040, solutions=213 all draft,
  provenance=1704, warnings=22, eligibility=101/99/2, orbits=0,
  systems=101, bodies=316, observations=7679).

Engine diagnostic observed in the interrupted run (retained at
`/tmp/opencode/k1007-faults/apply-interrupted.out`, quoted in §E.3):
`solution insert failed for '11 Com b': … native=2013 … (rollback
diagnostic: transaction rollback failed: … Transaction is invalid or used
from another thread)`. Correctness was preserved anyway by the
server-side connection-close rollback (zero residue proven above); see
§E.2/R046 for the thread-affinity note.

### C.3 F3 — concurrent conflicting writers (R051)

Two `kepler1007-orbit-apply --apply` processes launched simultaneously
against a freshly reset database:

- Winner (pid B): exit 0, `apply status: committed`, written=2040.
- Loser (pid A): exit 6, `apply status: failed`,
  `generation_runs insert failed: … sqlstate=23000 native=1062` — the
  duplicate-key race on the resolve-or-insert of the generation run row;
  ledger entries written: **0** (its transaction rolled back).
- Post-race state: **single** committed batch, `generation_runs=1`,
  distinct batch_id in entries = 1, no orphans, all golden counts exact.

Both acceptable outcomes of REQ-011-006 ("one committed; other skipped or
failed with zero partial state") are covered: F3 exercises the
unique-key-race loser; the serialized/skipped winner path is exercised by
the idempotence probe (§B, R041) and F2's recovery apply.

### C.4 Transaction boundaries & DDL atomicity (R054)

Documented semantics, verified against code and live behavior:

- **Apply engine** (`src/persistence/apply_engine.cpp`): one explicit
  transaction per apply — begin, resolve-or-insert run/batch, classify
  every ledger entry (equal→skip / absent→write / different→conflict
  exit 6), write solutions/provenance/warnings/eligibility, final
  `UPDATE orbit_apply_batches SET state='committed'` (the ONLY allowed
  UPDATE, enforced by a statement-target whitelist at
  `apply_engine.cpp:131-134`), commit (`:625-640`). Any failure path
  attempts ROLLBACK (`:210-215`). The whitelist was audited live (§B R044):
  write targets are exactly the 7 apply tables; `orbits` and
  `celestial_bodies` are never written.
- **Catalog importer**: ONE all-or-nothing transaction; refuses a
  populated database; F1 proved zero residue after a mid-import abort.
- **MariaDB DDL atomicity limitation**: DDL statements cause an implicit
  commit and are NOT transactional on MariaDB/InnoDB. A multi-file
  migration run is therefore not atomic as a whole: a failure mid-run
  leaves a partially migrated schema. This is why the rebuild contract
  drops/recreates the database rather than attempting in-place repair, and
  why `test_schema_live`'s migration section tolerates an already-applied
  history (skip-all). No production data exists pre-LIVE, so the rebuild
  path is the recovery path.
- **Connection-close rollback**: when a client connection dies (read
  timeout, crash, kill), InnoDB rolls back its open transaction. F2 proved
  this end-to-end even though the engine's own explicit ROLLBACK call
  failed in that specific scenario (§E.2).

---

## D. Gated integration suites (REQ-011-007; R057, R059, R068)

All suites below were **executed** against the real database; none was
skipped, and no skipped DB test is labeled PASS anywhere in this evidence
(R059). The gated tests remain OFF by default in Debug/Release builds
(`KEPLER_ENABLE_SCHEMA_TESTS` / `KEPLER_ENABLE_LIVE_DB_TESTS` default OFF),
so the default suite stays deterministic and database-independent; the
gated trees are dedicated build directories.

### D.1 test_schema_live 3→8 fix (R057)

`tests/test_schema_live.cpp` carried stale "exactly three versions"
assertions from K1007-003/004. Updated **additively** (K1007-010 plan §14:
no assertion removed or weakened):

- `total == 3` → `total == 8` ("all eight versions accounted for");
- history rows `3` → `8` with the 5 new expected migration names
  (`orbit_solutions`, `orbit_element_provenance`, `orbit_scientific_warnings`,
  `catalog_eligibility`, `orbit_apply_ledger`);
- P2 re-run `skipped_versions.size() == 3` → `== 8`;
- cleanup expectation `schema_migrations` count `3` → `8`.

Diff: `git diff tests/test_schema_live.cpp` (3 hunks, all 3→8 or name-list
extensions; V001–V003 assertions untouched).

### D.2 Gated runs (commands, exit codes)

**Schema-live tree** (`build/test-db`, Debug, `-DKEPLER_ENABLE_SCHEMA_TESTS=ON`):

```
cd build/test-db
set -a; . ../../.local/database.env; set +a
timeout --kill-after=10s 600s ctest --output-on-failure
```

→ **exit 0, 13/13 passed** (12 offline + `kepler_schema_live_integration`,
the latter 2.2 s). Log: `evidence/gated-testdb-ctest.log`
(sha256 `da47e3be73e605db8bbe655c4b4afcc92335e0176ceddfd6884208abe4910925`).
Post-run golden check: all apply-target counts and catalog counts
byte-identical to the golden state (runs=1, batches=1, entries=2040,
solutions=213, prov=1704, warn=22, elig=101, obs=7679, systems=101,
bodies=316, orbits=0, migr=8) — the suite's cleanup left **zero residue**.

**Live-db tree** (`build/live-db`, Release, `-DKEPLER_ENABLE_LIVE_DB_TESTS=ON`):

```
cd build/live-db
set -a; . ../../.local/database.env; set +a
timeout --kill-after=10s 300s ctest --output-on-failure
```

→ **exit 0, 13/13 passed** incl. `kepler_live_db_acceptance`
(`kepler1007-db-connect`). Log: `evidence/gated-livedb-ctest.log`
(sha256 `b012e992e4f9dcfb333e0bd743dff4ffa423eed0a3a28d5c66866fd736ba79a8`).
Acceptance output (R068), direct run exit 0:

```
Kepler-1007: database connectivity verified
database=kepler1007
tls_cipher_present=yes
connection_close=ok
host_shutdown=ok
```

(Log: `evidence/db-connect.out`.) Note: `kepler1007-db-connect` requires
the `KEPLER_DB_*` environment variables in the launching shell; a run
without them fails with an explicit "missing required environment
variable(s)" message — observed once during this evidence collection and
corrected by sourcing `.local/database.env` before ctest.

### D.3 Thread-bound connections (R046)

Each worker constructs its own connection; no connection is shared across
threads. Evidence: (a) code inspection — `apply_tool.cpp` builds one
`SdkCatalogConnection` via the factory and uses it single-threaded
(`print_preview` at `:366` runs before `factory->connect` at `:395`; the
engine executes its whole transaction on that one connection); (b) the
gated suites above pass, including `test_schema_live` sections that open
per-section work on the live connection; (c) F3 ran two fully independent
apply **processes**, each with its own connection — no cross-thread
connection use was possible or observed.

---

## E. Deviations, defects found, and notes

### E.1 V005 schema fix (platform incompatibility, owner-relevant)

MariaDB 11.8.6 rejects a CHECK constraint that references a column whose
FK is `ON DELETE SET NULL` (ERROR 1901). The owner-approved K1007-009
design specified `fk_oep_obs … ON DELETE SET NULL` together with the
scientific CHECKs `ck_oep_observed`/`ck_oep_generated`, which must reference
`source_observation_id` — mutually exclusive on this platform. Minimal fix
(assignment §1 authorizes minimal fixes required for acceptance):
`fk_oep_obs` changed to `ON DELETE RESTRICT`. All CHECKs and the FK
preserved; RESTRICT additionally protects original NASA observations from
deletion. Revised V005 sha256
`0903efc49f57b846da75be6ca48eccc44e1f092bd5f3c4910d4c60a30ee36690`
(old `8960b82c…4cb0`, never applied anywhere). K1007-010 evidence files
keep the old checksum and were NOT touched (protected historical record).
Details: `evidence/preflight.md` addendum; `rebuild-contract.md` §4
footnote. The constraint suite verified the new delete rule live (A.1/A.2).

### E.2 Engine rollback diagnostic (observed, non-blocking)

In F2, after the client read-timeout killed the connection, the engine's
own explicit `ROLLBACK` call failed with
`Transaction is invalid or used from another thread` (a MariaDB SDK
connection thread-affinity quirk: the prepared-statement transaction state
was already invalid after the connection error). Correctness did NOT
depend on it: InnoDB rolled back the open transaction when the connection
closed, and zero-residue was proven by row counts (C.2). Recorded here as
an observation for future work; no code change made (out of scope).

### E.3 Fault-script harness defect found and fixed during development

An earlier version of `tests/live-db-faults.sh` wrapped the F1 fault
injection in `set +e` … `set -e`, which silently re-enabled errexit for the
rest of the script; the script then died at F2's `wait "$APPLY_PID"`
(apply exits 6 by design) with the child's status. Root-caused with
strace (script bash `exit_group(6)` immediately after the blocking
`wait4` resumed) and fixed by removing the pointless `set +e`/`set -e`
pair (the exit status is captured explicitly via `FAULT_RC=$?`). The
retained script and the 54/54 log above are from the fixed version. No
production code was involved.

### E.4 Scratch artifacts

F2/F3 engine stdout (`apply-interrupted.out`, `apply-a.out`,
`apply-b.out`, `apply-recovery.out`, `import-fault.out`,
`import-clean.out`) live in the script's scratch dir
`/tmp/opencode/k1007-faults/`; the key quotes are reproduced in §C above.
Diagnostic strace files (which contained DB wire bytes) were deleted after
root-causing the §E.3 defect.

---

## F. Register mapping

| Reg | Covered by | Result |
|---|---|---|
| R022 | §A.1 | 19 tables, 55 CHECKs, FKs/unique keys/enums captured |
| R023–R028 | §A.2 | 21 negative probes rejected |
| R029 | §A.3 | zero residue, byte-identical before/after |
| R036 | §B | real SDK path exercised throughout |
| R037 | §B R037a/b | preview: zero DB access |
| R038 | §B R038a/b | gate refusals before any DB access |
| R039 | §C, §B | transactional insert/reconciliation on real DB |
| R040 | rebuild runs + §B | stable manifest/batch hashes (run-2 comparison pending) |
| R041 | §B R041 | idempotent: written=0, skipped=2040 |
| R042 | §B R042 | drift refusals (exit 3 / exit 6) |
| R043 | §B R043 | conflict: row locked, never overwritten |
| R044 | §B R044 + §C | orbits/celestial_bodies never written; whitelist audited |
| R045 | §B R045 | NASA observations digests unchanged |
| R046 | §D.3 | per-worker connections; F3 independent processes |
| R047 | §B intro | SdkCatalogConnection + MariaDB provider in use |
| R048 | §C.2 | partial-write interruption → zero partial state |
| R049 | §C.2 | interrupted → clean re-apply → golden |
| R050 | §C.1 | importer interrupted → zero rows → clean retry |
| R051 | §C.3 | concurrent race: 1 committed, 1 unique-key refusal, no orphans |
| R052 | §A.2 | FK/CHECK rejection with real SQL errors |
| R053 | §A.3, §C | row counts/content asserted after every failure |
| R054 | §C.4 | transaction boundaries + DDL atomicity documented |
| R057 | §D.1 | 3→8 additive; suite passes live |
| R059 | §D.2 | suites executed; nothing skipped-labeled-PASS |
| R068 | §D.2 | live integration commands + exit codes recorded |