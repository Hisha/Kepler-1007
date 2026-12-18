# K1007-007 — Phase 0 preflight evidence

Date: 2026-12-15. Recorded before any source edit.

## P-001 Repository baseline

- Branch: `master`; HEAD: `616b7709fda144c2c52ceeb2c93fca7deebf8fd2`
  ("K1007-005: Implement dedicated server and simulation foundation").
- `git status --short` at preflight: only untracked paths
  `assignments/K1007-006/` and `assignments/K1007-007-assignment.md`
  (owner-placed authorization file). No tracked file modified; no other
  untracked files. Unrelated work preserved.
- Note: the kickoff path `assignments/K1007-007/assignment.md` did not exist
  at start; the authorization was delivered as
  `assignments/K1007-007-assignment.md` and copied verbatim into
  `assignments/K1007-007/assignment.md` (deliverable per assignment §4).
  sha256 of both copies: `50191045cd9b4d389fe028b105071d01d2c30b864f1aa43e354a28f467a0647d`.

## P-002 Toolchain and SDK

- Compiler: `c++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0`.
- CMake: 4.2.3 (project requires >= 3.20; conventions C++20,
  `CMAKE_CXX_EXTENSIONS OFF`).
- HishaFramework SDK: installed prefix
  `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb` (version 0.2.x, variant
  "mariadb"), supplied externally via `CMAKE_PREFIX_PATH` — never hardcoded
  (root `CMakeLists.txt` comment block; existing build caches confirm the
  same prefix for Debug and Release).
- MariaDB Connector/C root used by existing caches:
  `/home/smithkt/.local/mariadb-connector-c/3.4.11`.
- The K1007-007 pure core adds **no new SDK component**: the generation
  core is pure C++20 (no I/O, no database); existing tests link SDK targets
  only where the code under test touches SDK types.

## P-003 Baseline test run (pre-change)

- Debug: `cd build/debug && ctest` → **8/8 passed** (all existing tests).
- Release: `cd build/release && ctest` → **8/8 passed**.
- Live-DB/schema tests remain OFF by default (`KEPLER_ENABLE_LIVE_DB_TESTS`,
  `KEPLER_ENABLE_SCHEMA_TESTS`); not registered in the routine suites.
- Fresh clean Debug/Release builds + CTest are re-run in Phase 4 after the
  implementation (the baseline binaries predate this assignment but no
  tracked source changed since K1007-005, so the baseline is valid).

## P-004 Pinned snapshot identity (verified, no network)

- Uncompressed snapshot `build/catalog-cache/pscomppars-k1007-004.csv`:
  sha256 `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`,
  15,296,268 bytes — matches `pscomppars-k1007-004.meta` and the K1007-004
  pin.
- Committed artifact `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz`:
  sha256 `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3`
  — matches the committed `.sha256` file.
- No NASA network acquisition performed at any point in this assignment.

## P-005 Source-fact verification (K1007-006 hypotheses tested against the
## actual pinned snapshot + selection manifest, read-only)

Method: Python read-only pass over
`build/catalog-cache/pscomppars-k1007-004.csv` restricted to the 101 hosts
of `assignments/K1007-004/selection-manifest.csv`. Results:

| fact | verified value | K1007-006 design claim |
|---|---|---|
| selected systems | 101 | 101 |
| selected planets | 215 | 215 |
| hosts without `st_mass` | 2: `2MASS J11011926-7732383`, `2MASS J16262785-2625152` | same 2 |
| planets of mass-less hosts | 2: `2MASS J11011926-7732383 b`, `KOINTREAU-4 b` | same 2 |
| planets with neither P nor a | 0 | 0 (R-CMP-A3 unreachable) |
| a missing, P present | 17; all 17 hosts have `st_mass` | 17 (R-CMP-A2 feasible) |
| P missing, a present | 18; 16 hosts have `st_mass` (2 mass-less) | 16/18 |
| Kepler-1007 b | incl 89.94, e = 0 (reported), pl_orbtper absent, a = 0.048 AU, P = 5.185002073 d | frame/phase worked example |
| observed `pl_orbincl` > 90° | 6 values (95, 111, 116.3, 141, 146.7, 164.5) | 6 values preserved verbatim |
| observed counts /215 | pl_orbper 197, pl_orbsmax 198, pl_orbeccen 178, pl_orbtper 77, pl_orbincl 117, pl_bmasse 215 | identical to gap analysis |
| multi-star systems (sy_snum >= 2) | 15 | 15 |

Conclusion: the K1007-006 prediction of **213 eligible planet-orbit drafts
and 2 excluded host-mass cases** is consistent with the actual source. Per
REQ-007-009 these remain *hypotheses exercised by the acceptance test*, not
blindly hardcoded constants: the snapshot acceptance test recomputes
everything from the pinned bytes and fails closed on any divergence.

## P-006 Scope inventory (files inspected before editing)

- Authority documents read in full: `AGENTS.md`; K1007-006
  `assignment.md` (via final report/progress registers),
  `architecture-proposal.md`, `generation-rules.md`,
  `reference-frame-and-provenance.md`, `data-gap-analysis.md`,
  `schema-review.md` (§6 proposed DDL), `implementation-roadmap.md` (G0/G5 +
  proposed K1007-007 slice), `final-report.md`, `assignment-progress.md`
  (OD-1…OD-8 and OQ-1…OQ-6 registers), revision evidence files;
  `.opencode/skills/hishaframework/SKILL.md` (no new SDK component needed).
- Source contracts verified in code (not design prose):
  `src/catalog/csv_parser.hpp` (strict RFC 4180 + snapshot contract),
  `src/catalog/selection.hpp` (deterministic 101-system selection,
  parameterized `target_system_count`), `src/catalog/normalize.hpp/.cpp`
  (strict bounds table, unit literals: `solar_mass`, `day`, `AU`, `BJD`,
  `deg`, `earth_mass`; `not_reported` status; D-ERRSIGN uncertainty
  convention), `src/catalog/snapshot.hpp` (checksum-pinned cache),
  `src/db/orbit_rules.hpp` (R1–R6 validator, `validate_orbit_elements`,
  `canonicalize_angle_deg`, `Limits{12,20,15}` — known conflict tracked in
  schema-review §4.2, **not touched here**), `tests/CMakeLists.txt`
  (registration conventions), migrations V001–V003 (orbits CHECKs;
  `catalog_observations` columns).
- No migration file, seed DML, server startup path, importer behavior, or
  completed-assignment file was modified (verified again in Phase 4).

## P-007 Database

No database was accessed for this preflight beyond what the K1007-006
evidence already records; K1007-007 tests are offline/read-only by design
(pinned snapshot + committed fixtures). No migrations run; no DB writes.

## Stop condition

No conflict found between the assignment, the binding K1007-006 decisions
(OD-1…OD-8, OQ-1…OQ-6 as recorded in K1007-006 progress Part II §6/§8), and
the repository state. **Proceeding.**