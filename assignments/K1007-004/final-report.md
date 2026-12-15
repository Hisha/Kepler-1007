# K1007-004 — Final Report

Date: 2026-12-15 (UTC). Assignment: astronomical catalog importer for
Kepler-1007 (NASA Exoplanet Archive `pscomppars` → `kepler1007` dev DB),
converted mid-assignment (owner decision 2026-12-14) into a **one-time
server-initialization tool**. Packaging phase (owner-approved Option B,
gzip snapshot artifact, 2026-12-15) recorded in §18. Status: **COMPLETE —
all phases passed with observed evidence.** Nothing staged or committed;
K1007-005 not begun.

Everything below is an **observed result** unless explicitly marked
*estimate/extrapolation*.

---

## 1. Repository state (branch / HEAD / Git status)

- Branch `master`, HEAD `96e65445572a11edc1e471cc38d5769f6bba16e1`.
- `git status --short`: 4 modified tracked files, 3 untracked paths:
  - ` M CMakeLists.txt` (+7), ` M src/CMakeLists.txt` (+26),
    ` M tests/CMakeLists.txt` (+33), ` M tests/test_schema_live.cpp`
    (+57/−10) — 113 insertions, 10 deletions total.
  - `?? assignments/K1007-004/` (assignment docs + 22 evidence files),
    `?? src/catalog/` (20 files: catalog_tool, csv_parser, http_fetch,
    importer, manifest, normalize, sdk_connection, selection, sha256,
    snapshot, tap_query + headers), `?? tests/test_catalog.cpp`.
- `git diff --check`: clean. Nothing staged, nothing committed
  (per owner directive). Evidence: `evidence/phase6-hygiene.txt`.

## 2. Provider and access-policy findings

Provider: **NASA Exoplanet Archive** (IPAC/IRSA), TAP service, synchronous
endpoint `/TAP/sync`, table `pscomppars` (composite parameters).
Findings (full detail: `provider-access-and-scaling.md`):

- One whole-table sync query is policy-appropriate at this scale (table =
  6,477 rows; provider guidance says small tables are fine on `/sync`).
- Server-side `/sync` timeout duration is **not published** (secondary
  sources only) → our client uses a 30 s timeout and an async-fallback
  design as conservative own choices. *This is an assumption, not a
  published fact.*
- No formal rate limits published; we self-impose conservative caps
  (max 1 run = 1 request here; 20,000-row cap; retry/backoff/jitter bounds).
- Attribution required (IPAC/IRSA); terms of use reviewed
  (last updated 2026-11-23). Redistribution implications documented for a
  future publicly distributed game.
- **Zero new network requests** were made after the snapshot was pinned
  (Phases 1–8 all ran on the cached snapshot; every `plan`/import run was
  a cache hit — verified by the `.meta` provenance and offline execution).

## 3. Source snapshot

- File: `build/catalog-cache/pscomppars-k1007-004.csv` (+ `.meta`).
- SHA-256: `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`.
- 15,296,268 bytes; 6,477 data rows (+1 header); `retrieved_utc =
  20261214T211546Z`; pre/post row-count check identical (6,477).
- 73-column ADQL query (the Phase B audit added `st_meterr2`, closing the
  last err2 preservation gap; mapping doc §3 + `tap_query.hpp`).
- Rebuild instruction: the exact query is recorded in the `.meta` file and
  `provider-access-and-scaling.md`; re-running `acquire` reproduces it
  (not executed — no new requests authorized). A re-fetch cannot
  reproduce the pinned bytes (new retrieval timestamp); see §18 for the
  committed compressed installation artifact.

## 4. Selection method

Deterministic, diversity-favoring selection with fixed caps; **Kepler-1007
reserved at slot 0**; 101 systems = Kepler-1007 + 100 distinct others.
Rejection rules R1–R7 recorded per rejection with reason; every selected
system carries every snapshot planet row (0 mismatches vs the 6,477-row
snapshot, verified in INIT1). Reproducibility: offline `plan` re-run is
byte-identical to the adopted manifest.

## 5. The 101 selected system identities (manifest)

- Path: `assignments/K1007-004/selection-manifest.csv`.
- SHA-256: `23c181ecbd4dd1983ff690b3d0480dd985b0bd9a9f5eeb3c28a22e6ea57137a5`
  (re-verified byte-identical to the owner-adopted proposal; `cmp` clean).
- Structure: 8 comment lines (incl. `selection_utc=20261214T211546Z`) +
  header + **101 system rows**; slot 0 = Kepler-1007 (reserved, 1 planet).
