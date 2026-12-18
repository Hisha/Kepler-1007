# K1007-011 — Final report to the owner

- **Assignment:** `assignments/K1007-011/assignment.md` (owner-approved,
  unchanged — audit hash `ed3377c8…384ca02`, `evidence/verification.md` §8).
- **Register:** `assignment-progress.md` (R001–R074, D01–D07 — all rows
  VERIFIED; no PENDING, no BLOCKED rows remain).
- **Date:** 2026-12-16. **Toolchain:** CMake 4.2.3, GCC 15.2.0, Ninja
  1.13.2, MariaDB 11.8.6-Ubuntu, HishaFramework SDK 0.2.1-mariadb.
- **Scope honored:** only the local development `kepler1007` database @
  `127.0.0.1:3306` was dropped/rebuilt/tested. No V009 work, no
  asteroid/moon generation, no server gameplay integration, no Docker,
  nothing staged or committed (HEAD `616b7709` unchanged throughout).

## 1. What was rebuilt, and what data is in it

The local development database `kepler1007` was dropped and recreated
(only this database) and repopulated **exclusively** through the
retained, pinned pipeline — no ad-hoc SQL, no manual data entry, no
network:

1. **Schema:** `tests/rebuild-dev-db.sh` → real migration runner applies
   V001–V008 in order with sha256 checksum verification (8 history rows,
   all pins match `rebuild-contract.md` §4).
2. **Catalog:** the retained K1007-004 snapshot
   (`assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz`,
   sha256 `6a049dd7…`, expanded cache hash-verified
   `0ce2537e…a42c`) → real catalog importer, one all-or-nothing
   transaction.
3. **Orbital drafts:** gated `kepler1007-orbit-apply --apply` against the
   approved batch identity
   (`batch_hash bbf4fdda…9e4a`, `manifest_hash ef2c9f63…0d3bf`), real
   HishaFramework SDK connection, one explicit transaction, 2,040 ledger
   entries committed.

**Persisted state (golden, identical across all rebuilds):**

| Quantity | Count |
|---|---|
| schema_migrations | 8 (V1–V8, checksum-verified) |
| catalog_sources | 1 (`nasa-nexsci-pscomppars` / `20261214T211546Z`) |
| systems | 101 |
| system_catalog_ids | 101 |
| celestial_bodies | 316 (101 stars, 215 planets) |
| catalog_observations | 7,679 |
| body_provenance | 316 |
| catalog_eligibility | 101 (99 eligible, 2 excluded) |
| generation_runs | 1 (`universe-populate 0.1.0`, seed 20261215, parameters pin the snapshot sha256) |
| orbit_apply_batches | 1 committed |
| orbit_apply_entries | 2,040 |
| orbit_solutions | 213 (all `lifecycle_status='draft'`) |
| orbit_element_provenance | 1,704 (matches K1007-010 offline expectation) |
| orbit_scientific_warnings | 22 (matches K1007-010 offline expectation) |
| **orbits (active)** | **0** |
| asteroid_field_properties | 0 |

## 2. Tests actually run — results

### Passed (all against the real local database or the real SDK)

| Suite | Result | Evidence |
|---|---|---|
| Offline CTest, Debug build | **12/12**, exit 0, 39.13 s | `evidence/ctest-debug.log` |
| Offline CTest, Release build | **12/12**, exit 0, 5.51 s | `evidence/ctest-release.log` |
| Live constraint suite (`tests/live-db-constraints.sh`) | **33/33**, exit 0 | `evidence/constraints-run.log` |
| Live persistence suite (`tests/live-db-persistence.sh`) | **22/22**, exit 0 | `evidence/persistence-run.log` |
| Live fault suite (`tests/live-db-faults.sh`) | **54/54**, exit 0 | `evidence/faults-run.log` |
| Gated schema-live tree (`build/test-db`) | **13/13**, exit 0 | `evidence/gated-testdb-ctest.log` |
| Gated live-db tree (`build/live-db`) incl. `kepler_live_db_acceptance` | **13/13**, exit 0 | `evidence/gated-livedb-ctest.log`, `evidence/db-connect.out` |
| Clean rebuilds | runs #1, #2, #3 exit 0 (~10–11 s each) | `evidence/rebuild-run-1.md`, `evidence/rebuild-run-2.md` + logs |
| Negative target-identity guards | wrong DB name / wrong host → refused, exit 1, real DB untouched | `evidence/rebuild-run-1.md` |

