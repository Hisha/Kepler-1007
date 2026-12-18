# K1007-008 — Phase 0 preflight evidence

Date: 2026-12-15. Recorded before any source edit. All commands actually
executed on this machine; outputs are real, not transcribed from prior
assignments (prior pins re-verified live).

## 1. Repository baseline

- Branch: `master`; HEAD: `616b770` ("K1007-005: Implement dedicated server
  and simulation foundation") — unchanged since K1007-005; K1007-006/007
  work is uncommitted by design (no staging/commits authorized).
- `git status --short` at preflight (recorded verbatim):

  ```
   M tests/CMakeLists.txt
  ?? assignments/K1007-006/
  ?? assignments/K1007-007-assignment.md
  ?? assignments/K1007-007/
  ?? assignments/K1007-008-assignment.md
  ?? src/generation/
  ?? tests/snapshot_generation_acceptance.cmake
  ?? tests/test_generation.cpp
  ?? tests/test_snapshot_generation.cpp
  ```

  (`assignments/K1007-008/` added by this assignment's Phase 0 setup.)
  All pre-existing work preserved: `tests/CMakeLists.txt` modification is the
  K1007-007 additive registration (+61 lines); `src/generation/` and the
  two generation test files are the K1007-007 pure core. No stash entries.
- Kickoff path note: the assignment was delivered as
  `assignments/K1007-008-assignment.md` (owner-placed); copied verbatim to
  `assignments/K1007-008/assignment.md` (deliverable per §3). sha256 of both
  copies: `4db109dd59641eaab4e4ba91b972a030f0e9fefa249cfefdff4f82b5e8c0ea48`.

## 2. Pinned snapshot identity (re-verified live, read-only)

| Pin | Value | Verification |
|---|---|---|
| gz sha256 | `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3` | `sha256sum` matches committed `.sha256` sidecar |
| gz bytes | 1085150 | `ls` |
| uncompressed sha256 | `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c` | `gzip -dc \| sha256sum` |
| uncompressed bytes | 15296268 | `gzip -dc \| wc -c` |

No NASA network acquisition performed at any point in this assignment.

## 3. Baseline test execution (pre-change, Phase 0)

Commands (repository root):

```
cmake -S . -B build/debug   -DCMAKE_BUILD_TYPE=Debug   -DCMAKE_PREFIX_PATH=/home/smithkt/.local/hisha-sdk/0.2.1-mariadb
cmake --build build/debug   -j8
ctest --test-dir build/debug --output-on-failure
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/home/smithkt/.local/hisha-sdk/0.2.1-mariadb
cmake --build build/release -j8
ctest --test-dir build/release --output-on-failure
```

Results (actual, 2026-12-15):

| Configuration | Build | CTest |
|---|---|---|
| Debug | exit 0 | **10/10 passed** (exit 0, 1.93 s) |
| Release | exit 0 | **10/10 passed** (exit 0, 0.39 s) |

The 10 tests: kepler_negative_host_failure, kepler_positive_sdk_integration,
kepler_negative_package_discovery, kepler_negative_database_configuration,
kepler_validation_orbit_rules, kepler_validation_catalog,
kepler_validation_server, kepler_server_negative_startup,
kepler_validation_generation, kepler_snapshot_generation_acceptance.
Live-DB/schema tests remain OFF by default (not registered).

## 4. Toolchain and SDK

| Item | Value |
|---|---|
| Compiler | g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0 |
| CMake | 4.2.3 (project requires >= 3.20) |
| SDK | HishaFramework 0.2.1-mariadb at `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb` (external prefix; the pure generation core links no SDK library) |
| Platform | Linux x86-64 baseline target (no `-march`; no FMA contraction) |

## 5. Protected artifacts (must not change)

- `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` (+ `.sha256`)
  — read-only; hashes above recorded for the Phase 4 re-verification.
- `migrations/V001…V003*.sql` — read-only context; no migration executed.
- `assignments/K1007-001…K1007-007/` completed documents — read-only.
- `sessions/`, `.local/` — untouched (owner-managed).

## 6. Authority inspection summary

Read in full or targeted sections before editing (see progress log §2 for the
complete list): K1007-008 assignment; root AGENTS.md; HishaFramework skill;
K1007-006 OD/OQ registers + reference-frame-and-provenance.md +
generation-rules.md §2/§5; K1007-007 contracts/progress/final-report/
verification/preflight; `src/generation/` core (config, orbital_math,
completion, observations headers + completion.cpp in full); `src/catalog/`
parser/selection/normalize/snapshot headers; `tests/CMakeLists.txt`;
`tests/test_snapshot_generation.cpp` pipeline.

## 7. Database

No database accessed for preflight. No migrations run. No DB writes. All
K1007-007/008 test paths are offline/read-only by design.

## Stop condition

No conflict found between the assignment and the binding K1007-006 decisions
(OD-1…OD-8 approved as revised; OQ-1…OQ-6 open questions recorded but none
blocking this slice). The 21-flag mu-mismatch claim is treated as a
hypothesis to reproduce from source bytes, not as established fact.
**Proceeding to Phase 1.**