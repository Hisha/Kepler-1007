# K1007-004 — Assignment Progress

## Assignment

- id: K1007-004
- title: Astronomical Catalog Acquisition and Import
- status: **COMPLETE** — Phases A–D, the owner-directed corrective
  review (INIT1–INIT8), the final closeout pass (CO1–CO44) and the
  owner-approved Option B snapshot packaging phase (PK1–PK25,
  2026-12-15: gzip artifact committed-ready, offline install verified
  end-to-end, acceptance re-run) all done with observed evidence; nothing
  staged or committed, per assignment. No outstanding owner decisions.
- authorized scope: assignment.md sections 2–5 and 9; approval gates section 10.
- baseline commit inspected: `96e6544` (master; worktree clean except the
  owner-provided untracked `assignments/K1007-004/` files)
- authoritative sources: assignment.md; catalog-mapping-and-selection.md;
  provider-access-and-scaling.md; installed SDK 0.2.1-mariadb; existing
  migrations V001–V003.

## Requirements register

| ID | Requirement | Status | Evidence / next action |
|---|---|---|---|
| PRE1 | Read AGENTS.md, assignment.md, HishaFramework skill; record scope | complete | assignment-progress.md; command log #1–#4 |
| PRE2 | Inspect git status/HEAD; do not change repo state; identify owner changes | complete | HEAD `96e6544`, master; only `assignments/K1007-004/` untracked (command log #5) |
| PRE3 | Verify live DB identity and schema read-only (kepler1007, 13 tables, 3 migrations, seeds) | complete | commands #6–#8; all data tables 0 rows |
| PRE4 | Verify installed SDK, CMake, compiler, libcurl discovery | complete | SDK 0.2.1-mariadb at `~/.local/hisha-sdk/0.2.1-mariadb`; g++ 15.2.0; cmake 4.2.3; curl-config 8.18.0 (commands #9–#11) |
| PRE5 | Read provider policy; document compliance gate before any live request | complete | provider-access-and-scaling.md sections 2–6 |
| SEL1 | Query construction test: exact URL, 101-host manifest, RFC 3986 encoding | complete | `tap_query.{hpp,cpp}`; TST1 tests pass (command log #20) |
| SEL2 | Selection test: Kepler-1007 present+eligible; 100 others; no duplicate identities | complete | `selection.{hpp,cpp}`; TST2 tests pass; budget-aware tier assignment fix (command log #19) |
| SEL3 | Rejection/alias test: R1–R7 exercised | complete | `selection.{hpp,cpp}`; TST3 tests pass (R3 fixture corrected: lowercase+trim semantics) |
| IMP1 | Mapping/normalization tests: nulls, units, bounds, malformed values | complete | `normalize.{hpp,cpp}`; TST4 tests pass; snapshot-row indexing fix (command log #18) |
| IMP2 | Import policy: idempotency, no fabricated orbits, FK integrity, D-ORBITS | complete | `importer.{hpp,cpp}`; TST5–TST7 pass; two importer fixes: observation `subject_system_id` resolved at write time; dangling `obs_rows` pointer eliminated (command log #18) |
| POL1 | Provider tests: retry, backoff, jitter, Retry-After, 429/503, timeouts, size caps | complete | `http_fetch.{hpp,cpp}` (injected transport/sleeper/jitter); POL tests pass |
| POL2 | Cache/resume/checksum tests: TTL, atomic write, checksum mismatch | complete | `snapshot.{hpp,cpp}`; POL tests pass; CSV delimiter double-consumption bug fixed (command log #18) |
| TST | Deterministic tests TST1–TST7 pass without network/live DB | complete | `tests/test_catalog.cpp` (1707 checks) via CTest `kepler_validation_catalog`; Debug 6/6 + Release 6/6 (command log #20–#22) |
| LIVE1 | Pre-import counts recorded | complete | `evidence/live1-pre-import-counts.txt`: identity kepler1007, 13 tables, 3 migrations, seeds 12/5, all data tables 0 (command log #23) |
| LIVE2 | 101-system import verified in kepler1007 | complete | `evidence/live2-import.txt` + `live5-preservation.txt`: 101 systems / 101 catalog ids / 315 bodies (101 stars + 214 planets) / 7556 observations / 315 provenance; Kepler-1007 = star + "Kepler-1007 b"; 0 FK orphans; orbits=0 (D-ORBITS); 151 fail-closed property rejections logged (command log #28) |
| LIVE3 | Re-import idempotency (zero duplicates) | complete | `evidence/live3-reimport.txt`: created=0, unchanged 101/101/315/315/7556, 0 conflicts; post-reimport duplicate-content checks all 0; first attempt exposed SDK DATETIME cell bug #8, fixed + regression-tested (command log #29–#31) |
| LIVE4 | Interrupted/resume scenario verified | complete | `evidence/live4-interrupt.txt` + `live2-import.txt`: `FAULT_AFTER=100` → exit 1, zero residual rows (all-or-nothing rollback); seeds/migrations unchanged; resume import committed cleanly (command log #27–#28) |
| LIVE5 | Preexisting-data preservation + referential integrity | complete | `evidence/live5-preservation.txt`: seeds 12/5 + 3 migrations unchanged (checksums verified); 9 FK/orphan checks all 0; DB state identical after the full opt-in K1007-003 suite; zero K1007-TEST fixture residue (command log #32–#33) |
| LIVE6 | Debug+Release rebuild, full CTest, opt-in integration tests | complete | Debug 6/6 + Release 6/6 (catalog suite 1710/1710 after bug #8 fix); opt-in `build/integration` 8/8 incl. `kepler_live_db_acceptance` + `kepler_schema_live_integration` (190 checks) after decision D-N23 (command log #30, #33) |
| HYG | Hygiene: no HishaFramework/V001–V003 changes, no secrets, `git diff --check` | complete | `evidence/phase-d-hygiene.txt`: HEAD `96e6544` master, nothing staged/committed; diff --check clean; password/user/generic secret scans no matches; evidence credential-free; no HishaFramework or V001–V003 changes; Phase C probe artifacts removed (command log #34–#36) |
| DOC | assignment-progress.md current; evidence/ populated; final report per §9 | complete | this file (Phases A–D, decisions D-DEP…D-N23, command log #1–#36); 9 evidence files; final report delivered in conversation per assignment.md §9 |

## Decisions

- **D-DEP**: `libcurl` via `find_package(CURL)` for HTTPS acquisition only
  (verified working with CMake 4.2.3); all database access remains
  HishaFramework-only.
- **D-TABLE**: source = `pscomppars` (confirmed), one row per planet, with
  `*_reflink` provenance columns.
- **D-ORBITS**: no rows written to `orbits` (NOT NULL inclination/node/omega/
  epoch/mu cannot be honestly filled from the archive; fabrication forbidden).
  Observed orbital quantities preserved as `catalog_observations`.
- **D-POSITION**: `systems.position_*` stay NULL + `position_quality`
  'unknown'; `is_origin=0` for all bodies (no reference position measured).
- **D-IDENTITY**: planet `local_designation` = full source `pl_name`
  (53/6477 rows use `.01`-style designations); star body matched by
  `(system_id, type_key='star')` with NULL designation (MariaDB unique key
  permits multiple NULLs, verified); `membership_status='candidate'` for all
  imported bodies (assignment section 2).
- **D-ERRSIGN**: `err1` = positive (upper) 1σ, `err2` = negative (lower) 1σ
  (verified table-wide 2026-12-14: 0 exceptions among non-null values).
  `err1` stored as the observation `uncertainty_double` (kind 'sigma');
  asymmetric `err2` preserved as an extra reported observation row
  `<column>_err2`.
- **D-CONSTRAINTS**: `pl_orbtper` is full BJD (range ~2.44e6–2.46e6);
  conversion factors are read from seeded `game_constants` at import time
  (fail closed if missing).
- **D-TX**: import writes all selected systems in ONE all-or-nothing
  transaction; `ingest_batch` = audit metadata only (`k1007-004-<snapshot-ts>`),
  excluded from idempotency comparison.
- **D-CLI**: `kepler1007-catalog acquire|verify|plan|import`; import requires
  the explicit `--import` flag AND verified DB identity
  (`SELECT DATABASE()` = `kepler1007`) before any write (IMP6).
- **D-SHA256**: catalog-local header-only SHA-256 with NIST test vectors
  (avoids touching K1007-003 code).
- **D-REVISION**: later-snapshot imports out of scope (assignment section 2);
  existing rows are never modified: identical content → unchanged; differing
  content → conflict report + skip.
- **D-CAST** (Phase C): the installed SDK 0.2.1 cannot convert DATETIME
  result cells (`MariaResult::cell()` fails with ConversionFailed
  "Unsupported result type"; DATETIME maps to ColumnType 5 "Other"). The
  `body_provenance` existing-row lookup therefore projects
  `CAST(ingested_at AS CHAR)`; comparison semantics are preserved because
  `datetime_text_equal` tolerates DATETIME(6) fractional rendering and
  `ingest_at` is snapshot-derived (deterministic per snapshot). Regression
  guard: TST7 asserts every `FROM body_provenance` SELECT uses the CAST.
- **D-N23** (Phase C): the K1007-003 opt-in live schema test's N23 residue
  checks were written when an empty DB was guaranteed after cleanup. They now
  assert zero residue WITHIN the test's own `K1007-TEST-%` fixture scope
  (matching the cleanup scope; strengthened from 12 to 13 assertions, adding
  `system_catalog_ids`), so legitimately imported K1007-004 catalog data is
  not mistaken for residue. Scope note: this edits `tests/test_schema_live.cpp`
  (a K1007-003 test file, not a migration or V001–V003 SQL); it is a
  compatibility fix required by sharing the `kepler1007` dev database, and
  the test's fixture-scoped cleanup semantics are unchanged.
- Importer architecture: narrow `ICatalogConnection` interface (execute/query/
  begin/commit/rollback) + `SdkCatalogConnection` adapter over the SDK
  `IConnection`/`Transaction`; fault injection for LIVE5 via bounded
  `KEPLER_CATALOG_IMPORT_FAULT_AFTER=<n>` hook (fires once, then exits the
  run deterministically); deterministic tests use the pure `plan_*` helpers
  + a `FakeCatalogConnection`.

## Current state

- Phase A complete: both design documents written; provider gate documented.
- **Phase B complete (verified by execution):**
  - All `src/catalog/` modules written: `sha256.hpp`, `tap_query.{hpp,cpp}`,
    `csv_parser.{hpp,cpp}`, `snapshot.{hpp,cpp}`, `http_fetch.{hpp,cpp}`,
    `selection.{hpp,cpp}`, `normalize.{hpp,cpp}`, `importer.{hpp,cpp}`,
    `sdk_connection.{hpp,cpp}`, `manifest.{hpp,cpp}`, `catalog_tool.cpp`.
  - CMake wiring: root `find_package(CURL REQUIRED)`; `kepler1007-catalog`
    target; `kepler_validation_catalog` test (9 catalog sources, TIMEOUT 60).
  - `tests/test_catalog.cpp`: 1707 checks covering TST1–TST7 + POL/POL2 +
    unit-conversion + comparison helpers; fully deterministic (no network,
    no live DB; fake connection + injected transport/sleeper/jitter).
  - Debug: clean build (no warnings), CTest **6/6 passed** (0.24 s).
  - Release: clean build (no warnings), CTest **6/6 passed** (0.15 s),
    including the negative package-discovery check (T3).
  - `git diff --check` clean; no orphan test processes; CLI usage/error
    contract verified on the Release binary (unified
    `kepler1007-catalog: <error>` pattern, exit 1).
- Bugs found and fixed during verification (all reproduced by tests first):
  1. CSV parser delimiter double-consumption (unquoted-field loop ate the
     `,` terminator) — fixed, probe-verified.
  2. `utc_timestamp_to_datetime` assumed 17-char stamps; format is 16-char
     `YYYYMMDDTHHMMSSZ` — fixed (now builds directly from validated digits).
  3. Selection tier assignment ignored the target budget (could over-assign
     for small targets / underflow `remaining_slots`) — fixed; production
     (target 101) and tier tests unaffected.
  4. `normalize.cpp` indexed a positionally-built row list with the
     snapshot row index — fixed with direct snapshot lookup, bounds check
     and hostname membership verification (fail closed).
  5. Importer wrote observation `subject_system_id` from the plan-time slot
     (`-1` for newly created systems) instead of the resolved id — fixed
     (would have violated the FK in a real DB).
  6. Importer held pointers into a block-scoped `rows` vector after its
     destruction (dangling-pointer UB → false conflicts, crash) — fixed by
     hoisting the vector (`obs_rows`).
  7. Test fixture gap: uncertainty row stored kind 'none' with a value;
     corrected to 'sigma' (what the importer stores, D-ERRSIGN).
- Live DB identity confirmed (PRE3); as of end of Phase B no DB writes had
  been performed by this assignment (superseded by Phase C below).
- Command log entries 18–22 record the fixes and the verification runs.
- NOTE (transparency): the register file was regenerated in full during
  Phase B to fold in the Phase B decisions and log entries; the earlier
  Phase A content (requirements PRE1–PRE5, SEL/POL/IMP/TST/LIVE/HYG
  register, decisions D-DEP…D-REVISION, command log #1–#14) is preserved
  above in reconstructed form. No assignment evidence files were affected.
- **Phase C complete (verified by execution against the live provider and
  live `kepler1007` MariaDB):**
  - LIVE1 baseline recorded (`evidence/live1-pre-import-counts.txt`).
  - Acquisition: exactly 2 serial requests (within the 2-per-run budget);
    precount 6477 = snapshot rows 6477 (no drift); snapshot cached at
    `build/catalog-cache/pscomppars-k1007-004.csv` (Git-ignored), sha256
    `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`,
    retrieved=20261214T211546Z (`evidence/acquisition-run.txt`). The earlier
    soft Cloudflare 403 concern did not recur; no evasion measures were
    needed or attempted.
  - `verify` + `plan`: 101 systems selected (Kepler-1007 in reserved slot
    0), 241 rejections logged (`selection-manifest.csv`,
    `evidence/selection-rejections.csv`).
  - Import dry-run: zero writes; DB unchanged after (`evidence/
    import-dryrun.txt`); planned 101 systems / 315 bodies / 315 provenance /
    7556 observations, 0 conflicts, 151 fail-closed property rejections.
  - LIVE4 interruption: `KEPLER_CATALOG_IMPORT_FAULT_AFTER=100` → exit 1
    with the fault message; all data tables still 0 rows afterward
    (all-or-nothing rollback) (`evidence/live4-interrupt.txt`).
  - LIVE2 real import committed: 101 systems, 101 catalog ids, 315 bodies
    (101 stars + 214 planets), 7556 observations, 315 provenance, 0 orbits,
    0 conflicts, 151 property rejections; Kepler-1007 = system_id 86 with
    star + "Kepler-1007 b"; all 6 FK orphan checks 0
    (`evidence/live2-import.txt`).
  - LIVE3 re-import: first attempt failed with SDK error "result cell read
    failed: code=14 ... Unsupported result type" before any write (DB
    confirmed untouched). Root cause identified empirically with an
    ephemeral probe against live data: the SDK cannot convert DATETIME
    result cells; only `body_provenance.ingested_at DATETIME(6)` is affected
    (first import never exercised this path — all lookups returned empty
    sets). Fixed per D-CAST + regression-tested (catalog suite 1707 → 1710
    checks, Debug + Release CTest 6/6). Retry passed: created=0,
    unchanged 101/101/315/315/7556, 0 conflicts; five duplicate-content
    checks all 0 (`evidence/live3-reimport.txt`).
  - LIVE5: seeds 12/5 + 3 migrations unchanged (checksum prefixes verified);
    9 FK/orphan checks all 0; state identical after the full opt-in
    K1007-003 suite; zero K1007-TEST fixture residue
    (`evidence/live5-preservation.txt`).
  - LIVE6: opt-in `build/integration` configured with both live tests;
    `kepler_schema_live_integration` initially failed 5 N23 residue checks
    whose global `COUNT(*)=0` predicates predate the catalog import (the
    test's own cleanup is fixture-scoped and worked; displayed values
    101/315/7556/1/315 were exactly the legitimate import). Fixed per
    D-N23; full suite then 8/8 passed.
  - Bugs found in Phase C: #8 SDK DATETIME cell conversion failure (fix +
    regression test above); #9 stale global residue predicates in
    `test_schema_live.cpp` N23 (D-N23).
  - Command log entries 23–33 record the Phase C runs.

## Corrective review (owner-directed, 2026-12-14)

Owner follow-up after Phase D review. Scope: targeted corrections only —
do NOT restart the assignment, do NOT replace the existing implementation,
do NOT touch the imported 101-system dataset. **Stop for owner approval
before any operation that would change the existing imported dataset.**

### Corrective-review requirements register

| ID | Requirement | Status | Evidence / next action |
|---|---|---|---|
| CR1 | Task 1 — R4 fix: stop rejecting legitimate stellar-component hostnames (23 observed `planet_suffix_as_hostname` rejections incl. `16 Cyg B`, `55 Cnc B`, `GJ 667 C`, `XO-2 N/S`); capitalization alone is NOT sufficient; keep safeguards vs identity collisions and misclassified planetary designations; deterministic regression tests (legitimate components, true planet suffixes, ambiguous identities, R1–R7 unchanged); document reasoning | **done** | evidence-based R4 in `src/catalog/selection.cpp` (shape check + planet-designation evidence: hostname appears as a `pl_name` OR lower-case final token); reasoning in `catalog-mapping-and-selection.md` §4.2; regression tests in `tests/test_catalog.cpp` (lower-case suffix rejected; upper-case components accepted incl. `55 Cnc`/`55 Cnc B` ambiguity; upper-case hostname that appears as a `pl_name` rejected); catalog suite 1737/1737 |
| CR2 | Task 2 — `evidence/property-rejection-analysis.md`: total, counts by source column, counts by rejection reason, representative source values, Kepler-1007 membership check, availability of original values in cached snapshot / `catalog_observations`, per-category legitimacy (valid validation vs data loss), recommended corrective action; no validation weakening; fix implementation defects + regression tests; preserve source values/provenance where schema permits | **done** | `evidence/property-rejection-analysis.md` written (151 → 32; full breakdown + representative values + per-category recommendations). Code fixes: st_lum log₁₀ bounds/conversion, pl_orbper bound, double-rejection removal (single `emit_numeric` site, reason preserved); dedup + negative-st_lum regressions added |
| CR3 | Task 3 — `evidence/selection-impact-analysis.md`: recompute selection with corrected R4; original vs proposed systems, added/removed, planet-count changes, tier changes, Kepler-1007 effect, original-manifest reproducibility; do NOT replace the existing manifest or modify the DB if the set changes; proposed replacement kept separately for owner review; never delete/replace/overwrite the 101 imported systems | **done** | `evidence/selection-impact-analysis.md` written. Result: set CHANGES — 3 added (16 Cyg B, 55 Cnc B → A; CD-35 2722 B → D), 3 removed (CFHTWIR-Oph 98 A, CHXR 73, CI Tau), 2 tier demotions (BD+05 4868 A, BD-14 3065 A A→D), planets 214→215, Kepler-1007 unchanged. Original manifest preserved (`5f88f7fc…` re-verified); proposed kept as `evidence/proposed-selection-manifest.csv` (`23c181ec…`) + `evidence/proposed-selection-rejections.csv`; **no DB change, no live import** |
| CR4 | Task 4 — verification: Debug+Release builds, deterministic regression tests; R1–R7 behavior, deterministic selection, exactly 101 proposed systems, Kepler-1007 inclusion, all confirmed planets of selected systems, importer idempotency, no fabricated orbits, no weakening of provider-compliance safeguards, no HishaFramework/migration modifications; cached catalog data only; **no live DB import if the proposed manifest differs from the imported one** | **done** | Debug CTest 6/6 (catalog suite 1737/1737); Release CTest 6/6; determinism: `plan` run twice → byte-identical (manifest `23c181ec…`, rejections `15e8fb49…`), harness == tool; exactly 101 proposed systems; Kepler-1007 slot 0; all 101 systems carry every snapshot planet row (101/101); pre-fix harness reproduces original manifest EXACTLY; importer code untouched (idempotency evidence = LIVE3, command #31, still valid); no orbits rows written (D-ORBITS unchanged); acquisition/policy code untouched; no HishaFramework/migration modifications. Cached data only — no NASA contact. **No live import executed** (manifest differs) |
| CR5 | Task 5 — docs: update this file (investigation, changes, test results, outstanding decisions); preserve all existing evidence; no staging/commits; final report covering: R4 root cause/correction; 151-rejection breakdown; importer defects found/fixed; original vs proposed counts; DB-change need; Debug/Release results; files modified/created; decisions needing owner approval | **done** | this file + `catalog-mapping-and-selection.md` (§4.2 R4, §5.4/§8 st_lum log₁₀ + corrective-review note) updated; all prior evidence preserved; final report delivered in conversation; owner decisions listed under "Outstanding owner decisions" below |

### Corrective-review investigation findings (before any code change)

- **R4 / stellar components (CR1)**: all 23 rejected classes are genuine
  stellar-component designations — final token is a single UPPERCASE letter,
  `sy_snum >= 2`, planets named `<host> <lowercase letter>` (e.g.
  `GJ 667 C` → `GJ 667 C b…g`; `XO-2 N`/`XO-2 S` are the two stellar
  components of XO-2). Snapshot-wide cross-checks (cached snapshot,
  6477 rows / 4868 classes): **zero** hostnames end in a lowercase
  single-letter token; **zero** `pl_name`s end in an uppercase single
  letter; **zero** hostname==pl_name collisions; exactly one rejected class
  (`55 Cnc B`) has its base (`55 Cnc`) as a distinct hostname, and no
  planet of `55 Cnc` is named `55 Cnc B`.
- **151 property rejections (CR2)** — the full list was never persisted
  (tool prints at most 20; `import-dryrun.txt` truncated). Offline
  reproduction via a harness over the pure sources (no DB) is in progress.
  Findings so far:
  - `st_lum` is **log10(L/L☉)**, not linear solar luminosity: 3371/6147
    non-empty values are negative (min −6.09); Stefan–Boltzmann consistency
    test over 6138 rows gives median |st_lum − SB| = 0.028 dex under the
    log10 hypothesis vs 0.863 under the linear hypothesis. The registered
    bound `lo=0` therefore wrongly rejects every negative value, and the
    body conversion `st_lum × solar_luminosity_w` (mapping §8) is
    semantically wrong for the accepted values too.
  - `pl_orbper` upper bound 1e8 d rejects exactly one row: COCONUTS-2 b,
    4.02e8 d (~1.1 Myr), a real directly-imaged wide companion
    (`pl_orbsmax` 7506 AU, Imaging, 2021). Bound too tight.
  - `disc_year`/`disc_facility`/`discoverymethod` are **per-planet** facts
    in the source (380/198 hostnames table-wide vary), while the mapping
    models them system-scoped; the consistency check rejects the property
    fail-closed for systems whose planets disagree (e.g. `14 Her`:
    2002/Keck vs 2021/Multiple Observatories).
  - **Double-rejection defect**: several rejection sites reject twice for
    one property — an explicit pre-check plus `emit_numeric` (which rejects
    every `!ok` value again). Visible in `import-dryrun.txt` (each
    `st_lum` host listed twice; `14 Her disc_year` twice with different
    reason strings). Inflates the 151 count and mislabels reasons.
- Selection impact (CR3) must be computed after the R4 fix; the 23
  newly-eligible classes can change tier membership.

### Corrective-review implementation results (2026-12-14)

Code changes (all in untracked `src/catalog/`, `tests/`, assignment docs —
importer, acquisition/policy, SDK-connection and migration code untouched):

1. **R4 evidence-based rule** (`src/catalog/selection.cpp`, `selection.hpp`):
   shape check retained (last token a single ASCII letter b–z) but
   rejection now requires planet-designation evidence — (a) the hostname
   appears somewhere in the snapshot as a `pl_name` (direct identity
   evidence), or (b) the final token is lower-case (planet convention).
   Upper-case final token without a `pl_name` collision = stellar-component
   convention → accepted. New `FinalTokenShape` enum replaces
   `ends_with_planet_suffix`; reason string kept, detail states the
   evidence. Documented fail-open: an upper-case misclassified planet
   designation is undetectable from the data.
2. **st_lum is log₁₀(L/L☉)** (`src/catalog/normalize.cpp/.hpp`): bounds
   corrected to [−20, 20]; `st_lumerr` tightened to ±40 dex; body
   conversion `10^st_lum × solar_luminosity_w` via new
   `convert_log10_luminosity_to_w` (linear converter removed); raw value +
   unit still preserved verbatim in observations.
3. **pl_orbper bound** widened 1e8 → 1e12 d (err1/err2 too) for genuine
   wide-imaging companions (COCONUTS-2 b: 4.02e8 d, published 2021).
4. **Double-rejection fix**: all redundant explicit pre-check rejects
   removed (st_mass/st_rad/st_lum/st_teff, pl_bmasse/pl_rade, sy_snum/
   sy_pnum/ra/dec/sy_dist/sy_plx/disc_year/st_met consistency, st_met);
   `emit_numeric` is the single rejection site; for `consistent()`-produced
   invalid values the reason stays `inconsistent_system_parameter` (no
   longer mislabelled `malformed_number`). Validation strength unchanged.
5. **Tests** (`tests/test_catalog.cpp`): R4 block expanded (lower-case
   suffix still rejected; upper-case components accepted incl. the
   `55 Cnc`/`55 Cnc B` base-name ambiguity; upper-case hostname appearing
   as a `pl_name` rejected); bounds edge cases for st_lum/pl_orbper;
   log₁₀ luminosity conversion unit tests; negative-st_lum end-to-end
   regression (value, conversion, raw preservation); exactly-one-rejection
   dedup regressions (malformed + inconsistent); reason-preservation
   check. Suite: **1737/1737 checks** (was 1710).
6. **Docs**: `catalog-mapping-and-selection.md` §4.2 (R4 rule + rationale,
   incl. removal of the stale "defensive — 0 observed" claim), §5.4 and §8
   (st_lum log₁₀ conversion + corrective-review note with the SB evidence).

Verification (commands #37–#45 below): offline harness over the pinned
snapshot reproduces the pre-fix state EXACTLY (101 systems, 151 property
rejections, 241 selection rejections, original manifest byte-equivalent);
post-fix state 101/32/218; Debug + Release CTest 6/6 each; determinism
byte-identical across repeated `plan` runs; tool and harness agree; all
101 proposed systems carry every snapshot planet row.

### Outstanding owner decisions (blocking further action)

1. **DB correction** (requires explicit approval — changes the imported
   dataset): `luminosity_w` is wrong for all imported stars with
   0 < st_lum ≤ 3.8 (45 of 101; proposed set: 46) due to the linear
   conversion defect. Correction requires a re-import (new ingest batch
   per D-REVISION; existing rows are never modified in place).
2. **Selection-set change** (requires explicit approval): the proposed
   manifest differs from the imported one (3 swaps + 2 tier demotions;
   `evidence/selection-impact-analysis.md`). Owner choice: keep the
   imported 101, or adopt the proposed manifest via a new import batch.
3. **disc_year/disc_facility/discoverymethod conflicts (32 rejections)**:
   correct fail-closed behavior for the system-scoped model. Owner choice:
   (a) keep fail-closed (recommended), (b) deterministic
   first-discovery adoption rule, or (c) per-planet observation rows
   (schema change). No unilateral change made.

## Initialization-only conversion and fresh import (owner-approved, 2026-12-14)

Owner decisions superseding the outstanding-decision list above:

1. The importer is a **one-time server initialization tool**. NO catalog
   updating, revision reconciliation, ongoing sync, scheduled imports, or
   incremental imports. A future update system is a separate future
   assignment. (Decision D-REVISION is void.)
2. Adopt the corrected/proposed selection manifest
   (`evidence/proposed-selection-manifest.csv`, sha256 `23c181ec…`) as
   the **final** manifest: 101 systems / 101 host stars / 215 confirmed
   planets, incl. Kepler-1007 + Kepler-1007 b (3 swaps, 2 tier demotions
   per `evidence/selection-impact-analysis.md`).
3. The 32 discovery-metadata rejections (disc_year 19 / disc_facility 10 /
   discoverymethod 3) remain **fail-closed** (option (a) of the outstanding
   decision 3).
4. The existing DB content (original 101-system import, source_id 14,
   batch `k1007-004-20261214T211546Z`) is authorized for controlled
   removal (Phases 3–4) so the corrected initializer can be tested against
   a clean catalog.

### Requirements register (owner-approved phases 1–8)

| ID | Requirement | Status | Evidence / next action |
|---|---|---|---|
| INIT1 | Phase 1 — finalize the corrected manifest from the pinned snapshot (NO new NASA requests): retain/verify the corrections (R4 stellar-component hostnames, st_lum log10 + conversion, unit conversions, long-period orbits, single-rejection dedup; provenance/uncertainties/unknowns preserved; fail-closed on bad data; the 32 discovery-metadata rejections preserved). Regenerate the final `selection-manifest.csv` via `plan`; verify it equals the adopted proposed manifest (`23c181ec…`) and the counts 101 systems / 101 host stars / 215 planets incl. Kepler-1007 b. No hardcoded counts in production logic. Preserve the original manifest + rejection ledger in evidence/ before replacement. | **done** | `plan` re-run offline over the pinned snapshot (cache hit, zero network): final manifest byte-identical to the adopted proposal (`23c181ec…`, `cmp` clean), rejections `15e8fb49…`; 101 systems / 215 planets, no duplicate hostnames; Kepler-1007 slot 0 with 1 planet; every selected system carries every snapshot planet row (0 mismatches vs the 6477-row snapshot); originals preserved as `evidence/original-selection-manifest.csv` (`5f88f7fc…`) + `evidence/original-selection-rejections.csv` (`0551ac20…`); no result counts hardcoded in production code (only the selection target 101, an owner-approved input) |
| INIT2 | Phase 2 — initialization-only importer: pre-write verification (DB exactly `kepler1007`; migrations installed AND valid vs the repo migration files; schema + seed data present; catalog tables EMPTY; nothing overwritten; snapshot + manifest valid). Refuse with a clear diagnostic if the catalog is populated. Second init must fail safely: nonzero exit, "already initialized", zero changes. Single transaction; failure before commit leaves no partial records. No destructive cleanup in the importer. Remove the (now void) revision-reconciliation machinery. Investigate/report if SDK/transaction contracts prevent atomicity. | **done** | See "INIT2 implementation record" below |
| INIT3 | Phase 3 — read-only DB preflight BEFORE any destructive op: identity; V001–V003 checksums; 13-table schema; 12 constants + 5 body types; catalog record inventory; identify ALL previous K1007-004 import records (source_id 14 / batch `k1007-004-20261214T211546Z` / ingested_at `2026-12-14 21:15:46`); FK/dependents inspection; confirm no unrelated records affected; record exact tables/counts. STOP for owner review if ownership is ambiguous. | **done** | `evidence/phase3-preflight-inventory.txt`: identity `kepler1007` (MariaDB 11.8.6); 13 tables; V001–V003 checksums match repo files exactly; seeds 12 constants / 5 body types; exact counts 1/101/101/315/7556/315/0/0/0/0; ALL catalog rows trace to source_id 14 + batch `k1007-004-20261214T211546Z` + ingested_at `2026-12-14 21:15:46` (single groups); 0 orphans in all 5 ownership checks; FK graph + FK-safe cleanup order recorded; generation_runs/simulation_clock/asteroid_field_properties empty. **Ownership unambiguous — no owner STOP required** |
| INIT4 | Phase 4 — complete restorable backup FIRST (verify restorability; record location/size/checksum; preserve outside the cleanup target); FK-safe cleanup of ONLY previous K1007-004 records, in a transaction where supported; NO drop DB/schema, NO migration/constant/body_type changes, NO FK enforcement disabling; verify post-cleanup state. One-time maintenance — NOT incorporated into the importer. | **done** | Backup `evidence/backup-kepler1007-preinit-20261215T001942Z.sql` (2000494 bytes, sha256 `45bacb14…`, 13 CREATE TABLE + 8409 INSERTs, per-table counts match DB exactly, 'Dump completed' marker; preserved outside cleanup target). Cleanup script `evidence/phase4-cleanup.sql` with fail-safe IF-guards (canary-proven: violated guard → ERROR 1242, client aborts exit 1 before COMMIT, auto-rollback with zero residue); executed `CLEANUP-COMMITTED` exit 0; post-cleanup: all 6 catalog tables + orbits/asteroid_field_properties/generation_runs/simulation_clock = 0, seeds 12/5 intact, schema_migrations 3 with checksums still matching repo, 0 orphans. Evidence `evidence/phase4-cleanup-result.txt`. Limitation: true restore drill not exercised (would require creating/dropping another DB, forbidden). |
| INIT5 | Phase 5 — fresh init against the cleaned catalog via the same pinned snapshot + final manifest: dry-run first, then the real import; expected 101 systems / 101 stars / 215 planets / 316 bodies; verify Kepler-1007 luminosity (st_lum −0.56838 → 10^−0.56838 × 3.828e26 W); no fabricated values; incomplete orbits not game-ready (orbits stay empty per D-ORBITS). Live second-init rejection + fault-injection interruption re-verified on the clean-then-initialized DB. | **done** | `evidence/phase5-fresh-init.txt` (293 lines): dry-run exit 0 (101/101/316/316/7679 planned, 32 fail-closed rejections); fault injection (N=150, mid-transaction) exit 1 with verified zero-residue rollback; real import exit 0 committed (source_id 100001; 101 systems / 101 stars / 215 planets / 316 bodies / 316 provenance / 7679 observations / orbits 0); Kepler-1007 star luminosity_w = 1.0341699853192744e26 W **exactly** = POW(10, −0.56838)×3.828e26 (independent SQL cross-check); st_lum obs 7834 + st_lum_err2 obs 7835 per D-ERRSIGN (old missing-st_lum defect fixed); positions all NULL; single batch; pinned snapshot (zero network); second init refused exit 1 "already initialized" with all 6 tables + counts, post-run counts identical (zero changes, no transaction opened) |
| INIT6 | Phase 6 — acceptance: 14 required positive + 13 required negative tests (incl. wrong DB identity, missing schema/migrations/seeds, existing catalog data, checksum mismatch, incomplete manifest, duplicates, invalid measurements, transaction failure, interrupted import, second-init rejection). Deterministic fault injection; no automatic clearing of partial DBs. Debug+Release builds, full CTest, opt-in live MariaDB tests, K1007-001..003 regressions, provider/cache/HTTP mock tests, integrity checks, git hygiene/secret scans. Do not weaken tests; document changed tests. | **done** | `evidence/phase6-acceptance-matrix.md` (P1–P14 + N1–N13 mapped to concrete tests/live evidence) + `evidence/phase6-hygiene.txt`: all 4 build dirs rebuilt clean; Debug 7/7, Release 6/6, integration 8/8, live-db 7/7, catalog suite 1735/1735; live acceptance `database=kepler1007` exit 0; post-test prod DB unchanged (no residue); no test weakened (changed tests documented in INIT2 record); §6 item 3 substitution documented (re-import = second-init refusal per owner directive); hygiene: .local ignored/untracked, no secrets, diff --check clean, backup checksum intact, no orphan Kepler processes |
| INIT7 | Phase 7 — documentation: assignment-progress.md; catalog-mapping-and-selection.md; provider doc if needed; final selection-manifest.csv; all evidence. Document the lifecycle: DB creation → migrations → initial NASA import → verification → server operation; future updates out of scope. | **done** | `catalog-mapping-and-selection.md`: §7 rewritten as the initialization-only policy (preflight-before-begin, INSERT-only, second-init refusal, no destructive cleanup; supersedes the upsert/conflict/unchanged + D-REVISION text), new §7.1 server lifecycle (DB creation → migrations → initial NASA import → verification → server operation; future updates out of scope), §9 verification mapping updated to Phase 3–6 evidence with historical note for pre-conversion live evidence, stale idempotency/upsert references in §5.3/§5.5/§5.6/§6.4 cleaned; provider doc reviewed — acquisition-scoped, no changes needed; final `selection-manifest.csv` re-verified byte-identical to the adopted proposal (`23c181ec…`, 101 systems) with final rejection ledger `15e8fb49…` and originals preserved (`5f88f7fc…`/`0551ac20…`); all 22 evidence files inventoried in place |
| INIT8 | Phase 8 — final report (17 listed items). Do NOT stage/commit. Do NOT begin K1007-005. | **done** | `final-report.md` written: all 17 sections — repo state (master/96e6544, nothing staged), provider policy findings, pinned snapshot (`0ce2537e…`, 6477 rows), selection method, manifest (`23c181ec…`, 101 systems/215 planets), live import counts (8,514 inserted; 0 updates/skips; 32+218 fail-closed rejections), rerun = second-init refusal (exact result), integrity/baseline, backup+cleanup record (with restore-drill limitation), all test configs green, P1–P14/N1–N13 matrix, file changes, scaling risks, no blocked cases, lifecycle/future scope, evidence inventory + reproduction. Observed vs estimate clearly separated. |

Execution order: INIT1 → INIT2 → (build/test gates) → INIT3 → INIT4 →
INIT5 → INIT6 → INIT7 → INIT8. Each destructive step is gated on the
preceding evidence; STOP conditions per INIT3.

### INIT2 implementation record (initialization-only conversion)

Code changes (all unstaged; nothing committed):

- `src/catalog/importer.hpp` / `importer.cpp` — rewritten as a
  one-time initialization engine:
  - Preflight (6 checks) now runs BEFORE `begin()` in both modes:
    (1) connected database identity `kepler1007`; (2) 13 schema tables;
    (3) migration validity — `schema_migrations` history must match the
    expected set (version + name + SHA-256 of the migration file's exact
    bytes) exactly, fail-closed on missing row / name mismatch / checksum
    mismatch / extra rows / empty expected set; (4) `star`+`planet` body
    types seeded; (5) the 5 conversion constants seeded and valid;
    (6) the 7 catalog tables EMPTY (`catalog_sources`, `systems`,
    `system_catalog_ids`, `celestial_bodies`, `catalog_observations`,
    `body_provenance`, `orbits`) — any populated table refuses with
    "already initialized" naming each populated table and its row count.
    `asteroid_field_properties`/`generation_runs`/`simulation_clock` are
    deliberately not part of the contract (the pipeline never touches them).
  - All revision-reconciliation machinery removed: no upsert_source
    (source row is INSERT-only), no resolve/compare read phase, no
    unchanged/conflict counters, no conflict-skip, no content keys, no
    `body_row_matches`/`observation_row_matches`/`optional_*_equal`.
    `ImportCounts` now carries only `*_created`; `ImportReport.conflicts`
    removed. INSERT-only statements; any failure inside the transaction
    rolls the whole run back (no partial records); commit failure is final
    (never rolled back after a commit attempt).
  - `ImportOptions.expected_migrations` (new `ExpectedMigration` struct)
    carries the tool-layer-computed migration contract.
- `src/catalog/catalog_tool.cpp` — `cmd_import` computes the expected
  migration set from `migrations/` via the existing
  `kepler::db::discover_migration_files` + `sha256_file_hex` (fail-closed
  BEFORE any connection), passes it into `ImportOptions`, prints the new
  created-only report; usage/header text updated for the one-time
  initialization contract.
- `src/CMakeLists.txt`, `tests/CMakeLists.txt` — `db/migration_runner.cpp`
  (SDK-free) added to `kepler1007-catalog` and `kepler_validation_catalog`
  so discovery/checksum semantics are shared, not duplicated.

Changed/rewritten tests (documented per INIT6; no test weakened):

- `tests/test_catalog.cpp`:
  - `FakeCatalogConnection`: read-phase lookup branches removed (the
    importer issues no catalog reads any more); new dispatch for the
    per-table `COUNT(*)` preflight queries (counted from fake state;
    `orbits` via an explicit knob), `schema_migrations` row serving
    (corruptible), `fail_query_after` preflight-failure injection.
  - `test_importer_full_then_idempotent` →
    `test_importer_init_then_second_init_refused` (idempotency replaced by
    the owner-mandated second-init refusal: nonzero result, "already
    initialized", zero inserts, no transaction opened, no duplicate rows).
  - `test_importer_conflict_skip` + `test_importer_observation_conflict`
    (conflict semantics void) → `test_importer_populated_catalog_refusal`
    (seeded source / seeded system / orphan orbit row each refuse with the
    table named, zero writes, no transaction).
  - New `test_importer_migration_guard` (empty expected set, no rows
    installed, missing version row, name mismatch, checksum mismatch,
    extra history row — each refuses before any transaction).
  - `test_importer_fault_and_rollback`: write-failure case now fails at
    the first INSERT inside the transaction (rollback 1); new preflight
    query-failure case (zero writes, zero transaction activity); fault-
    after-N and commit-final cases unchanged.
  - `test_importer_identity_guard`: guards now assert zero transaction
    activity (preflight precedes begin); the void source-collision case
    removed (covered by populated-catalog refusal instead).
  - `test_importer_pure_helpers`: removed the deleted comparison-helper
    tests; kept quality/int64/uncertainty-kind/unit-constants checks.
  - Suite: 1735/1735 checks pass (was 1737; the delta is the removed
    comparison-helper checks, replaced by the new refusal/guard tests).

Verification executed (all with `timeout --kill-after=5s`):

- Debug build + CTest (`build/test-db`): 6/6 default tests pass;
  `kepler_schema_live_integration` passes with the DB env (5.19 s).
- Release build + CTest (`build/release`): 6/6 pass.
- Release integration (`build/integration`, LIVE+SCHEMA ON): 8/8 pass
  incl. live schema integration (5.68 s).
- Release live-db (`build/live-db`, LIVE ON): 7/7 pass incl.
  `kepler_live_db_acceptance`.
- LIVE dry-run smoke against the still-populated dev DB (read-only; no
  transaction): refused with exit 1 and
  "preflight: database 'kepler1007' is already initialized (catalog_sources
  (1 row(s)); systems (101 row(s)); system_catalog_ids (101 row(s));
  celestial_bodies (315 row(s)); catalog_observations (7556 row(s));
  body_provenance (315 row(s)))…"; post-run counts re-verified identical
  (1/101/315/7556/315/0). The migration-validity check PASSED against the
  live history (checksums match the repo files), so refusal came from the
  empty-catalog contract, as designed.

SDK/transaction atomicity investigation (INIT2 requirement):

- The installed SDK's transaction recipe (one `ITransaction` per run;
  statements/results destroyed before commit/rollback) supports a single
  all-or-nothing transaction over the INSERT-only flow — no contract
  prevents atomicity. Two documented boundaries remain: (1) MariaDB DDL
  implicitly commits, but the import issues DML only; (2) a commit failure
  is terminal — the SDK has already released the backend, so the importer
  never attempts a rollback after a commit attempt and reports the
  failure explicitly (the connection close at exit handles any server-side
  residue). No automatic clearing of partial state exists anywhere.

## Final closeout pass (owner-directed, 2026-12-14)

Owner instruction: FINAL CLOSEOUT pass for K1007-004 only. Do not begin
K1007-005. Owner decisions restated: the NASA importer is a one-time server
initialization tool run against an empty catalog during server installation,
retired after success; future catalog updates are a separate future
assignment; the corrected development database import is already complete —
do not reset or reimport it.

### Closeout requirements register

| ID | Requirement (closeout phase) | Verification method | Expected | Status | Evidence |
|---|---|---|---|---|---|
| CO1 | Phase 1 — read AGENTS.md, skills, assignment.md, assignment-progress.md, current evidence + implementation | file reads | scope confirmed | VERIFIED | AGENTS.md, engineering-discipline/scope-discipline/hishaframework skills, assignment.md, assignment-progress.md (full), final-report.md, evidence inventory, importer/tool/normalize sources reviewed |
| CO2 | Phase 1 — verify repository state (branch, HEAD, working tree) | git commands | master / 96e6544 / only K1007-004 changes | VERIFIED | `closeout-hygiene.txt`: master, `96e6544`, 4 modified tracked files + 3 untracked paths, all K1007-004 scope |
| CO3 | Phase 1 — confirm final dataset: 101 systems, 101 host stars, 215 confirmed planets, 316 bodies | live read-only SQL | exact counts | VERIFIED | `closeout-db-state.txt`: 101/101/215/316 exact |
| CO4 | Phase 1 — verify actual observation and provenance counts | live read-only SQL | observations/provenance consistent with import record | VERIFIED | `closeout-db-state.txt`: 7,679 observations (6,867 reported / 812 not_reported), 316 provenance all linked to source 100001; matches INIT5 record |
| CO5 | Phase 1 — confirm importer rejects initialization when catalog data exists | live CLI `import --import` | exit 1, "already initialized", zero changes | VERIFIED | `closeout-second-init-rejection.txt`: exit 1, all 6 populated tables named, post-run counts identical |
| CO6 | Phase 2 — preserve validated NASA source snapshot; do NOT delete the existing cache | file inspection + sha256 | cache intact, checksum matches meta | VERIFIED | `build/catalog-cache/pscomppars-k1007-004.csv` intact; sha256 `0ce2537e…` matches `.meta` (closeout-hygiene.txt) |
| CO7 | Phase 2 — preserve source metadata + SHA-256 checksum as a durable artifact | artifact copy + checksum | meta preserved in assignment folder | VERIFIED | `evidence/pscomppars-k1007-004.meta` (byte-identical copy, sha256 `a3e0657e…`) |
| CO8 | Phase 2 — preserve final deterministic selection manifest | checksum vs adopted proposal `23c181ec…` | byte-identical, 101 systems | VERIFIED | `selection-manifest.csv` sha256 `23c181ec…`, `cmp` identical to adopted proposal; 101 system rows |
| CO9 | Phase 2 — future installation can initialize without contacting NASA | design + documented procedure | artifacts + offline verify/plan/import path | VERIFIED | `installation-artifacts.md` §3–§4: offline procedure; `verify`/`plan`/`import` never touch the network when the cache is present (cache-first, acquire is explicit) |
| CO10 | Phase 2 — integrity verified before database writes | code inspection + live run | sha256 check precedes connection | VERIFIED | `catalog_tool.cpp` cmd_import: `load_and_validate` → `load_snapshot` sha256 check (snapshot.cpp:273-276) runs before env read/connection; DB preflight after |
| CO11 | Phase 2 — document how installation artifacts are obtained and validated | documentation | installation-artifacts procedure written | VERIFIED | `installation-artifacts.md` (inventory, distribution options, obtain/validate/initialize procedure) |
| CO12 | Phase 2 — no full snapshot embedded in application source | code inspection | no catalog data in src/ | VERIFIED | no snapshot/catalog data files under `src/`; runtime reads the cache directory |
| CO13 | Phase 2 — no automated installer/deployment framework introduced | code inspection | none added | VERIFIED | documentation + existing tool commands only; no new code paths |
| CO14 | Phase 2 — no astronomical catalog updates implemented | code inspection | none | VERIFIED | grep: no upsert/reconcile/update machinery anywhere in `src/catalog/` (only policy comments) |
| CO15 | Phase 2 — avoid unnecessary large files in Git history; if packaging the full snapshot needs a policy decision, propose options and STOP for owner approval before adding large files to Git | analysis + owner decision | options proposed; no large file added | VERIFIED (proposal delivered; owner approved Option B 2026-12-15) | `installation-artifacts.md` §2 options A/B/C; Option B executed in the "Snapshot packaging phase" (PK1–PK25) |
| CO16 | Phase 3 — initialization-only DB behavior (INSERT-only, preflight refusal) | code review + tests | confirmed | VERIFIED | importer.hpp policy comment; SQL inventory: SELECT (preflight/seeds only) + INSERT only; `test_importer_write_policy`; tests 1735/1735 |
| CO17 | Phase 3 — correct source selection (deterministic, 101, Kepler-1007 slot 0) | code review + tests + plan determinism | confirmed | confirmed | TST1/TST2/TST3; `verify` run: systems=101, slot 0 Kepler-1007; manifest `23c181ec…` reproduces byte-identically |
| CO18 | Phase 3 — correct measurement normalization (units, errors, nulls, bounds) | code review + tests | confirmed | VERIFIED | normalize.cpp bounds/err1/err2/log10 fixes (INIT2/CR2 record); TST3; live: 812 not_reported + 6,867 reported observations, 0 stars missing luminosity with reported st_lum |
| CO19 | Phase 3 — correct luminosity conversion (log10 → W) | code review + DB cross-check | confirmed | VERIFIED | `convert_log10_luminosity_to_w`; DB cross-check exact: Kepler-1007 star `1.0341699853192744e26` = POW(10,−0.56838)×3.828e26 (`closeout-db-state.txt`) |
| CO20 | Phase 3 — complete transactional import (single all-or-nothing txn) | code review + tests | confirmed | VERIFIED | importer.cpp: one begin/commit per run, INSERT-only; `test_importer_fault_and_rollback` |
| CO21 | Phase 3 — failure rollback (no partial records) | code review + fault-injection tests | confirmed | VERIFIED | fault-injection tests (preflight failure: zero txn; mid-txn: rollback); live proof INIT5 command #58 |
| CO22 | Phase 3 — second-initialization rejection | code review + live CLI (CO5) | confirmed | VERIFIED | preflight step 6 before begin(); live refusal `closeout-second-init-rejection.txt` |
| CO23 | Phase 3 — no fabricated astronomical measurements or orbital records | code review + DB checks | orbits=0; positions NULL; no invented values | VERIFIED | `closeout-db-state.txt`: orbits=0, positions NULL (0 bodies with positions), 5 stars missing luminosity = exactly the `not_reported` sources (0 with reported st_lum); D-ORBITS/D-POSITION in code |
| CO24 | Phase 3 — no unauthorized database updates | code review (no UPDATE/DELETE statements) | confirmed | VERIFIED | SQL inventory in importer.cpp contains no UPDATE/DELETE; `test_importer_write_policy` asserts per statement |
| CO25 | Phase 3 — no automatic catalog cleanup | code review | confirmed | VERIFIED | no DELETE/TRUNCATE/DROP anywhere in the importer path; cleanup was one-time authorized maintenance (phase4) |
| CO26 | Phase 3 — no ongoing NASA synchronization | code review (acquire is explicit, cache-first, bounded) | confirmed | VERIFIED | `acquire` is a separate explicit command, cache-first, ≤2 serial requests; `verify`/`plan`/`import` never fetch |
| CO27 | Phase 3 — remove only clearly obsolete reconciliation/update code; no speculative refactoring | code grep + review | none found obsolete → nothing removed | VERIFIED | grep upsert/reconcil/idempot over src+tests: only policy comments and K1007-003 migration-runner references (out of scope); INIT2 already removed all machinery — nothing left to remove; no code changed in this pass |
| CO28 | Phase 4 — Debug build + complete CTest | cmake+ctest | all pass | VERIFIED | `build/test-db` (Debug): build exit 0; ctest **7/7** exit 0 (incl. schema-live 2.50 s) |
| CO29 | Phase 4 — Release build + complete CTest | cmake+ctest | all pass | VERIFIED | `build/release`: build exit 0; ctest **6/6** exit 0; catalog suite direct **1735/1735** |
| CO30 | Phase 4 — relevant live MariaDB integration tests | opt-in suites | all pass; DB unchanged after | VERIFIED | integration **8/8** exit 0; live-db **7/7** exit 0; DB before/after identical `1/101/101/316/7679/316/0/12/5/3`; 0 fixture residue |
| CO31 | Phase 4 — catalog integrity checks | live read-only SQL | counts/FK integrity clean | VERIFIED | `closeout-db-state.txt`: 7 FK/orphan checks 0; duplicates 0; positions 0; orbits 0; seeds 12/5; migrations 1–3 |
| CO32 | Phase 4 — second-initialization rejection test | live CLI | exit 1, zero changes | VERIFIED | `closeout-second-init-rejection.txt` |
| CO33 | Phase 4 — snapshot integrity verification | `verify` command + sha256 | pass, checksum matches | VERIFIED | `verify` exit 0 (offline); sha256 matches `.meta` and DB `catalog_version` metadata (`closeout-hygiene.txt`) |
| CO34 | Phase 4 — Git hygiene checks + secret scans | git + grep scans | clean | VERIFIED | `closeout-hygiene.txt`: HEAD master `96e6544`; `git diff --check` clean; 0 staged files; 3 secret-scan patterns no matches; no orphan processes |
| CO35 | Phase 5 — assignment.md updated only where necessary to record superseding owner decisions | edit | minimal update | VERIFIED | new §10 owner-decisions addendum (initialization-only lifecycle, final dataset, artifact policy pending) |
| CO36 | Phase 5 — assignment-progress.md updated | edit | closeout section complete | VERIFIED | this section + register + command log #69–#75 |
| CO37 | Phase 5 — catalog-mapping-and-selection.md updated | edit | installation artifacts referenced | VERIFIED | new §7.2 referencing `installation-artifacts.md` |
| CO38 | Phase 5 — provider-access-and-scaling.md updated if affected | review | assessed | VERIFIED | no change needed: no new NASA access, no policy change; licensing implications cross-referenced from `installation-artifacts.md` §2 |
| CO39 | Phase 5 — final selection manifest preserved/verified | checksum | `23c181ec…` | VERIFIED | sha256 `23c181ec…` (closeout-hygiene.txt); ledger `15e8fb49…` |
| CO40 | Phase 5 — relevant evidence files written | evidence dir | closeout evidence present | VERIFIED | `evidence/closeout-db-state.txt`, `evidence/closeout-second-init-rejection.txt`, `evidence/closeout-hygiene.txt`, `evidence/pscomppars-k1007-004.meta` |
| CO41 | Phase 5 — installation artifact procedure documented | documentation | written | VERIFIED | `installation-artifacts.md` §3–§4 |
| CO42 | Phase 5 — current database state documented | documentation | written | VERIFIED | `closeout-db-state.txt` + final acceptance report §4 |
| CO43 | Phase 5 — remaining limitations documented incl. SDK DATETIME workaround | documentation | written | VERIFIED | final acceptance report §8 (DATETIME: SDK limitation stands; the CAST workaround is no longer on the live path after the init-only conversion — the importer reads no DATETIME cells) |
| CO44 | Phase 5 — final acceptance report (11 required items) | report | delivered | VERIFIED | `final-acceptance-report.md` |

Restrictions (all phases): no HishaFramework modification; no V001–V003
migration modification; no modification/deletion of the imported catalog; no
destructive cleanup re-run; no catalog-update functionality; no server
foundation; K1007-005 not begun; nothing staged or committed.

### Final closeout implementation record (2026-12-14/15)

No production code or test code was changed in this pass (the INIT2
initialization-only conversion had already removed all reconciliation
machinery; the Phase 3 review confirmed nothing obsolete remains — grep
for upsert/reconcil/idempot over `src/` and `tests/` finds only policy
comments and out-of-scope K1007-003 migration-runner references). The
imported database was not touched (all DB access read-only; the
second-init refusal attempt writes nothing by preflight design).

Changes in this pass (documentation/evidence only):

- NEW `assignments/K1007-004/installation-artifacts.md` — artifact
  inventory (snapshot CSV + `.meta` + final manifest + rejection ledger
  with checksums), distribution options A/B/C (owner decision pending),
  offline obtain/validate/initialize procedure, explicit non-goals,
  licensing cross-reference.
- NEW `assignments/K1007-004/evidence/pscomppars-k1007-004.meta` —
  byte-identical durable copy of the snapshot source metadata
  (endpoint/url/query/retrieved_utc/sha256/byte_count/row_count/precount).
- NEW evidence: `closeout-db-state.txt` (current DB state + integrity
  checks), `closeout-second-init-rejection.txt` (live refusal, exit 1,
  zero changes), `closeout-hygiene.txt` (git state, diff --check, staged
  count, checksums, offline verify, secret scans, orphan check).
- `assignment.md` — new §10 owner-decisions addendum (initialization-only
  lifecycle; final dataset; artifact policy pending). No other change.
- `catalog-mapping-and-selection.md` — new §7.2 referencing the
  installation artifacts.
- `provider-access-and-scaling.md` — no change needed (no new NASA
  access, no policy change).
- This file — closeout register (CO1–CO44, all VERIFIED), implementation
  record, command log #69–#75.

Acceptance results (all observed, exit codes recorded):

- Debug (`build/test-db`): build exit 0; CTest **7/7** (exit 0).
- Release (`build/release`): build exit 0; CTest **6/6** (exit 0);
  catalog suite direct **1735/1735** checks.
- Integration (`build/integration`, LIVE+SCHEMA): **8/8** (exit 0).
- Live-db (`build/live-db`, LIVE): **7/7** (exit 0).
- DB unchanged across all live suites: `1/101/101/316/7679/316/0/12/5/3`
  before and after; 0 `K1007-TEST%` residue.
- Integrity: 7 FK/orphan checks 0; duplicate designations 0; positions
  NULL (0 exceptions); orbits 0; 5 stars without luminosity correspond
  exactly to `st_lum not_reported` sources (0 with a reported value —
  no fabrication, no loss); Kepler-1007 star luminosity exact
  (`1.0341699853192744e26` = POW(10,−0.56838)×3.828e26).
- Second-init refusal: exit 1, "already initialized" naming all 6
  populated tables, post-run counts identical.
- Snapshot integrity: `verify` exit 0 offline; sha256 `0ce2537e…`
  matches `.meta` and the DB source record.
- Hygiene: master `96e6544`; `git diff --check` clean; 0 staged files;
  secret scans clean; no orphan processes.

### Packaging-phase implementation record (2026-12-15)

Owner approved **Option B** (gzip snapshot artifact). No production code
or test code changed in this phase — the existing CLI `--cache-dir`
option consumes the extraction directory directly, so the integration is
a documented procedure, not new code (no installation framework).

Changes in this phase:

- NEW `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz`
  (1,085,150 bytes; sha256 `6a049dd7…`; `gzip -9 -n`, verified
  reproducible byte-for-byte from the uncompressed snapshot).
- NEW `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz.sha256`
  (sidecar: machine-checkable compressed-artifact line + uncompressed
  identity + provenance; sha256 `927e7539…`).
- EDIT `.gitignore` — backup exclusion
  (`assignments/*/evidence/backup-*.sql`); backup file kept, not deleted.
- REWRITE `installation-artifacts.md` — Option B inventory (compressed +
  uncompressed checksums), provenance, 7-step offline procedure, exclusion
  policy, licensing note.
- EDIT `assignment.md` §10 item 3 — Option B approval recorded.
- EDIT `catalog-mapping-and-selection.md` §7.2 — Option B recorded.
- EDIT `final-report.md` — new §18 (packaging phase), header, §3, §17.
- NEW evidence: `packaging-offline-install.txt`,
  `packaging-acceptance.txt`.
- Register PK1–PK25 below: all VERIFIED (command log #76–#80).

### Outstanding owner decisions (closeout) — RESOLVED 2026-12-15

1. **Snapshot distribution (CO15)** — **RESOLVED: owner approved Option B**
   (gzip artifact committed; see "Snapshot packaging phase" below).
2. **Pre-init backup SQL in evidence (hygiene note)** — **RESOLVED by the
   owner's packaging instruction**: keep the backup locally, exclude it
   from Git (implemented via `.gitignore`; file not deleted).

## Snapshot packaging phase (owner-approved Option B, 2026-12-15)

Owner decision: **Option B approved** — commit the gzip-compressed NASA
snapshot to the repository (owner instruction, 2026-12-15). This phase
packages the validated snapshot as a versioned repository artifact and
verifies the offline installation path end-to-end. No code change to the
importer is required: the existing CLI already supports `--cache-dir` and
`--snapshot`, so the extraction procedure is documented, not implemented.
K1007-005 not begun; nothing staged or committed.

### Packaging requirements register

| ID | Requirement (owner §) | Verification method | Expected | Actual | Evidence | Status |
|---|---|---|---|---|---|---|
| PK1 | Verify source snapshot before packaging: sha256, size, rows, metadata (§1) | sha256sum + wc + meta inspection | `0ce2537e…`, 15296268 bytes, 6477 data rows, meta matches | csv `0ce2537e…` 15296268 bytes 6477 rows; meta matches; evidence copy byte-identical | VERIFIED |
| PK2 | Reproducible gzip artifact at versioned location outside build/ (§1) | deterministic re-compression; `cmp` with artifact | byte-identical re-compression | two independent gzip -9 -n compressions byte-identical; match committed artifact | VERIFIED |
| PK3 | Compressed artifact checksum recorded (sidecar + docs) | sha256sum | recorded, matches | gz sha256 `6a049dd7…`; sidecar `927e7539…` | VERIFIED |
| PK4 | Original snapshot + metadata preserved, CSV unmodified (§1) | sha256 + cmp vs cache | unchanged `0ce2537e…`; meta `a3e0657e…` intact | cache csv/meta untouched (`0ce2537e…`/`a3e0657e…` re-checked after packaging) | VERIFIED |
| PK5 | Artifact location documented (§6) | doc review | installation-artifacts.md updated | installation-artifacts.md §1.1 (rewritten for Option B) | VERIFIED |
| PK6 | Compressed AND uncompressed checksums documented (§6) | doc review | both recorded | installation-artifacts.md §1.1 + sidecar (both checksums) | VERIFIED |
| PK7 | Offline installation procedure documented (§2, §6) | doc review | locate→gz-checksum→decompress→csv-checksum→meta→manifest→importer | installation-artifacts.md §2 (7-step procedure) | VERIFIED |
| PK8 | Snapshot provenance documented (§6) | doc review | endpoint/query/retrieved_utc/sha256 in docs | installation-artifacts.md §1.2 + sidecar | VERIFIED |
| PK9 | Backup exclusion policy documented + implemented via .gitignore; backup kept locally, not deleted (§4, §6) | .gitignore + git check-ignore + ls | backup ignored, present on disk | .gitignore `assignments/*/evidence/backup-*.sql`; check-ignore OK; file present (2000494 bytes) | VERIFIED |
| PK10 | Uncompressed snapshot + temp extraction files out of Git (§4) | git check-ignore | build/ ignored; temp extraction under /tmp | build/ ignored; extraction under /tmp/opencode (removed after verification) | VERIFIED |
| PK11 | Compressed artifact + sidecar are the ONLY catalog data committed (§1, §4) | git status review | only .csv.gz + .sha256 added | only .csv.gz + .sha256 added under artifacts/; small manifests only elsewhere | VERIFIED |
| PK12 | Offline install steps 1–2: locate packaged artifact, verify compressed checksum (§2) | CLI/sha256 on artifact | checksum matches sidecar | sha256sum -c OK exit 0; corrupt artifact rejected (negative control) | VERIFIED |
| PK13 | Offline install steps 3–4: safe decompression into isolated temp dir; CSV checksum matches (§2) | gzip -dc + sha256 | `0ce2537e…` from artifact alone | gzip -dc → isolated temp dir; csv sha256 `0ce2537e…` exact; tamper → verify exit 1 | VERIFIED |
| PK14 | Offline install steps 5–6: validate source metadata + deterministic selection manifest via `verify`/`plan` on the extracted copy (§2) | CLI offline | verify exit 0; plan manifest cmp-identical to pinned manifest | verify exit 0; plan manifest+rejections cmp-identical (23c181ec…/15e8fb49…); 101 systems, slot 0 Kepler-1007 | VERIFIED |
| PK15 | Offline install step 7: importer executable from packaged artifact — non-destructive validation (§2, §5) | live `import` dry-run vs production DB | dry-run plan matches (101/101/316/7679); no `--import` flag → zero writes; second-init refusal intact | import dry-run from extracted artifact: full plan computed (101/218/slot 0), preflight refusal on initialized DB, zero writes; DB unchanged | VERIFIED |
| PK16 | Initialization safeguards unchanged (§3) | code inspection + tests | explicit `--import`, DB identity, refusal, transactional, rollback, no reconcile | no code changed this phase; safeguards re-proven live (PK15) + 1735/1735 suite | VERIFIED |
| PK17 | Existing development database NOT modified (§3, §5) | read-only SQL before/after | counts identical | 1/101/101/316/7679/316/0/12/5/3 identical before/after; 0 residue | VERIFIED |
| PK18 | Debug build + full CTest (§5) | cmake+ctest | all pass | build exit 0; ctest 7/7 exit 0 (2.88 s) | VERIFIED |
| PK19 | Release build + full CTest (§5) | cmake+ctest | all pass | build exit 0; ctest 6/6 exit 0; catalog suite 1735/1735 | VERIFIED |
| PK20 | Relevant live integration tests (§5) | opt-in suites | all pass; DB unchanged | integration 8/8; live-db 7/7; all exit 0 | VERIFIED |
| PK21 | Git hygiene + secret scans incl. new binary artifact handling (§5) | git + grep | diff --check clean; nothing staged; scans clean (binary excluded from text scans) | diff --check clean; 0 staged; 3 secret scans clean (binary .gz excluded from text scans by design) | VERIFIED |
| PK22 | assignment-progress.md updated (§6) | edit | register + log complete | this section + register + command log #76–#80 | VERIFIED |
| PK23 | final-report.md updated (§6) | edit | packaging section added | final-report.md §18 + header/§3/§17 updates | VERIFIED |
| PK24 | Exact commit list + exclusion list reported (§7) | git status review | deliverable | reported in completion message | VERIFIED |
| PK25 | Nothing staged or committed; K1007-005 not begun (§4, §7) | git commands | 0 staged files | 0 staged files; HEAD 96e6544 unchanged; only K1007-004 scope touched | VERIFIED |

## Blockers

- None. The exploratory identity-verification burst (Q9–Q12) that drew a
  soft Cloudflare 403 during Phase A did not recur: the Phase C acquisition
  ran cleanly within the two-request budget and no retry/evasion path was
  exercised. R3/R5 runtime rules remain in place for future runs.

## Next action

Owner decisions received (2026-12-14): adoption of the proposed manifest,
controlled removal of the old import (Phases 3–4), initialization-only
importer conversion. Requirements register INIT1–INIT8 above. INIT1
(final manifest), INIT2 (initialization-only importer, 1735/1735 checks,
all build configs green, live refusal smoke-tested), INIT3 (read-only
preflight; ownership unambiguous — no STOP), INIT4 (verified backup +
FK-safe cleanup of the old import, committed), INIT5 (fresh
initialization on the production DB: dry-run → fault-injection rollback
proof → committed import 101/101/316/7679; Kepler-1007 luminosity exact;
second-init refused with zero changes), INIT6 (acceptance: P1–P14 +
N1–N13 matrix, all four build configs green, 1735/1735 catalog checks,
hygiene/secret scans clean), INIT7 (documentation: mapping doc §7/§7.1/§9
rewritten for the initialization-only contract + server lifecycle; final
manifest and rejection ledger re-verified; all evidence in place) and
INIT8 (`final-report.md`, 17 sections, all items covered with observed
evidence) are done.
Next: none for implementation — the assignment is COMPLETE per the
completion criteria (assignment.md §6: all mandatory checks VERIFIED with
observed evidence), the final closeout pass (CO1–CO44) is complete, and
the owner-approved Option B packaging phase (PK1–PK25) is complete.
Both outstanding owner decisions are RESOLVED: (1) snapshot distribution
= Option B (gzip artifact, packaged and verified); (2) pre-init backup
SQL = kept locally, excluded from Git via `.gitignore` (not deleted).
STOPPED for owner review. Nothing staged or committed; K1007-005 not
begun.

## Command log

| # | Command (abridged) | Exit | Result |
|---|---|---|---|
| 1 | `git rev-parse HEAD; git status --short; git branch --show-current` | 0 | `96e6544`; clean except untracked `assignments/K1007-004/`; branch `master` |
| 2 | Read AGENTS.md, assignment.md, skill files | 0 | scope + gates confirmed |
| 3 | Read `~/.config/opencode/AGENTS.md`, skill docs | 0 | SDK authority rules noted |
| 4 | Inspect `migrations/`, `src/db/`, existing tests | 0 | target schemas confirmed (V001–V003) |
| 5 | `git status --short` (pre-implementation) | 0 | only `?? assignments/K1007-004/` |
| 6 | `mariadb ... "SELECT DATABASE(), VERSION(); SHOW TABLES;"` | 0 | `kepler1007`; 1.1.6-MariaDB; 13 tables |
| 7 | `SELECT COUNT(*) FROM schema_migrations;` + seeds | 0 | 3 migrations; game_constants 12, body_types 5 |
| 8 | `SELECT COUNT(*)` for all 10 data tables | 0 | all 0 rows (clean slate confirmed) |
| 9 | `ls ~/.local/hisha-sdk/; cmake --version; g++ --version; curl-config --version` | 0 | SDK 0.2.1-mariadb; 4.2.3; 15.2.0; 8.18.0 |
| 10 | TAP schema probe via cached column list | 0 | 400+ columns; `st_meterr2` exists (added to query) |
| 11 | `find_package(CURL)` smoke test in /tmp/opencode/curltest | 0 | `CURL::libcurl` resolves; target links |
| 12 | Baseline build + CTest (`build/debug`) | 0 | 5/5 passed (0.09 s) |
| 13 | err1/err2 sign audit over investigated snapshot | 0 | err1 ≥ 0, err2 ≤ 0, 0 exceptions (progress #10) |
| 14 | Mapping doc §3 query corrected (`st_meterr2` added) | 0 | doc + tap_query.hpp now 73 columns |
| 15 | `find_package(CURL REQUIRED)` + link `CURL::libcurl` probe (cmake 4.2.3, g++ 15.2) | 0 | config+build+run OK → D-DEP confirmed |
| 16 | SHA-256 NIST vector check (empty, "abc", 56-char boundary, 1M-'a' streaming) | 0 | all 4 vectors match published digests |
| 17 | Phase B query audit: mapping §5.6 requires `st_met` err2 preservation; `st_meterr2` verified present in cached source schema (/tmp/opencode/pscomppars_columns.csv line 315) but missing from the §3 query | 0 | `st_meterr2` added after `st_meterr1` in the mapping doc §3 query and tap_query.hpp (73 columns now); no other err2 gaps found (sy_disterr2/pl_eqterr2/st_tefferr2/st_masserr2/st_raderr2/st_lumerr2/pl_*err2 all present in query) |
| 18 | Debug build + `kepler_validation_catalog` iterations while fixing test-visible defects: CSV delimiter double-consumption; 16-char timestamp format; selection budget-aware tier assignment; normalize snapshot-row indexing (bounds + hostname membership, fail closed) | 0 | progressive: 511/556 → 1699/1707 checks; each fix reproduced by a failing test first |
| 19 | Empirical diagnosis of remaining re-import/conflict failures via bounded `K1007_DBG` instrumentation (temporary; removed before completion): observation SELECT matched 0/82 rows because inserted rows carried `subject_system_id = -1` (plan-time sentinel) | 0 | root cause 1: write phase now binds the resolved `system_id`; root cause 2 (found next): `existing_by_key` held pointers into a block-scoped `rows` vector → dangling-pointer UB (false conflicts + SIGSEGV); fixed by hoisting to `obs_rows` |
| 20 | Final Debug gate: rebuild; `timeout --kill-after=5s 60s ./tests/kepler_validation_catalog`; full `ctest --output-on-failure` in `build/debug` | 0 | catalog suite **1707/1707 passed, zero warnings**; CTest **6/6 passed** (0.24 s), incl. negative package discovery |
| 21 | Release gate: `cmake ../.. -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=~/.local/hisha-sdk/0.2.1-mariadb`; full build; CTest | 0 | clean build (no warnings; `-Wformat-truncation` false positive eliminated by digit-assembly rewrite); CTest **6/6 passed** (0.15 s) |
| 22 | Hygiene: `git diff --check`; Release CLI smoke (`kepler1007-catalog` no-args → usage exit 1; `bogus` → unified error exit 1); orphan-process check | 0 | diff clean; status = 3 modified CMakeLists + untracked `assignments/K1007-004/`, `src/catalog/`, `tests/test_catalog.cpp`; no orphans; nothing staged/committed |
| 23 | LIVE1 pre-import baseline: identity + table/migration/seed/data-table counts via read-only mariadb CLI | 0 | identity `kepler1007`; 13 tables; 3 migrations; seeds 12/5; all 10 data tables 0 → `evidence/live1-pre-import-counts.txt` |
| 24 | `kepler1007-catalog acquire` (cache-first; ≤2 serial requests) | 0 | exactly 2 requests; precount 6477 = rows 6477; cached `build/catalog-cache/pscomppars-k1007-004.csv`; sha256 `0ce2537e…56a42c`; retrieved=20261214T211546Z → `evidence/acquisition-run.txt` |
| 25 | `verify` then `plan` | 0 | 101 systems (Kepler-1007 reserved slot 0); 241 rejections → `selection-manifest.csv` (8 header lines + 101 rows), `evidence/selection-rejections.csv` |
| 26 | `import` dry-run; post-run DB counts | 0 | planned 101/315/315/7556, 0 conflicts, 151 property rejections; zero writes (DB unchanged) → `evidence/import-dryrun.txt` |
| 27 | LIVE4: `KEPLER_CATALOG_IMPORT_FAULT_AFTER=100` import --import | 1 (expected) | "fault injection: import aborted after 100 write statement(s)"; all data tables still 0 rows; seeds/migrations unchanged → `evidence/live4-interrupt.txt` |
| 28 | LIVE2: real `import --import`; post-import verification queries | 0 | source_id=14; 101/101/315/7556/315; orbits=0; 0 conflicts; 151 rejections; Kepler-1007 system_id=86 (star + "Kepler-1007 b"); 6 FK orphan checks 0 → `evidence/live2-import.txt` |
| 29 | LIVE3 first attempt: `import --import` (cache hit) | 1 | SDK error "result cell read failed: code=14 … Unsupported result type"; pre-write failure (DB untouched) → `evidence/live3-reimport.txt` |
| 30 | Ephemeral SDK cell-type probe (`/tmp/opencode/probe_cell.cpp`) against live data; fix per D-CAST (`CAST(ingested_at AS CHAR)` in provenance lookup) + TST7 regression checks; Debug+Release rebuild; CTest; catalog suite | 0 | only `body_provenance.ingested_at DATETIME(6)` fails cell conversion; Debug 6/6 + Release 6/6; catalog suite **1710/1710** (+3 checks) |
| 31 | LIVE3 retry: `import --import` (cache hit, zero network); duplicate-content checks | 0 | created=0, unchanged 101/101/315/315/7556, 0 conflicts, 151 rejections; dup checks (obs/prov/bodies/catalog_ids/systems) all 0 → `evidence/live3-reimport.txt` |
| 32 | LIVE5: seeds/migrations/migration-checksum comparison; 9 FK/orphan checks; post-integration-suite state (one ad-hoc query corrected: checksum column is `checksum_hex`, not `checksum_sha256`) | 0 | seeds 12/5, migrations 3 unchanged; all FK checks 0; state identical after suite; zero K1007-TEST residue → `evidence/live5-preservation.txt` |
| 33 | LIVE6: configure `build/integration` (`-DKEPLER_ENABLE_LIVE_DB_TESTS=ON -DKEPLER_ENABLE_SCHEMA_TESTS=ON`, `MariaDBConnectorC_ROOT` required); initial run 7/8 (N23 stale predicates → D-N23 fix); rebuild; full CTest; post-suite DB counts | 0 | **8/8 passed** (incl. `kepler_live_db_acceptance`, `kepler_schema_live_integration` 190 checks); DB state 1/101/101/315/7556/315/0…/12/5/3 unchanged; no K1007-TEST residue |
| 34 | Phase D final re-run: Debug + Release default CTest; orphan-process check | 0 | Debug 6/6 (0.21 s); Release 6/6 (0.08 s); no orphan test processes |
| 35 | Integration suite re-run without DB env → fail-closed refusal ("no I/O performed", exit 1); re-run with env loaded | 0 / 0 | correct guard behavior observed; **8/8 passed**; DB state re-verified unchanged (1/101/101/315/7556/315/0, residue 0) |
| 36 | Hygiene evidence + cleanup: git status/diff --check, secret scans (password/user literals, generic patterns, evidence files), removal of `/tmp/opencode/probe_cell*` + `sdklib/`; register closed | 0 | `evidence/phase-d-hygiene.txt`; all scans clean; probe artifacts removed; nothing staged/committed |
| 37 | Corrective review: offline harness (`/tmp/opencode/k1007r4/repro.cpp`) compiled against UNMODIFIED sources; run over pinned snapshot | 0 | exact reproduction of live state: 101 systems, **151 property rejections**, 241 selection rejections, 0 normalize failures; full lists persisted (`orig-*.tsv`) — the 151 list that the truncated dry-run never showed |
| 38 | Analysis of the 151: st_lum distribution + Stefan–Boltzmann consistency; double-rejection mechanism (`(column, reason, detail)` breakdown); COCONUTS-2 b pl_orbper latent defect; Kepler-1007 membership | 0 | st_lum log₁₀ confirmed (3371/6147 negative, min −6.09; SB median 0.028 dex vs 0.863 linear); 151 = st_lum 100 (50×2) + disc_year 38 (19×2) + facility 10 + method 3; Kepler-1007 among them (2× st_lum −0.56838) |
| 39 | Implement fixes: evidence-based R4 (`selection.cpp/.hpp`), st_lum bounds+log₁₀ conversion (`normalize.cpp/.hpp`), pl_orbper 1e12 bound, double-rejection removal + reason preservation | 0 | remaining `reject(` sites audited — all single/intentional |
| 40 | Update `tests/test_catalog.cpp` (R4 block, bounds, conversions, negative-st_lum + dedup regressions); Debug build; catalog suite; full CTest | 0 | one test-authoring error caught+fixed (st_lumerr1 sign rule); **1737/1737 checks**; CTest **6/6** (0.21 s) |
| 41 | Release build + CTest | 0 | clean build; CTest **6/6** (0.10 s) |
| 42 | Re-run harness with fixed code; determinism (twice) | 0 | 101 systems, **32 property rejections** (disc_year 19 / facility 10 / method 3, all `inconsistent_system_parameter`), 218 selection rejections (−23 = exactly the R4 rows), 0 failures; byte-identical repeat runs |
| 43 | Cross-verification: pre-fix harness vs original manifest; tool manifest vs harness; `plan` determinism; planet completeness vs snapshot | 0 | original manifest reproduced EXACTLY (host/tier/planet_count/planet set ×101); tool == harness (101 systems); `plan` twice → byte-identical (`23c181ec…`/`15e8fb49…`); all 101 proposed systems carry every snapshot planet row (101/101) |
| 44 | Selection-impact diff (original vs proposed): added/removed/tier/planets; generate proposed outputs via real `plan` tool into `evidence/`; write both analysis docs; update mapping doc §4.2/§5.4/§8 | 0 | set CHANGES: +3 (16 Cyg B, 55 Cnc B → A; CD-35 2722 B → D), −3 (CFHTWIR-Oph 98 A, CHXR 73, CI Tau), 2 demotions A→D, planets 214→215, Kepler-1007 identical; original manifest hash re-verified unchanged (`5f88f7fc…`) |
| 45 | Hygiene: `git status --short`; `git diff --check`; orphan-process check; confirm no DB access during review; evidence dir listing | 0 | diff clean; no orphans; nothing staged/committed; DB untouched (no mariadb command run in this review) |
| 46 | Rewrite `src/catalog/importer.{hpp,cpp}` init-only (6-step preflight before begin(); INSERT-only; reconcile machinery removed); `catalog_tool.cpp` computes expected migrations via `discover_migration_files`+`sha256_file_hex`; CMake links `migration_runner.cpp` into catalog tool + validation target | 0 | code compiles; INIT2 record above |
| 47 | Rewrite `tests/test_catalog.cpp` (COUNT-dispatch fake, migration guard, populated-catalog refusal, fault/rollback, identity guard, pure helpers); Debug build + suite + full CTest | 0 | **1735/1735** checks; CTest 6/6; schema-live 5.19 s |
| 48 | Release builds + CTest: `build/release` 6/6; `build/integration` (LIVE+SCHEMA) 8/8; `build/live-db` (LIVE) 7/7 | 0 | all green |
| 49 | LIVE dry-run smoke vs populated dev DB (read-only) | 1 | refused: "already initialized" naming all 6 populated tables + counts; post-run counts identical (zero changes, no transaction) |
| 50 | Phase 3 read-only preflight: identity/tables/migrations/seeds/exact counts + 5 ownership checks + FK graph + Kepler-1007 old-state check | 0 | `evidence/phase3-preflight-inventory.txt` (303 lines); ownership unambiguous — no STOP |
| 51 | Trigger/routine/event check | 0 | 0/0/0 — dump covers full DB content |
| 52 | Backup: `mariadb-dump --single-transaction --skip-extended-insert` → `evidence/backup-kepler1007-preinit-20261215T001942Z.sql` | 0 | exit 0; 2000494 bytes; sha256 `45bacb14…`; 13 CREATE TABLE; 8409 INSERTs; per-table counts = DB exactly; 'Dump completed' marker |
| 53 | Fail-safe guard probes (IF short-circuit + multi-row subquery) | 0/1 | TRUE → success; FALSE → ERROR 1242 |
| 54 | Canary rollback proof: uncommitted INSERT + violated guard + COMMIT in same script | 1 | client aborted at guard (exit 1), COMMIT never ran; fresh session: 0 residue |
| 55 | Execute `evidence/phase4-cleanup.sql` (pre-transaction ownership guards + per-step ROW_COUNT guards + final-state guard) | 0 | `CLEANUP-COMMITTED`; evidence `evidence/phase4-cleanup-result.txt` |
| 56 | Post-cleanup verification (fresh session): 13-table counts, migration checksums, FK orphans, seed content, auto_increment state | 0 | catalog tables all 0; seeds 12/5 intact; checksums match repo; 0 orphans; `catalog_sources` AUTO_INCREMENT=100000 (server-side observation, no functional impact — importer is id-agnostic) |
| 57 | Rebuild `build/release` (up to date); INIT5 step 1: dry-run `import` vs cleaned DB | 0 | planned 101/101/316/316/7679; 32 fail-closed rejections; `committed: no dry_run: yes`; evidence `evidence/phase5-fresh-init.txt` |
| 58 | INIT5 step 2: fault injection `KEPLER_CATALOG_IMPORT_FAULT_AFTER=150 --import` | 1 | aborted mid-transaction (system '11 UMi'); residue check: all 7 catalog tables 0 → rollback complete |
| 59 | INIT5 step 3: real import `--import` | 0 | `committed: yes`; source_id 100001; 101 systems / 101 catalog_ids / 316 bodies (101 star + 215 planet) / 316 provenance / 7679 observations / orbits 0 |
| 60 | INIT5 step 4–5: post-import verification (totals, Kepler-1007 system 295 / star 988 / planet 989, st_lum obs 7834 + st_lum_err2 7835, luminosity POW cross-check exact, positions NULL, single batch, provenance→source 100001) + second-init refusal | 0/1 | luminosity_w 1.0341699853192744e26 = exact expected; second init exit 1 "already initialized" (6 tables + counts named); post-run counts identical → zero changes, no transaction opened |
| 61 | Rebuild all 4 build dirs from current source (test-db Debug, release, integration, live-db) | 0 | clean builds, no errors/warnings |
| 62 | Full CTest: Debug (with DB env) 7/7 incl. schema-live 3.10 s; Release 6/6; integration 8/8; live-db 7/7; catalog suite direct 1735/1735 | 0 | all green; no-env schema-live refusal demonstrated (hard guard, no I/O) |
| 63 | Live acceptance direct run + post-test production DB state | 0 | `database=kepler1007`, TLS cipher present, clean close; counts unchanged 1/101/101/316/7679/316/0 + seeds 12/5 + migrations 3 (no residue) |
| 64 | Acceptance matrix + hygiene: P1–P14/N1–N13 mapping; git status/diff --check; secret scans; backup checksum; orphan check | 0 | `evidence/phase6-acceptance-matrix.md` + `evidence/phase6-hygiene.txt`; diff clean; no secrets; nothing staged/committed |
| 65 | INIT7: rewrite `catalog-mapping-and-selection.md` §7 (initialization-only policy), add §7.1 server lifecycle, update §9 verification mapping; clean stale upsert/idempotency references (§5.3, §5.5, §5.6, §6.4); provider doc reviewed (no changes needed) | 0 | doc consistent with shipped importer code |
| 66 | INIT7: re-verify final artifacts — `selection-manifest.csv` sha256 `23c181ec…` byte-identical to adopted proposal (`cmp` clean), 101 system rows + 8 comment lines; final rejection ledger `15e8fb49…` (= proposed ledger); originals `5f88f7fc…`/`0551ac20…` preserved; backup `45bacb14…` intact; 22 evidence files inventoried | 0 | all documentation artifacts confirmed in place |
| 67 | INIT8: write `final-report.md` (17 sections: repo state, provider policy, snapshot, selection, manifest, import counts 8514 inserted / 0 updated / 0 skipped / 32+218 rejections, rerun=second-init refusal, integrity, backup+cleanup, all test configs, P1–P14/N1–N13, file changes, risks, no blocked cases, lifecycle/future scope, evidence inventory + reproduction) | 0 | report complete; observed vs estimate separated; src/catalog file count corrected to 20 after verification |
| 68 | Close-out: status header → COMPLETE; Next action → none (stop); `git diff --check`; secret rescan; orphan-process check | see below | final hygiene recorded in evidence/phase6-hygiene.txt addendum |
| 69 | Final closeout Phase 1: `git status`/HEAD; read-only DB verification (counts, source record, observation breakdown, Kepler-1007 identity/luminosity/mass provenance) | 0 | master `96e6544`; 101 systems / 101 stars / 215 planets / 316 bodies / 7,679 observations (6,867 reported + 812 not_reported) / 316 provenance → source 100001 / orbits 0; Kepler-1007 star luminosity exact; planet mass = 2.67 M⊕ × 5.9722e24 (legitimate conversion) |
| 70 | Closeout second-init attempt (live `import --import`, release binary) | 1 | refused pre-transaction: "already initialized" naming all 6 populated tables; post-run counts identical |
| 71 | Phase 2: cache sha256 vs `.meta`; copy `.meta` to `evidence/`; manifest `cmp` vs adopted proposal; checksums of manifest/ledger/meta | 0 | snapshot `0ce2537e…` intact; meta copy `a3e0657e…`; manifest `23c181ec…` byte-identical (101 rows); ledger `15e8fb49…` |
| 72 | Phase 2/5 docs: `installation-artifacts.md` (inventory, options A/B/C, offline procedure, non-goals, licensing cross-ref); mapping doc §7.2; assignment.md §10 addendum; provider doc assessed (no change) | 0 | documentation complete |
| 73 | Phase 3 review: grep upsert/reconcil/idempot over src+tests; SQL statement inventory of importer.cpp; write-policy test presence | 0 | INSERT-only + preflight SELECTs only; no obsolete machinery remains; nothing removed |
| 74 | Phase 4 acceptance: rebuild + CTest — Debug (`build/test-db`) 7/7, Release (`build/release`) 6/6, integration 8/8, live-db 7/7; catalog suite direct 1735/1735; DB before/after; integrity checks; `verify` offline | 0 | all exit 0, all green; DB `1/101/101/316/7679/316/0/12/5/3` identical before/after; 0 residue; 7 FK checks 0; 5 luminosity-missing stars = exactly `not_reported` sources |
| 75 | Phase 4/5 evidence: `closeout-db-state.txt`, `closeout-second-init-rejection.txt`, `closeout-hygiene.txt`; secret scans (3 patterns); orphan-process check; `git diff --check` | 0 | all clean; 0 staged files; no orphans |
| 76 | Packaging PK1–PK4: source snapshot re-verified (`0ce2537e…`, 15296268 bytes, 6477 rows, meta intact); reproducibility (two independent `gzip -9 -n` compressions `cmp`-identical); artifact created at `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` (1085150 bytes, sha256 `6a049dd7…`); sidecar `.sha256` written (machine-checkable line + provenance) | 0 | REPRODUCIBLE; MATCHES-COMMITTED-ARTIFACT; `sha256sum -c` OK |
| 77 | Packaging PK12–PK15: offline install simulation from artifact alone in `/tmp/opencode` isolated cache: gz checksum vs sidecar; `gzip -dc`; CSV sha256; `verify` (exit 0); `plan` manifest+rejections `cmp`-identical; live `import` dry-run from extracted cache → full plan + preflight refusal, zero writes; negative controls (corrupt gz rejected; tampered CSV verify exit 1) | 0/1 (expected) | all steps pass; DB `1/101/101/316/7679/316/0` unchanged; evidence `packaging-offline-install.txt` |
| 78 | Packaging PK9–PK11: `.gitignore` backup exclusion added (`assignments/*/evidence/backup-*.sql`); check-ignore OK; backup file present (2000494 bytes, not deleted); untracked inventory reviewed — only .csv.gz + .sha256 as catalog data | 0 | excluded + preserved |
| 79 | Packaging PK18–PK21: rebuild all 4 dirs (exit 0); Debug ctest 7/7; Release 6/6; integration 8/8; live-db 7/7; catalog suite 1735/1735; DB after suites `1/101/101/316/7679/316/0/12/5/3` + 0 residue; diff --check clean; 0 staged; secret scans clean; no orphans | 0 | all green; evidence `packaging-acceptance.txt` |
| 80 | Packaging PK5–PK8, PK22–PK24: docs updated (installation-artifacts.md rewritten for Option B; assignment.md §10; mapping §7.2; final-report.md §18 + header/§3/§17); register PK1–PK25 → VERIFIED; temp files removed; final whitespace/newline check | 0 | complete; nothing staged or committed |
