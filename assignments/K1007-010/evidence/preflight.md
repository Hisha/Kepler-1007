# K1007-010 — Phase 0 preflight evidence (observed 2026-12-16)

All items below were observed directly this session (commands recorded).
Inherited claims are marked as such.

## 1. Git baseline (observed: `git rev-parse HEAD`, `git status --short`)

- Branch: `master`
- HEAD: `616b7709fda144c2c52ceeb2c93fca7deebf8fd2` (unchanged since K1007-009)
- `git status --short` at assignment start:

```
 M src/CMakeLists.txt
 M tests/CMakeLists.txt
?? assignments/K1007-006/
?? assignments/K1007-007-assignment.md
?? assignments/K1007-007/
?? assignments/K1007-008-assignment.md
?? assignments/K1007-008/
?? assignments/K1007-009/
?? assignments/K1007-010-assignment.md
?? src/generation/
?? src/preview/
?? tests/orbit_preview_acceptance.cmake
?? tests/snapshot_generation_acceptance.cmake
?? tests/test_generation.cpp
?? tests/test_orbit_preview.cpp
?? tests/test_snapshot_generation.cpp
```

The two ` M` entries are the pre-existing K1007-007/008 additive CMake
changes (test/CLI target registration) — **pre-existing, not made by this
assignment, preserved**. All untracked entries are prior-assignment
(K1007-006…009) work plus this assignment's own folder; all preserved
untouched. `sessions/` and `.local/` untouched.

Assignment file identity:

- `assignments/K1007-010-assignment.md` sha256
  `36821bf16d806d01372d453fb3f359455f7f9c93f0a06dacfa736da1d745a9a3`
- installed copy `assignments/K1007-010/assignment.md` — identical hash
  (verified by `sha256sum` on both; `cp` performed, content unchanged).

## 2. Schema baseline (observed: direct reads + `sha256sum migrations/*`)

Migration files present before this assignment (exactly three; no V004+):

| File | Tables created | sha256 |
|---|---|---|
| `V001__foundation.sql` | game_constants, catalog_sources, generation_runs | `1fd74db2dac48eac7bf61143e37dcf2d2b73b1af54321c907848416ef4b2af2f` |
| `V002__bodies_and_orbits_core.sql` | body_types, systems, system_catalog_ids, celestial_bodies, asteroid_field_properties | `94994b67d6670ff2e9a03a243d1af26dc92fed26c9bf4a1a854c204da062da62` |
| `V003__provenance_and_clock.sql` | catalog_observations, orbits, body_provenance, simulation_clock | `3994a8174924740913a9e069424f412cd6fdc4cf3b02e7c8c5b09ec29aa1340d` |

13 tables total (+ `schema_migrations` bootstrapped by the runner). These
hashes are the protected baseline: they must be identical at final audit.
Live-DB state claims (K1007-004 import: 8,514 catalog rows; schema_migrations
3 rows) are **inherited** from K1007-004 final-report §6/§9; this assignment
performed **no database access** and did not re-verify them.

FK targets used by the K1007-009 proposal were verified present in V001–V003:
`generation_runs(run_id)`, `systems(system_id)`, `catalog_sources(source_id)`,
`catalog_observations(observation_id)`, `celestial_bodies(body_id)`. The
`orbits.mu_source` ENUM vocabulary
(`catalog_gm,derived_from_parent_mass,derived_from_relative_orbit,generated,
estimated`) matches the V004 `mu_source` ENUM exactly (one vocabulary, no
new enum). R6 range CHECKs in `orbits` (a>0, 0≤e<1, 0≤i≤180, [0,360) angles,
epoch≥0, μ>0) are mirrored by the V004 `ck_sol_*` family.

## 3. Toolchain / SDK baseline (observed: `build/*/CMakeCache.txt`)

- cmake 4.2.3, ctest 4.2.3, g++ (GCC) 15.2.0
- HishaFramework SDK: `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb`
  (0.2.x installed package, via CMAKE_PREFIX_PATH)
- MariaDB Connector/C: `/home/smithkt/.local/mariadb-connector-c/3.4.11`
- `build/debug` + `build/release`: configured with
  `KEPLER_ENABLE_LIVE_DB_TESTS=OFF`, `KEPLER_ENABLE_SCHEMA_TESTS=OFF`
  (no live-DB/schema test registered — verified in cache and in
  `tests/CMakeLists.txt`, which registers them only behind those flags)
- `build/integration`, `build/live-db`, `build/test-db`: live/schema opt-in
  directories — **not used** by this assignment (no DB access authorized).

## 4. Snapshot identity (observed: `sha256sum`)

`assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz`:

- gz sha256 `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3`
  — matches the committed sidecar; 1,085,150 bytes.
- uncompressed pin `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`
  (15,296,268 bytes), re-verified by the acceptance CTest runs below on
  every execution (both acceptance scripts re-verify both pins).
- Snapshot is read-only for this assignment; never modified, never
  re-downloaded.

## 5. Protected-file inventory (must remain unmodified)

- `migrations/V001__foundation.sql`, `V002__bodies_and_orbits_core.sql`,
  `V003__provenance_and_clock.sql` (hashes above)
- `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` (+ `.sha256`)
- All prior assignment folders `assignments/K1007-001…K1007-009` and their
  evidence (read-only)
- Pre-existing untracked/modified work listed in §1 (read-only except the
  additive CMake registrations this assignment may add)
- `src/` importer/server/simulation behavior, `kepler1007-orbit-preview`
  behavior, existing tests (no weakening)
- `sessions/` (owner-managed), `.local/` (secrets; contents never exposed),
  `AGENTS.md`, root `CMakeLists.txt`, `.gitignore`

## 6. Safe offline CTest baseline (REQ-010-001b)

Precondition verified first: both build dirs have LIVE_DB and schema tests
OFF (§3), so the registered suites contain no live-DB test. Binaries
(postdate all current sources — `find src tests migrations -newer
build/debug/tests/kepler_validation_generation` returned nothing).

Commands and results (this session):

```
cd build/debug && timeout --kill-after=5s 900s ctest --output-on-failure
→ exit 0; 100% tests passed, 0 tests failed out of 11; total 39.37 s
  (incl. kepler_snapshot_generation_acceptance 1.77 s,
   kepler_orbit_preview_acceptance 37.37 s)

cd build/release && timeout --kill-after=5s 900s ctest --output-on-failure
→ exit 0; 100% tests passed, 0 tests failed out of 11; total 5.53 s
```

No live-database test appears in either run; no DB connection was made.

## 7. Authority check (stop-on-conflict)

No conflicting authority found: K1007-009 design documents, the K1007-010
assignment's OD-1…OD-5/migration-plan bullets, and the actual repo sources
are mutually consistent (field names, enums, DTO shapes, migration grammar).
No blocker; proceeding to Phase 1.
