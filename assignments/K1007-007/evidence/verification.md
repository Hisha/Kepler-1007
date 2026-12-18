# K1007-007 — Verification evidence (Phase 4)

All results below were produced by commands actually executed on this
machine on 2026-12-15. Nothing here is inferred or copied from prior
assignments except the pinned artifact identity (re-verified live).

## 1. Environment

| Item | Value |
|---|---|
| Platform | Linux x86-64 (baseline target; no `-march`, so no FMA contraction) |
| Compiler | g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0 |
| CMake | 4.2.3 |
| SDK | HishaFramework 0.2.1-mariadb at `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb` (external `CMAKE_PREFIX_PATH`; not needed by the new pure test targets) |
| Git baseline | branch `master`, HEAD `616b770` (unchanged by this assignment; nothing staged, nothing committed) |
| Baseline suites (Phase 0) | CTest 8/8 Debug + 8/8 Release before any K1007-007 change |

## 2. Pinned artifact identity (re-verified live, Phase 0 and Phase 4)

Source: committed `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz`
(tracked by git; read-only throughout this assignment).

| Pin | Value | Verified |
|---|---|---|
| gz sha256 | `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3` | `sha256sum` + `cmake -E sha256sum` (acceptance script) — matches the committed `.sha256` sidecar |
| gz bytes | 1085150 | `stat` / `file(SIZE)` |
| uncompressed sha256 | `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c` | `gzip -dc \| sha256sum` (Phase 0 probe) and inside the acceptance binary via `catalog::Sha256::hex_of` |
| uncompressed bytes | 15296268 | `wc -c` / acceptance binary |
| rows | 6477 data rows + 1 header | parse + `wc -l` |

## 3. Ground-truth measurement of the 213/2 hypotheses (P-005)

Before pinning any assertion, the full pure pipeline was executed over the
actual decompressed artifact bytes (scratch probe, throwaway; not part of
the repo). Measured results:

```
bytes=15296268
rows=6477 cols=73
selection.ok=1 systems=101 rejections=218
hosts=101
planets_total=215
eligibility.records=101 eligible=99
EXCLUDED '2MASS J11011926-7732383' code=host_mass_unavailable
EXCLUDED '2MASS J16262785-2625152' code=host_mass_unavailable
drafts=213  completed=213 uncompleted=0 blocked=0
observed st_mass(hosts)=99 orbper=197 orbsmax=198 orbeccen=178
         orbtper=77 orbincl=117 bmasse=215
r6_violations=0 epoch_nonzero=0 elem_count_wrong=0 shape_wrong=0
drafts_without_observed=13
flags total=22 mu_mismatch=21 low_quality_tperi=1
malformed_selected_total=0
double_run_identical=yes shuffled_identical=yes
```

The K1007-006 prediction (213 eligible planet-orbit drafts, 2 excluded
host-mass cases) is therefore CONFIRMED by the actual source bytes and is
asserted from those bytes in the acceptance test (not hardcoded without
measurement). The two excluded hosts are exactly the two known
`st_mass`-missing systems; their two planets produce no drafts (the gate
is real, no placeholder substitution).

Six observed inclinations above 90° were measured and pinned (all preserved
verbatim in the sky frame): 14 Her b 146.7, HD 145675 c 116.3, 51 Eri b 141,
HD 181433 c 111, HD 181433 d 164.5, HIP 41378 g 95. Four further
generated inclinations above 90° (Kepler-451 d, 61 Vir b, 61 Vir d,
BD+48 740 b) carry the system-plane frame — observed and generated values
are never conflated.

Kepler-1007 b (from the real bytes): state completed,
`a = 0.048 AU = 7180697793.6000004 m` (observed, verbatim), `e = 0`
**observed** with source key `planet:Kepler-1007 b:pl_orbeccen` (the
reported value, NOT the generated-e=0 assumption), `i = 89.94°` observed in
the sky frame, `mu = 7.2834028426255786e+19` via R-CMP-MU1
(relative-orbit inversion, exactly `4π²a³/P²` with P = 5.185002073 d),
`epoch_game_us = 0` (R-CMP-EP1), Ω/ω/M0 generated (no source anchor),
dominant observation `planet:Kepler-1007 b:pl_orbsmax`.

