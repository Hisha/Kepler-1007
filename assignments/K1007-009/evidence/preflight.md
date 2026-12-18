# K1007-009 — Phase 0 preflight: actual repository baseline (observed)

Date: 2026-12-16. All items below were **observed directly this session**
(commands recorded); inherited claims from earlier assignments are marked as
such and were additionally spot-checked against source where material.

## 1. Git baseline (observed: `git rev-parse HEAD`, `git branch --show-current`, `git status --short`)

- Branch: `master`
- HEAD: `616b7709fda144c2c52ceeb2c93fca7deebf8fd2` (unchanged since
  K1007-008 baseline; nothing committed by this assignment)
- `git status --short` (full, including untracked):

```
 M src/CMakeLists.txt
 M tests/CMakeLists.txt
?? assignments/K1007-006/
?? assignments/K1007-007-assignment.md
?? assignments/K1007-007/
?? assignments/K1007-008-assignment.md
?? assignments/K1007-008/
?? assignments/K1007-009/
?? src/generation/
?? src/preview/
?? tests/orbit_preview_acceptance.cmake
?? tests/snapshot_generation_acceptance.cmake
?? tests/test_generation.cpp
?? tests/test_orbit_preview.cpp
?? tests/test_snapshot_generation.cpp
```

The two ` M` entries are the pre-existing K1007-007/K1007-008 additive CMake
changes (test/CLI target registration), **not** modified by this assignment.
All untracked entries are prior-assignment work plus this assignment's own
folder; all are preserved untouched.

- `git diff --check`: clean (no trailing whitespace / conflict markers in
  tracked modifications).

## 2. Schema baseline (observed: direct reads of `migrations/`)

Migration files present (exactly three; no V004+ exists):

| File | Content (tables created) |
|---|---|
| `migrations/V001__foundation.sql` | `game_constants`, `catalog_sources`, `generation_runs` |
| `migrations/V002__bodies_and_orbits_core.sql` | `body_types`, `systems`, `system_catalog_ids`, `celestial_bodies`, `asteroid_field_properties` |
| `migrations/V003__provenance_and_clock.sql` | `catalog_observations`, `orbits`, `body_provenance`, `simulation_clock` |

13 tables total (+ `schema_migrations` bootstrapped by the runner). Exact
column/key/FK/CHECK definitions are quoted in `current-state-inventory.md` §1
from these files. Migration numbering for any future proposal therefore
starts at **V004** (confirmed).

Live-DB state claims (e.g., K1007-004 import counts: 8,514 catalog rows,
`schema_migrations` 3 rows V001–V003) are **inherited** from
`assignments/K1007-004/final-report.md` §6/§9; this assignment performed
**no database access** and did not re-verify them.

## 3. Toolchain / SDK baseline (observed: `build/*/CMakeCache.txt`)

- HishaFramework SDK: `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb`
  (via `CMAKE_PREFIX_PATH` in all five existing build dirs)
- MariaDB Connector/C: `/home/smithkt/.local/mariadb-connector-c/3.4.11`
  (via `MariaDBConnectorC_ROOT`)
- `build/debug` and `build/release`: configured with
  `KEPLER_ENABLE_LIVE_DB_TESTS=OFF`, `KEPLER_ENABLE_SCHEMA_TESTS=OFF`
- `build/integration`, `build/live-db`, `build/test-db`: live/schema opt-in
  directories — **not used** by this assignment (no live DB tests authorized)

## 4. Snapshot identity (observed: `sha256sum` vs committed sidecar)

`assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz`:

- sha256 `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3`
  — matches `pscomppars-k1007-004.csv.gz.sha256` sidecar
- 1,085,150 bytes — matches sidecar
- Uncompressed pin (from `tests/CMakeLists.txt` registration and K1007-008
  evidence): sha256 `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`,
  15,296,268 bytes. Re-verified this session only transitively, via the
  CTest acceptance runs below (the acceptance tests re-verify both pins on
  every run).

## 5. Protected-file inventory (must remain unmodified by this assignment)

- `migrations/V001__foundation.sql`, `V002__bodies_and_orbits_core.sql`,
  `V003__provenance_and_clock.sql`
- `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` (+ `.sha256`)
  — pinned NASA snapshot; read-only
- All prior assignment folders `assignments/K1007-001…K1007-008` and their
  evidence (read-only)
- `src/` and `tests/` tracked files and the pre-existing untracked
  `src/generation/`, `src/preview/`, test sources listed in §1
  (read-only for this assignment)
- `sessions/` (owner-managed, never written), `.local/` (secrets; contents
  never exposed in reports)
- `AGENTS.md`, root `CMakeLists.txt`, `.gitignore`

## 6. Offline CTest decision and result (REQ-009-001)

Decision: **run** the existing offline suites, because both `build/debug` and
`build/release` are already configured in the offline-safe mode (LIVE_DB
tests and schema-live tests are not registered — verified in the CMakeCache
values above and in `tests/CMakeLists.txt`, which registers them only behind
`KEPLER_ENABLE_LIVE_DB_TESTS` / `KEPLER_ENABLE_SCHEMA_TESTS`, both OFF), and
the test binaries postdate all current sources (binaries 2026-12-15 11:29–
11:31; newest source `src/preview/preview.cpp` 2026-12-15 10:51), so the
executed binaries correspond to the current tree. No rebuild was necessary.

Observed results (this session; `timeout --kill-after=5s 900s ctest
--output-on-failure`):

- `build/debug`: **11/11 passed**, total 42.32 s (incl.
  `kepler_snapshot_generation_acceptance` 1.97 s and
  `kepler_orbit_preview_acceptance` 40.08 s)
- `build/release`: **11/11 passed**, total 5.90 s

No live-database test exists in either run; no DB connection was made.

## 7. Observed vs inherited — explicit split

| Claim | Class | Basis |
|---|---|---|
| Schema DDL (13 tables, exact definitions) | **Observed** | direct migration-file reads this session |
| Snapshot pins | **Observed** | sha256sum this session (+ CTest re-verification) |
| Offline suites 11/11 in both configs | **Observed** | CTest run this session |
| Live DB contents (8,514 catalog rows etc.) | Inherited | K1007-004 final-report §6/§9; not re-verified (no DB access authorized) |
| 21 μ-mismatch flags / 213 drafts / 2 exclusions / classification counts | Inherited + spot-verified | K1007-008 `scientific-audit.md`; spot-verified against `src/generation/completion.cpp` flag strings and `tests/CMakeLists.txt` golden pins this session |
| K1007-007 pure-core behavior | Inherited + source-read | `src/generation/*.hpp/.cpp` read this session; behavior executed by the observed CTest runs |
| Migration runner semantics (checksum hard-fail, no auto-rollback) | Inherited + source-read | `src/db/migration_runner.hpp` header contract read this session |