- 215 confirmed planets total, including **Kepler-1007 b**.
- Changes vs the original manifest (owner-approved): 3 swaps (+16 Cyg B,
  55 Cnc B→A, +CD-35 2722 B→D; −CFHTWIR-Oph 98 A, −CHXR 73, −CI Tau),
  2 tier demotions (BD+05 4868 A, BD-14 3065 A A→D); planets 214→215.
  Analysis: `evidence/selection-impact-analysis.md`.
- Originals preserved: `evidence/original-selection-manifest.csv`
  (`5f88f7fc…`), `evidence/original-selection-rejections.csv` (`0551ac20…`).

## 6. Imported counts (live, committed — observed)

Final `kepler1007` state after the Phase 5 fresh initialization
(source_id **100001**, batch `k1007-004-20261214T211546Z`):

| Table | Rows |
|---|---|
| catalog_sources | 1 |
| systems | 101 |
| system_catalog_ids | 101 |
| celestial_bodies | 316 (101 star + 215 planet) |
| body_provenance | 316 |
| catalog_observations | 7,679 |
| orbits | 0 (decision D-ORBITS: no game-ready orbits fabricated) |

Kepler-1007 specifics: system 295, star body 988, planet body 989.
Star `luminosity_w = 1.0341699853192744e26` — **exactly** equal to the
independent SQL cross-check `POW(10, -0.56838) * 3.828e26`. st_lum
observation 7834 (value −0.56838, uncertainty +0.10292 = +err1 σ) and
st_lum_err2 observation 7835 (−0.13515) per D-ERRSIGN; the old import's
missing-st_lum defect is fixed. Planet Kepler-1007 b: mass
1.5945774e25 kg, radius 9,174,240 m (measured, converted from source
units with seeded constants). Positions all NULL, membership `candidate`,
`is_origin = 0`, frame `kepler1007-inertial` (D-POSITION — no fabricated
game-ready values). Evidence: `evidence/phase5-fresh-init.txt`.

## 7. Insert / update / skip / reject counts

- **Inserts** (one-time init, single transaction): 1 + 101 + 101 + 316 +
  316 + 7,679 = 8,514 rows (table breakdown above).
- **Updates: 0. Skips: 0.** The importer issues no UPDATE and no DELETE
  statements at all (asserted per statement in `test_importer_write_policy`);
  the upsert/conflict/unchanged machinery was removed by owner decision.
- **Rejections (fail-closed, never guessed):**
  - 32 property rejections at import: `disc_year` 19 / `disc_facility` 10 /
    `discoverymethod` 3, all reason `inconsistent_system_parameter`, one
    per host per column across 19 hosts (per-planet discovery metadata that
    genuinely conflicts within a host class; the system-scoped model
    D-CONSTRAINTS stores these once per system). Full breakdown:
    `evidence/property-rejection-analysis.md` §4.
  - 218 selection-level rejections (all `inconsistent_host_parameters`) in
    `evidence/selection-rejections.csv` (`15e8fb49…`). The original 241
    included 23 `planet_suffix_as_hostname` rejections, all resolved by the
    R4 stellar-component hostname correction.

## 8. Rerun behavior (idempotency item — superseded, exact result)

