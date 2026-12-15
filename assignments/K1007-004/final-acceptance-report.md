# K1007-004 — Final Acceptance Report (Closeout)

Date: 2026-12-14/15 (closeout pass). Scope: FINAL closeout of K1007-004
only; K1007-005 not begun. Supersedes nothing — the earlier INIT8
`final-report.md` remains as the initialization-conversion record.
All results below are observed (commands, exit codes and outputs recorded
in `evidence/closeout-*.txt`); estimates are labeled as such.

## 1. Implemented architecture

- **Pipeline** (`src/catalog/`, C++20, consumed via the installed
  HishaFramework SDK 0.2.1-mariadb):
  `tap_query` (deterministic TAP query construction) → `http_fetch`
  (policy-bounded HTTPS with retry/backoff/jitter, injected transport for
  tests) → `snapshot` (atomic cache + sha256-pinned metadata) →
  `selection` (deterministic 101-system selection, R1–R7 rejection rules)
  → `normalize` (fail-closed validation, unit conversion, observation
  planning) → `importer` (one-time initialization engine over a narrow
  `ICatalogConnection`, INSERT-only, single all-or-nothing transaction).
- **CLI** `kepler1007-catalog acquire|verify|plan|import`:
  `acquire` is explicit and cache-first (≤2 serial NASA requests, only
  when the cache is absent); `verify`/`plan`/`import` never touch the
  network when artifacts are present. `import` without `--import` is a
  read-only dry run.
- **Initialization-only lifecycle** (owner decision 2026-12-14): the
  importer initializes an EMPTY catalog once and is then retired. No
  catalog updating, revision reconciliation, ongoing sync, scheduled or
  incremental import. Preflight (DB identity `kepler1007`, 13-table
  schema, migration history vs repo file checksums, seeded constants/body
  types, all 7 catalog tables EMPTY) runs BEFORE any transaction opens;
  any populated table refuses with "already initialized". Future catalog
  updates are a separate future assignment.
- **Database access** is HishaFramework-only (`SdkCatalogConnection`
  adapter); libcurl is used for HTTPS acquisition only (decision D-DEP).
- No schema changes: V001–V003 untouched; no new tables.

## 2. NASA snapshot identity and checksum

- Source: NASA Exoplanet Archive TAP service, `pscomppars` (confirmed
  planetary systems composite parameters), one row per confirmed planet,
  73 explicit columns, ordered by `pl_name`.
- Retrieved: `20261214T211546Z`; 6,477 rows; pre-count cross-check
  6,477 = 6,477 (no drift); 15,296,268 bytes.
- SHA-256: `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`
  (verified at closeout against the `.meta` record and re-verified by
  `kepler1007-catalog verify`, exit 0, fully offline).
- Source metadata (endpoint, exact URL, query, timestamp, checksums,
  counts) preserved in `pscomppars-k1007-004.meta` and durably copied to
  `evidence/pscomppars-k1007-004.meta` (sha256 `a3e0657e…`).

## 3. Snapshot artifact location and distribution procedure

- Working copy (preserved, NOT deleted): `build/catalog-cache/pscomppars-
  k1007-004.csv` + `.meta` (Git-ignored).
- Durable small artifacts in the repo: final selection manifest
  `assignments/K1007-004/selection-manifest.csv` (sha256 `23c181ec…`,
  101 systems, Kepler-1007 slot 0), rejection ledger
  `evidence/selection-rejections.csv` (`15e8fb49…`), snapshot metadata
  copy (`a3e0657e…`).
- Procedure for future installations (no NASA contact):
  `installation-artifacts.md` §3–§4 — place CSV+meta in the cache
  directory → `verify` (offline integrity + selection) → `plan` and
  `cmp` against the pinned manifest (reproducibility) → migrate → dry-run
  → `import --import`. Integrity is verified before any database write by
  construction: the sha256 check runs before the tool even reads the DB
  environment or connects.
- **Distribution of the ~15.3 MB CSV requires an owner repository-policy
  decision** (option A: commit raw; B: commit gzip ~1.06 MB; C:
  owner-hosted artifact store with only small text artifacts in Git).
  Re-fetching from NASA cannot reproduce the pinned bytes. No large file
  has been added to Git pending that decision.

## 4. Final database counts (observed, read-only, `kepler1007`)

| Measure | Count |
|---|---|
| Systems | **101** |
| Host stars | **101** (exactly one star per system) |
| Confirmed planets | **215** |
| Celestial bodies total | **316** |
| Catalog sources | 1 (`source_id` 100001, `nasa-nexsci-pscomppars`, version `20261214T211546Z`) |
| System catalog ids | 101 |
| Observations | **7,679** (6,867 `reported` + 812 `not_reported`; 56 distinct property keys) |
| Provenance rows | **316** (all linked to source 100001) |
| Orbits | **0** (D-ORBITS: no fabricated game-ready orbits) |
| Seeds / migrations | 12 constants / 5 body types / 3 migrations |