## 4. Determinism evidence

- Double-run and shuffled-input (reversed host order) canonical texts are
  byte-identical, both in the unit suite and over the real snapshot.
- Pinned canonical sha256 evidence values (seed 20261215, default v1
  config, this platform):
  - drafts: `0b27f26b1d2bf341520d8f08310d814fe83671e0c7371a7195a19613abf6a0a5`,
    606978 bytes;
  - eligibility: `d959ce70a3197810a0e63b2ddadb0894b3c0585eef759884c7c2a4c4a77c16d6`,
    30227 bytes.
- These hashes were measured identical at `-O0` and `-O2` on this machine
  (two separate probe builds over the real snapshot), and the acceptance
  test passes under both the Debug (`-g`) and Release (`-O2`-equivalent
  CMake flags) CMake configurations. The project targets baseline x86-64
  (no `-march`/`-mfma`), so no FMA contraction can differ between
  optimization levels. The hash pin is a same-platform evidence contract,
  recorded as a limitation in `final-report.md`.
- Different seed (20261216) produces different canonical output (unit
  suite), confirming seed sensitivity is real.

## 5. Build and test execution (Phase 4)

Commands (run from the repository root):

```
cmake -S . -B build/debug   -DCMAKE_BUILD_TYPE=Debug   -DCMAKE_PREFIX_PATH=/home/smithkt/.local/hisha-sdk/0.2.1-mariadb
cmake --build build/debug   -j$(nproc)
ctest --test-dir build/debug --output-on-failure
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/home/smithkt/.local/hisha-sdk/0.2.1-mariadb
cmake --build build/release -j$(nproc)
ctest --test-dir build/release --output-on-failure
```

Results (actual):

| Configuration | Build | CTest | New tests |
|---|---|---|---|
| Debug | exit 0, no warnings in new code | **10/10 passed** (exit 0), total 1.95 s | `kepler_validation_generation` 0.01 s; `kepler_snapshot_generation_acceptance` 1.71 s |
| Release | exit 0 | **10/10 passed** (exit 0), total 0.38 s | `kepler_validation_generation` 0.00 s; `kepler_snapshot_generation_acceptance` 0.28 s |

Direct binary runs (Debug binaries, real snapshot path):

- `kepler_validation_generation`: **176/176 checks passed** —
  `ALL GENERATION CHECKS PASSED`, exit 0.
- `kepler_snapshot_generation_acceptance`: **60/60 checks passed** —
  `SNAPSHOT ACCEPTANCE: ALL CHECKS PASSED`, exit 0.

The full Debug/Release suites (10 tests each) include the eight pre-existing
tests (negative host failure, positive SDK integration, negative package
discovery, negative database configuration, orbit-rules validation, catalog
validation, server-core validation, server negative startup) — all still
pass, confirming no regression to server/importer behavior.

Release checks do not use `assert`: every check in both new test binaries
is an explicit `record_check` result inspection that remains active in
Release (same harness pattern as the existing suites).

## 6. Negative / fail-closed evidence

- **Corrupted snapshot input**: feeding the acceptance binary a truncated
  copy (1000000 bytes) of the real snapshot exits **1** with
  `FAILED: snapshot byte count matches the K1007-004 pin` /
  `snapshot size 1000000 != 15296268` — the pin fails closed before any
  pipeline work.
- **Harness mutation check**: a scratch copy of `test_generation.cpp` with
  one golden vector mutated (splitmix64(0) expectation flipped in the last
  nibble) compiles and exits **1** with `FAILED: splitmix64(0): ...` and
  `175/176 checks passed / 1 check(s) FAILED` — proving the CHECK harness
  reports failures rather than passing silently. (Scratch artifact only;
  the repository test was not modified.)