Coverage highlights: FK/CHECK/unique/enum/JSON rejection with real SQL
errors + positive control + zero-residue proofs; preview with zero DB
access; batch-gate refusals before any DB access; idempotent re-apply
(written=0, skipped=2040); conflict semantics (altered row never
overwritten, exit 6); write-target whitelist audit (`orbits` and
`celestial_bodies` never written); interrupted importer (zero residue,
clean retry); interrupted apply mid-transaction (MDL block confirmed via
PROCESSLIST, blocked statement captured from `PROCESSLIST.INFO`,
server-side rollback proven by row counts, recovery apply golden);
concurrent conflicting writers (one committed, one unique-key refusal
exit 6, zero orphans). Transaction boundaries and MariaDB DDL
implicit-commit limits documented in `evidence/database-acceptance.md`
§C.4. No skipped DB test is labeled PASS anywhere.

### Failed during development — all root-caused and fixed (none outstanding)

1. **V005 migration failure** (MariaDB 11.8 ERROR 1901: CHECK on a column
   whose FK is `ON DELETE SET NULL`) — rebuilds failed closed; fixed by
   `fk_oep_obs → ON DELETE RESTRICT` (documented deviation,
   `rebuild-contract.md` §4; revised sha256 `0903efc4…36690`).
2. **Truncated 51-char batch-hash pin** in the rebuild script — failed
   closed; corrected to the authoritative 64-char value.
3. **`set -e` defect in the fault harness** — script died at an expected
   exit-6 `wait`; root-caused with strace, fixed (status captured
   explicitly). Retained 54/54 log is from the fixed version
   (`evidence/database-acceptance.md` §E.3).
4. **Comparison-dump `orbit_solutions` 0-row bug** — persisted drafts have
   `system_id = NULL` (linkage via `subject_key` until activation);
   INNER JOIN dropped all rows. Fixed to LEFT JOIN + SQL-error abort
   (`evidence/rebuild-run-2.md` §4).
5. **One gated-ctest invocation error** — DB env not sourced in the
   launching shell → explicit "missing required environment variable(s)"
   failure; corrected and re-run green (invocation issue, not a
   regression).

Also corrected during evidence work: constraint-suite count "31/31" →
**33/33** (the script's own summary and log are authoritative) and the
register's R022 "18 tables" expectation → **19** (matches
`rebuild-contract.md`).

### Blocked

**None.** Every requirement in the register was executed and verified; no
step remains blocked on network, credentials, or missing source material.

## 3. Two clean rebuilds — equivalence (REQ-011-008)

Three clean rebuilds from empty `kepler1007` were performed (run #1
normal; run #2 with the cache CSV **deliberately removed** to exercise
the automated recovery path — restored from the retained `.gz` with hash
verification, no network, byte-identical result; run #3 normal).

Scientific-content comparison via the retained
`tests/live-db-comparison-dump.sh` (natural-key joins; surrogate
AUTO_INCREMENT ids and wall-clock timestamps excluded; snapshot-carried
`observed_at` and pipeline content hashes included):

- **Dumps byte-identical** — sha256
  `f5c78ccc88d3fc5fbbe4bb07c281c67455dcf6bf58bc75c900bd54345fb80ed0`
  (2,074,139 bytes) for the post-fault golden state, run #2, and run #3.
- Covers every dimension the assignment names: schema versions +
  checksums, catalog identity, all counts, per-solution `canonical_hash`
  identities, 1,704 provenance rows, 22 warnings, 2,040 ledger entries,
  per-section + whole-dump hashes.
- Run #1 equivalence is established at the identity-and-count level (all
  golden counts, manifest/batch hashes, source identity identical); the
  dump tool postdates run #1.

**Recreability:** from an empty database, the retained inputs alone
(migrations + pinned snapshot `.gz` + metadata + retained scripts) fully
reproduce the current state with no network and no manual steps; the
recovery path was demonstrated live, not just claimed. Generator
provenance is recorded in-database (`generation_runs.parameters`). No
prerequisite is missing — no BLOCKED report required.

## 4. Drafts vs stored solutions vs active orbits (REQ-011-010)

- **Scientific drafts (in-memory):** 213 orbital solutions computed by
  the preview/apply pipeline from the pinned catalog; they exist only
  during a run until apply persists them.
- **Stored solutions (this milestone):** 213 rows in `orbit_solutions`,
  all `lifecycle_status='draft'`, with 1,704 provenance rows and 22
  scientific warnings, committed under the approved batch identity. They
  are **reviewable data, not game behavior**: every persisted draft has
  `system_id = NULL`; system/body linkage is established only at
  activation.
- **Active `orbits`:** **0 rows.** The apply pipeline deliberately does
  not activate orbits and never writes `orbits` or `celestial_bodies`
  (write-target whitelist audited live). No bodies, moons, or asteroids
  were created (`asteroid_field_properties = 0`). Activation is a future,
  separately authorized milestone.