Kepler-1007: system 295; star body 988 with `luminosity_w =
1.0341699853192744e26` — exactly POW(10, −0.56838) × 3.828e26 W (independent
SQL cross-check, mismatch 0); planet 989 "Kepler-1007 b" with mass
1.5945774e25 kg = reported 2.67 M⊕ × 5.9722e24 (legitimate conversion).
Integrity: 7 FK/orphan checks 0; duplicate designations 0; positions all
NULL (0 exceptions); 5 stars without luminosity correspond exactly to
`st_lum not_reported` sources (0 with a reported value — no fabrication,
no data loss). Full record: `evidence/closeout-db-state.txt`.

## 5. Corrected defects (full history; all reproduced by tests first)

1. CSV parser delimiter double-consumption (Phase B).
2. 16-char UTC timestamp format assumption (Phase B).
3. Selection tier assignment ignored the target budget (Phase B).
4. Normalize indexed a positionally-built row list with the snapshot row
   index (Phase B).
5. Importer wrote observation `subject_system_id` from the plan-time
   sentinel instead of the resolved id (Phase B).
6. Dangling-pointer UB on block-scoped rows vector (Phase B).
7. Test fixture uncertainty-kind gap (Phase B).
8. **SDK DATETIME result-cell conversion failure** (Phase C; D-CAST).
9. Stale global residue predicates in the K1007-003 live schema test
   (Phase C; D-N23, fixture-scoped).
10. **R4 stellar-component hostnames wrongly rejected** (corrective
    review; evidence-based rule).
11. **`st_lum` treated as linear instead of log₁₀(L/L☉)** — wrong bounds
    and wrong body conversion; fixed with `10^st_lum × solar_luminosity_w`
    (corrective review; this is why the database re-initialization was
    required and has been completed).
12. `pl_orbper` upper bound too tight for wide-imaging companions
    (corrective review).
13. Double-rejection defect inflating the property ledger (corrective
    review; each bad property now rejected exactly once with the correct
    reason).

## 6. Initialization-only safeguards

- Writes require the `import` subcommand AND the explicit `--import` flag
  AND verified DB identity (`SELECT DATABASE()` = `kepler1007`, enforced
  both by the CLI configuration guard and by preflight inside the
  connection).
- Preflight runs before `begin()`: identity, schema, migration history
  (version + name + SHA-256 of repo migration files), seeds, and the
  EMPTY-catalog contract. A second initialization exits 1 with
  "already initialized" naming every populated table and its row count,
  opens no transaction and changes nothing — re-verified live at
  closeout (`evidence/closeout-second-init-rejection.txt`).
- INSERT-only statements: no UPDATE, no DELETE, no TRUNCATE, no DROP
  anywhere in the importer path (asserted per statement by
  `test_importer_write_policy`).
- Single all-or-nothing transaction; any failure before commit rolls the
  whole run back (deterministic fault injection, live-proven); commit
  failure is terminal and reported explicitly.
- No destructive cleanup in the product (the Phase 4 cleanup of the old
  import was one-time owner-authorized maintenance).
- No ongoing NASA synchronization: `acquire` is explicit, cache-first,
  bounded to ≤2 serial requests, and never invoked by `verify`/`plan`/
  `import`.
- Integrity before writes: snapshot sha256, CSV contract and selection
  validation complete before the DB environment is read.

## 7. Test results (all observed, this pass)

| Suite | Config | Result | Exit |
|---|---|---|---|
| `build/test-db` CTest | Debug, schema-live ON | **7/7 passed** (2.70 s) | 0 |
| `build/release` CTest | Release, defaults + negative package discovery | **6/6 passed** (0.09 s) | 0 |
| `build/integration` CTest | Release, LIVE+SCHEMA ON | **8/8 passed** (2.67 s) | 0 |
| `build/live-db` CTest | Release, LIVE ON | **7/7 passed** (0.11 s) | 0 |
| `kepler_validation_catalog` direct | Release | **1735/1735 checks** | 0 |
| Live second-init refusal | release binary vs populated DB | exit 1, zero changes | 1 (expected) |
| `kepler1007-catalog verify` | offline | pass, checksum matches | 0 |

Database state identical before/after all live suites
(`1/101/101/316/7679/316/0/12/5/3`); zero `K1007-TEST%` fixture residue.
Acceptance matrix P1–P14/N1–N13 from the INIT pass remains valid
(`evidence/phase6-acceptance-matrix.md`); the closeout re-ran every
category above against the final state.

## 8. Remaining limitations