- **In-suite negative paths** (all exercised by `kepler_validation_generation`):
  missing/zero/negative/wrong-unit host mass excluded with stable reason
  codes; malformed values rejected at property level; out-of-bounds
  eccentricity (e ≥ 1) rejected, not zeroed; wrong unit literal ⇒ Blocked
  `unexpected_unit` (value never reinterpreted); no scale element ⇒
  Uncompleted `no_scale_element` with no fabricated provenance; P-derivation
  without host mass ⇒ Blocked (no placeholder); mu cross-check beyond
  tolerance ⇒ flagged, observed values preserved; empty band policy,
  inverted mass window, zero total frequency, NaN anchor ⇒ config
  validation rejects.
- **Suite-level negatives** (pre-existing, still green): T2 SDK failure
  path, T3 package-discovery disabled ⇒ configuration fails (WILL_FAIL),
  T4 database misconfiguration rejection, server negative startup.

## 7. Repository and data safety audit (Phase 4)

- `git status --short` after all work: only `tests/CMakeLists.txt`
  modified (+61 lines, additive: the two new test targets) plus untracked
  additions — `assignments/K1007-007/` (this assignment's docs/evidence),
  `src/generation/` (11 pure files), `tests/test_generation.cpp`,
  `tests/test_snapshot_generation.cpp`,
  `tests/snapshot_generation_acceptance.cmake`; and the pre-existing
  owner-placed untracked `assignments/K1007-006/` and
  `assignments/K1007-007-assignment.md` (untouched).
- `git diff --check`: clean (exit 0, no whitespace errors).
- Nothing staged, nothing committed, no branch/history change.
- No database was contacted: the new tests link no SDK library and open no
  connection; no migration was run; no migration SQL or seed DML added.
- NASA source artifacts unchanged: `assignments/K1007-004/artifacts/`
  files were only read (sha256 re-verified identical); decompressed copies
  were written exclusively under Git-ignored `build/<config>/tests/` and
  scratch `/tmp/opencode/`.
- Server/importer behavior unchanged: no production source under `src/`
  other than the new `src/generation/` files was touched; existing suites
  (including the server negative-startup and catalog suites) pass in both
  configurations.

## 8. Requirement → evidence mapping

| Register IDs | Evidence |
|---|---|
| R001–R005 (eligibility/selection) | `kepler_validation_generation` reason-code, boundary, duplicate/missing-identity, ordering, and no-placeholder cases; snapshot acceptance 99/2 result |
| R006–R008 (input contract) | adapter state cases (missing ≠ malformed ≠ observed; units; D-ERRSIGN uncertainty; source keys); offline-only code inspection |
| R009–R016 (completion/frames/provenance) | Kepler-1007-b fixtures (observed-vs-generated e, 89.94° sky frame, unknown Ω, timing present/absent, MU1/MU2, EP1), gap and fail-closed fixtures, R6 re-validation, shape invariants; snapshot acceptance real-bytes case |
| R017–R018 (contract/determinism) | vocabulary-vs-DDL token checks; double-run + shuffled byte-identity; pinned canonical hashes; -O0/-O2 equality |
| R019–R020 (validation/fail-closed) | bad unit/malformed/out-of-range fixtures; mu cross-check flag-not-overwrite; Uncompleted/Blocked reason codes |
| R021–R022 (conventions/coverage) | additive-only diff; coverage audit against the REQ-007-009 case list (all present) |
| R023–R024 (snapshot acceptance / both configs) | `kepler_snapshot_generation_acceptance` 60/60 in Debug and Release; 10/10 both suites |
| R025–R029 (docs/safety) | this file, `assignment-progress.md`, `final-report.md`; git audit above |

## 9. Limitations recorded

1. The canonical-text sha256 pins are a same-platform evidence contract
   (GCC 15.2.0, baseline x86-64, this repository's default config v1 and
   seed 20261215). They are not portable across compilers/optimization
   models that change FP evaluation (e.g. `-ffast-math`, `-march` with
   FMA); any such change must re-pin them after owner review.
2. Analytic orbital screening only: no N-body stability claim is made
   (REQ-007-007 boundary restated in `contracts.md`).
3. No persistence path exists yet by assignment design: drafts are
   in-memory only; `orbit_element_provenance` / `catalog_eligibility`
   tables are NOT created.