assignment.md §6 item 3 ("re-import the identical snapshot; assert no
duplicates") is **superseded** by the owner's initialization-only
directive: a re-import is now a **second-init refusal**, and because the
importer never modifies an initialized database, no re-run can create
duplicates. Observed (Phase 5 step 5, on the live initialized DB):

- Exit code **1**; message contains **"already initialized"** and names
  all 6 populated catalog tables with exact row counts, plus the
  one-time-tool diagnostic.
- **Zero changes**: post-run counts identical to pre-run; no transaction
  opened (preflight runs before `begin()`); zero DB writes.
- Deterministic fault-injection interruption also re-verified:
  `KEPLER_CATALOG_IMPORT_FAULT_AFTER=150` → exit 1 mid-transaction,
  full rollback, all 7 catalog tables 0 rows afterwards. No automatic
  clearing of any partial state exists in the code.

## 9. Database integrity and baseline preservation

- `game_constants` 12 and `body_types` 5 rows intact (untouched by all
  phases; asserted in tests and re-checked post-run).
- `schema_migrations`: 3 rows (V001–V003), checksums match the repo
  migration files byte-for-byte (computed via `sha256_file_hex`).
- 0 orphan rows in all 5 FK checks (Phase 3 + post-cleanup + post-import).
- No DB/schema drops, no migration/constant/body_type changes, no FK
  enforcement disabling at any point.
- Post-test residue checks after the full acceptance run: production
  counts unchanged (1/101/101/316/7679/316/0 + seeds + migrations).

## 10. Backup and controlled cleanup record (Phases 3–4, one-time maintenance)

- Read-only preflight inventory: `evidence/phase3-preflight-inventory.txt`
  (identity `kepler1007`, MariaDB 11.8.6, 13 tables, exact counts,
  ownership determination: **unambiguous** — every catalog row traced to
  the single old source_id 14 / batch `k1007-004-20261214T211546Z`; no
  STOP required).
- Backup: `evidence/backup-kepler1007-preinit-20261215T001942Z.sql` —
  2,000,494 bytes, SHA-256 `45bacb141e4a479ee2148e004b0038135dc131e29a44662c476caee7f9cbba29`
  (re-verified unchanged in Phase 6), 13 `CREATE TABLE` + 8,409 `INSERT`
  statements, per-table INSERT counts exactly matching the pre-cleanup DB,
  `Dump completed` marker present. Kept **outside** the cleanup target.
- Fail-safe cleanup script `evidence/phase4-cleanup.sql`: FK-safe order,
  `IF(cond, 1, (multi-row subquery))` guards (canary-proven: a violated
  guard → ERROR 1242, client aborts exit 1 before COMMIT, auto-rollback,
  zero residue) + per-step ROW_COUNT guards + final-state guard.
  Executed → `CLEANUP-COMMITTED`, exit 0
  (`evidence/phase4-cleanup-result.txt`).
- Observation: server-side `AUTO_INCREMENT` jumped to 100000 after the
  cleanup; no functional impact (importer is id-agnostic; new source got
  id 100001).
- **Limitation (recorded, not a blocker):** a true restore drill was
  deliberately NOT exercised because it would require creating and
  dropping another database — outside authorization. Structural
  verification (DDL + exact per-table counts) stands in for it.

## 11. Test results — Debug / Release / default / live (all observed, this run)

Toolchain: g++ 15.2.0, CMake 4.2.3, HishaFramework 0.2.1-mariadb
(`~/.local/hisha-sdk/0.2.1-mariadb`), MariaDB server 11.8.6, connector-c
3.4.11. All four build dirs rebuilt clean from current source (no
errors/warnings) before testing.

| Config | Suite | Result |
|---|---|---|
| Debug `build/test-db` (SCHEMA ON) | ctest with DB env | **7/7 PASS** (schema-live 3.10 s) |
| Debug, no DB env | schema-live binary | refuses with exact missing-env diagnostic, **no I/O** (hard guard) |
| Release `build/release` (offline default) | ctest | **6/6 PASS** (0.09 s) |
| Release `build/integration` (LIVE+SCHEMA) | ctest | **8/8 PASS** |
| Release `build/live-db` (LIVE) | ctest | **7/7 PASS** |
| Catalog suite (direct) | `kepler_validation_catalog` | **1735/1735 checks PASS** |
| Live acceptance (direct) | `kepler1007-db-connect` | exit 0: `database=kepler1007`, TLS cipher present, clean close, clean host shutdown |

All direct runs used `timeout --kill-after=5s …`; no orphaned processes
remain (the only grep matches belong to the HishaFramework repo's own
integration tests — untouched).

## 12. Acceptance matrix (14 positive + 13 negative)

`evidence/phase6-acceptance-matrix.md` maps every required test to
concrete automated tests and/or live evidence:

- **P1–P14 (positive):** SHA-256 integrity (NIST vectors), TAP query
  construction, strict CSV contract, 101-system reproducibility, selection
  tiers + 32 preserved rejections, unit conversions (incl. st_lum log10),
  numeric bounds, null/uncertainty/provenance preservation, retry/backoff/
  jitter/Retry-After/429/503/timeout/size-cap (mocked HTTP), cache hit +
  resume + checksum validation, dry-run zero-write + `--import` guard,
  full one-time init, transaction rollback, no fabricated orbits/positions.
- **N1–N13 (negative):** wrong DB identity, missing schema (13-table
  check), missing/invalid migration history, missing/invalid seeds,
  existing catalog data ("already initialized"), checksum mismatch,
  incomplete manifest/snapshot, duplicates, invalid measurements,
  transaction failure (commit-final semantics), interrupted import (fault
  injection), second-init rejection, and no-automatic-clearing (every
  refusal path asserts zero writes and unchanged transaction counters).

**No test was weakened.** Changed tests (the rewritten init-only TST6/TST7
suite) are documented in the assignment-progress.md INIT2 record.

## 13. File changes (complete list)

- Modified (tracked): `CMakeLists.txt`, `src/CMakeLists.txt`,
  `tests/CMakeLists.txt`, `tests/test_schema_live.cpp` (D-N23
  fixture-scoped residue checks for the initialized prod DB).
- Added (untracked): `src/catalog/*` (20 files), `tests/test_catalog.cpp`,
  `assignments/K1007-004/*` (assignment.md, assignment-progress.md,
  catalog-mapping-and-selection.md, provider-access-and-scaling.md,
  selection-manifest.csv, this report, and 22 evidence files).
- Hygiene: `.local/` Git-ignored and untracked (0 tracked files); no
  secrets/password values/connection strings in any tracked or untracked
  assignment content (credential-pattern scan clean; the single grep hit
  is a self-referential mention inside an old evidence file); env vars
  referenced by NAME only; `git diff --check` clean.
  Evidence: `evidence/phase6-hygiene.txt`.

## 14. Policy / scaling risks

From `provider-access-and-scaling.md` (forecasts there are
**extrapolated estimates**, not observations):

- >100k rows: `/sync` timeout risk rises; partitioning or `/async` needed.
- Whole-archive scale (≥1.5M rows): provider bulk/wget interfaces or
  direct archive-staff coordination (a Helpdesk ticket, not silent
  scaling).
- Attribution/licensing: required for any future redistribution;
  conservative project position documented.
- Current run risk was minimal by construction: 1 request total, cached
  since 2026-12-14, zero requests since.

## 15. Blocked cases and limitations

- **Blocked cases: none.** Every phase gate passed with observed evidence;
  no STOP conditions were triggered (Phase 3 ownership determination was
  unambiguous).
- Limitations (explicitly recorded):
  1. Restore drill not exercised (would require an unauthorized second
     database) — structural backup verification instead (§10).
  2. HishaFramework SDK cannot convert DATETIME result cells — worked
     around in the SDK connection layer; noted for future work.
  3. assignment.md §6 item 3 substitution documented (§8).
  4. Server-side AUTO_INCREMENT jump to 100000 (§10) — cosmetic only.

## 16. Lifecycle and future work (out of scope)

Server lifecycle documented in
`catalog-mapping-and-selection.md` §7.1: **DB creation** (owner-created
`kepler1007`) → **migrations** (V001–V003, checksum-verified) → **initial
NASA import** (this assignment: pinned snapshot → 101-system selection →
one-time initialization) → **verification** (counts, Kepler-1007 identity,
FK integrity, seed preservation) → **server operation**.

**Catalog updating, revision reconciliation, ongoing sync, scheduled and
incremental imports are explicitly OUT OF SCOPE** (owner decision
2026-12-14). A future catalog-update system is a separate future
assignment requiring an owner-approved revision policy. K1007-005 not
begun.

## 17. Evidence inventory and reproduction

Evidence directory `assignments/K1007-004/evidence/` (22 files):
acquisition-run.txt; backup-kepler1007-preinit-20261215T001942Z.sql;
import-dryrun.txt; live1-pre-import-counts.txt; live2-import.txt;
live3-reimport.txt; live4-interrupt.txt; live5-preservation.txt (these
five are pre-conversion historical record, retained per §9 of the mapping
doc); original-selection-manifest.csv; original-selection-rejections.csv;
phase-d-hygiene.txt; phase3-preflight-inventory.txt;
phase4-cleanup-result.txt; phase4-cleanup.sql; phase5-fresh-init.txt;
phase6-acceptance-matrix.md; phase6-hygiene.txt;
property-rejection-analysis.md; proposed-selection-manifest.csv;
proposed-selection-rejections.csv; selection-impact-analysis.md;
selection-rejections.csv.

Reproduction (no network required):

```bash
# builds (SDK + connector paths supplied externally, never hardcoded)
cmake -S . -B build/release \
  -DCMAKE_PREFIX_PATH=~/.local/hisha-sdk/0.2.1-mariadb \
  -DMariaDBConnectorC_ROOT=~/.local/mariadb-connector-c/3.4.11
cmake --build build/release -j

# offline suites
(cd build/release && ctest --output-on-failure)
./build/release/tests/kepler_validation_catalog   # 1735/1735

# live suites require the owner-managed env file (values never printed)
set -a && . .local/database.env && set +a
./build/release/src/kepler1007-catalog import --dry-run   # read-only plan
# real init is refused on an initialized DB by design ("already initialized")
```

The pinned snapshot lives in `build/catalog-cache/` (Git-ignored build
output); its `.meta` records the exact query, endpoint, retrieval time,
byte count, row count and SHA-256 for reproducible re-acquisition. Since
2026-12-15 the snapshot is also packaged as a committed gzip artifact —
see §18.

---

## 18. Snapshot packaging phase (owner-approved Option B, 2026-12-15)

The owner approved **Option B**: commit the gzip-compressed NASA snapshot
to the repository as the installation artifact. All results below are
observed (evidence: `evidence/packaging-offline-install.txt`,
`evidence/packaging-acceptance.txt`; register: `assignment-progress.md`
"Snapshot packaging phase" PK1–PK25).

### 18.1 Artifact

| Item | Value |
|---|---|
| Committed artifact | `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` |
| Compressed size / sha256 | 1,085,150 bytes / `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3` |
| Checksum sidecar | `pscomppars-k1007-004.csv.gz.sha256` (sha256 `927e7539…`); machine-checkable via `sha256sum -c` |
| Uncompressed identity (pinned) | 15,296,268 bytes / 6,477 data rows / sha256 `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c` |
| Compression | `gzip -9 -n`; **verified reproducible**: two independent compressions of the uncompressed snapshot are byte-identical to the committed artifact |
| Source snapshot | `build/catalog-cache/pscomppars-k1007-004.csv` (+`.meta`) preserved unmodified; metadata copy at `evidence/pscomppars-k1007-004.meta` |

No production code or test code changed in this phase. The existing CLI's
`--cache-dir` option consumes the extraction directory directly, so the
extraction/verification procedure is documented (`installation-artifacts.md`
§2), not implemented — no installation framework introduced.

### 18.2 Offline installation verification (from the packaged artifact alone)

Simulated in an isolated temp cache directory (no NASA contact, no
repository pollution):

1. Locate artifact — pass.
2. Compressed checksum vs sidecar (`sha256sum -c`) — **OK, exit 0**.
   Negative control: corrupted artifact — **rejected**.
3. `gzip -dc` extraction — pass.
4. Uncompressed CSV sha256 — **`0ce2537e…` exact match**.
   Negative control: tampered CSV — `verify` **fails closed, exit 1**.
5. Source metadata validation (`verify`) — **exit 0** (checksum, CSV
   contract, selection).
6. Deterministic selection (`plan`) — manifest and rejection ledger
   **byte-identical** to the committed pins (`23c181ec…` / `15e8fb49…`);
   101 systems, 218 rejections, Kepler-1007 slot 0; 215 confirmed planets
   implied by the imported plan (316 bodies = 101 stars + 215 planets).
7. Initialization-only importer — `import` (dry run, no `--import`)
   against the live dev DB computed the full plan from the packaged
   artifact, then **refused at preflight** ("already initialized", naming
   all 6 populated tables) with **zero writes**; DB counts identical
   before/after (`1/101/101/316/7679/316/0`).

### 18.3 Safeguards and preservation (re-confirmed)

- Importer safeguards unchanged: explicit `--import` authorization, DB
  identity guard (`kepler1007`), second-init refusal before any
  transaction, single all-or-nothing transaction, rollback on failure,
  INSERT-only (no reconcile/update).
- Development database **not modified**: counts identical
  (`1/101/101/316/7679/316/0/12/5/3`) before and after all suites; 0
  `K1007-TEST%` fixture residue.
- Exclusions enforced: uncompressed snapshot in Git-ignored `build/`;
  temp extraction under `/tmp/opencode/` (removed after verification);
  the pre-init backup SQL is **kept locally but excluded from Git** via
  `.gitignore` (`assignments/*/evidence/backup-*.sql`) — not deleted.

### 18.4 Acceptance re-runs (this phase)

| Suite | Result | Exit |
|---|---|---|
| Debug build + CTest (`build/test-db`) | 7/7 passed (2.88 s) | 0 |
| Release build + CTest (`build/release`) | 6/6 passed | 0 |
| Catalog suite direct | 1735/1735 checks | 0 |
| Integration CTest (LIVE+SCHEMA) | 8/8 passed | 0 |
| Live-db CTest (LIVE) | 7/7 passed | 0 |
| `git diff --check` / staged files | clean / 0 | 0 |
| Secret scans (3 patterns, text files) | no matches | 0 |

---

**Completion determination:** all mandatory checks VERIFIED with observed
evidence. The import is complete, correct, and committed in `kepler1007`;
the importer is a safe one-time initialization tool; the snapshot is
packaged as a reproducible committed artifact (Option B); documentation,
evidence, and this report are in place. Remaining work (catalog updates,
K1007-005) is out of scope and awaits separate owner-authorized
assignments.