1. **HishaFramework DATETIME workaround (SDK limitation)**: the installed
   SDK 0.2.1-mariadb cannot convert DATETIME result cells (`cell()` fails
   with ConversionFailed; DATETIME maps to ColumnType 5 "Other"). During
   Phase C this required the D-CAST workaround (`CAST(ingested_at AS CHAR)`
   in a read path). After the initialization-only conversion the shipped
   importer reads NO DATETIME cells, so the workaround is no longer on any
   live path — but the SDK limitation itself stands and will matter for
   any future code that reads DATETIME columns (e.g. a future catalog
   update system). Tracked as D-CAST in the decisions register.
2. **Distribution of the pinned snapshot** — RESOLVED 2026-12-15: owner
   approved Option B; the gzip-compressed snapshot is now a committed
   installation artifact (`artifacts/pscomppars-k1007-004.csv.gz`,
   sha256 `6a049dd7…`) with checksum sidecar; offline install procedure in
   `installation-artifacts.md` §2; packaging verified end-to-end
   (`final-report.md` §18).
3. **Restore drill not exercised** — the Phase 4 backup's restorability
   was verified structurally (counts, CREATE TABLE/INSERT inventory,
   completion marker) but not by an actual restore (would require
   creating another database, which is forbidden by the assignment).
4. **5 stars without luminosity** — source `st_lum` not reported; stored
   as NULL + `not_reported` observation (correct semantics, surfaced
   limitation, not a defect).
5. **32 discovery-metadata rejections** (disc_year 19 / disc_facility 10 /
   discoverymethod 3) — owner-approved fail-closed behavior for
   system-scoped discovery facts that disagree across a system's planets.
6. **Multi-star structure** — stellar components are modeled conservatively
   (no invented binary hierarchy); see mapping doc §6.2.

## 9. Files changed

Production code and tests — unchanged in the closeout pass (last changed
during the INIT2 initialization-only conversion; the Phase 3 review found
no obsolete code remaining to remove):

- Modified (tracked): `CMakeLists.txt`, `src/CMakeLists.txt`,
  `tests/CMakeLists.txt`, `tests/test_schema_live.cpp` (D-N23 fixture-scope
  fix only).
- Untracked (new, to be committed with the assignment): `src/catalog/`
  (20 files), `tests/test_catalog.cpp`, `assignments/K1007-004/`.

Closeout-pass changes (documentation/evidence only):

- NEW `assignments/K1007-004/installation-artifacts.md`.
- NEW `assignments/K1007-004/final-acceptance-report.md` (this file).
- NEW `assignments/K1007-004/evidence/pscomppars-k1007-004.meta`
  (durable snapshot-metadata copy).
- NEW evidence: `closeout-db-state.txt`,
  `closeout-second-init-rejection.txt`, `closeout-hygiene.txt`.
- EDIT `assignments/K1007-004/assignment.md` (§10 owner-decisions
  addendum only).
- EDIT `assignments/K1007-004/assignment-progress.md` (closeout register
  CO1–CO44, implementation record, command log #69–#75).
- EDIT `assignments/K1007-004/catalog-mapping-and-selection.md` (§7.2
  installation artifacts reference).
- UNCHANGED: `provider-access-and-scaling.md` (assessed; no new NASA
  access or policy change), `selection-manifest.csv`, all prior evidence,
  all source and test code.

## 10. Git branch, HEAD and working-tree status

- Branch: `master`; HEAD: `96e65445572a11edc1e471cc38d5769f6bba16e1`
  (the accepted K1007-003 baseline; verified, not reset).
- Working tree: 4 modified tracked files (above) + 3 untracked paths
  (`assignments/K1007-004/`, `src/catalog/`, `tests/test_catalog.cpp`);
  `git diff --check` clean; **0 staged files; nothing committed** (per
  assignment). Secret scans (3 patterns over src + assignment folder):
  no matches. No orphan test processes.

## 11. Unresolved owner decisions — RESOLVED 2026-12-15

1. **Snapshot distribution:** RESOLVED — owner approved **Option B**
   (gzip artifact). Executed in the "Snapshot packaging phase"
   (`assignment-progress.md` PK1–PK25; `final-report.md` §18): committed
   artifact `artifacts/pscomppars-k1007-004.csv.gz` (1,085,150 bytes;
   sha256 `6a049dd7…`) + checksum sidecar; offline install verified
   end-to-end from the artifact alone with negative controls.
2. **Pre-init backup SQL:** RESOLVED — per the owner's packaging
   instruction, the backup is **kept locally and excluded from Git**
   (`.gitignore`: `assignments/*/evidence/backup-*.sql`); not deleted.

---

**Closeout verdict:** all closeout requirements CO1–CO44 VERIFIED with
observed evidence; both owner decisions resolved; the Option B packaging
phase (PK1–PK25) completed with all checks green. The implementation is
final and acceptance-ready.