## 5. Deviations and observations (R073)

- **V005 fix (only schema deviation from K1007-009/010):**
  `fk_oep_obs` `ON DELETE SET NULL` → `ON DELETE RESTRICT` (MariaDB 11.8
  platform incompatibility; all CHECKs preserved; RESTRICT additionally
  protects original NASA observations). K1007-010 evidence files keep the
  old checksum and were not touched.
- **`test_schema_live` 3→8:** stale K1007-003/004 version-count
  assertions updated additively for V001–V008; no assertion removed or
  weakened (REQ-011-007).
- **Engine rollback diagnostic (observation, no code change):** in the
  interrupted-apply fault, the engine's explicit ROLLBACK failed
  ("Transaction is invalid or used from another thread" — SDK connection
  thread-affinity quirk after a connection error). Correctness was fully
  preserved by InnoDB's connection-close rollback, proven by row counts.
  Recorded for future hardening (`evidence/database-acceptance.md` §E.2).
- **New/changed source files:** full inventory in
  `evidence/verification.md` §9 — `AGENTS.md` (+13-line pre-LIVE policy),
  `tests/test_schema_live.cpp` (3→8), untracked V005 fix, five new
  retained test scripts, assignment deliverables. **No production source
  (`src/`) changed.**
- **Pre-LIVE policy** incorporated into `AGENTS.md` with the evidence
  link, per assignment §0.

## 6. Scope audit summary (REQ-011-009)

`evidence/verification.md`: full git status/diff vs the preflight
inventory (only authorized changes); `git diff --check` clean; nothing
staged or committed; protected NASA snapshot hashes unchanged;
V001–V004/V006–V008 byte-identical to preflight; `SHOW DATABASES` shows
`kepler1007` as the only user schema; no orphan processes; credentials
never printed.

## 7. Remaining gaps

1. **Engine rollback hardening** — the explicit-ROLLBACK failure under
   connection-error scenarios is a recorded observation; correctness
   currently rests on server-side connection-close rollback. Worth a
   future assignment (SDK connection thread-affinity investigation).
2. **Run #1 byte-level comparison** — run #1 predates the dump tool; its
   equivalence is count/identity-level only. (Runs #2/#3 are byte-level.)
3. **`assignment.md` baseline** — no preflight hash was recorded; the
   unchanged claim rests on zero write operations + mtime evidence, and
   the audit hash is now recorded for repeatability.
4. **Gated-suite invocation dependency** — gated ctest runs require the
   DB env sourced in the launching shell (documented; an unsourced run
   fails explicitly rather than silently).
5. **Snapshot durability** — the pinned snapshot exists only as the
   retained K1007-004 artifact; if it were ever lost, re-download is the
   recovery path (NASA rate limits, pin/validate, drift disclosure) —
   not needed this assignment.
6. Activation of orbits, V009 asteroid fields, moons, and server gameplay
   integration are **out of scope** and untouched, as required.

## 8. Next recommended milestone

The immediate next action is **owner review of this evidence package**.
If approved, the recommended follow-on (owner's choice, not started here)
is one of:

- **Controlled activation design** — governed promotion of reviewed
  `draft` solutions into `orbits` (subject/body linkage, the inverse of
  the write-target whitelist audited here), with its own assignment,
  negative tests, and owner approval gate; or
- **V009 asteroid-field generation** — the next schema/generation
  milestone explicitly deferred by this assignment.

Both require a new owner-authorized assignment; neither was started.

## 9. Deliverables index

| Deliverable | Status |
|---|---|
| `assignment.md` (unchanged) | ✓ `evidence/verification.md` §8 |
| `assignment-progress.md` (register R001–R074, D01–D07) | ✓ all VERIFIED |
| `evidence/preflight.md` | ✓ (+ V005 addendum) |
| `rebuild-contract.md` | ✓ (+ §4 deviation footnote) |
| `evidence/rebuild-run-1.md` | ✓ |
| `evidence/rebuild-run-2.md` | ✓ (incl. run #3 + comparison) |
| `evidence/database-acceptance.md` | ✓ |
| `evidence/verification.md` | ✓ |
| `final-report.md` | ✓ this file |
| Retained logs/dumps | `constraints-run.log`, `persistence-run.log`, `faults-run.log`, `gated-*-ctest.log`, `db-connect.out`, `ctest-debug.log`, `ctest-release.log`, `build-*.log`, `rebuild-run-2.log`, `rebuild-run-3.log`, `comparison-dump-run2.txt`, `comparison-dump-run3.txt` |

**STOP — AWAITING OWNER REVIEW**