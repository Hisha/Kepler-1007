# K1007-008 — Phase 4 verification record

All commands were executed 2026-12-15 from the repository root
`/home/smithkt/git/Kepler-1007` unless stated otherwise. Exit codes are
recorded as observed. No network access, no database access, no migration,
no staging, no commit at any point.

## 1. Environment

| Component | Value |
|---|---|
| Compiler | `g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0` |
| CMake | `cmake version 4.2.3` |
| HishaFramework SDK | 0.2.1-mariadb at `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb` (read-only) |
| MariaDB Connector/C | 3.4.11 at `/home/smithkt/.local/mariadb-connector-c/3.4.11` (shared `libmariadb.so`; used only by the pre-existing server target, never by the preview CLI) |
| Git baseline | branch `master`, HEAD `616b770`; nothing staged or committed |

## 2. Protected pinned artifact (read-only, re-verified after all work)

```
$ sha256sum assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz
6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3  .../pscomppars-k1007-004.csv.gz
$ stat -c '%s' assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz
1085150
```

Matches the pin recorded in `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz.sha256`
(verified against the sidecar file itself, which also pins the uncompressed
snapshot: sha256 `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`,
15296268 bytes).

Decompressed snapshot used for previews and tests:

```
$ gzip -dc assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz | sha256sum
0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c  -
$ sha256sum /tmp/opencode/k1007-004-snapshot.csv
0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c  /tmp/opencode/k1007-004-snapshot.csv
$ stat -c '%s' /tmp/opencode/k1007-004-snapshot.csv
15296268
```

The decompressed copy is byte-identical to the pinned uncompressed snapshot.
The `kepler_orbit_preview_acceptance` CTest script re-verifies both pins and
re-extracts into its own work directory on every run.

## 3. Clean Debug and Release configure/build

Both build directories were deleted and recreated from scratch (clean
builds; no incremental reuse). Canonical configure (the same flags the
baseline and K1007-007 used, per `build/release/CMakeCache.txt` history and
`assignments/K1007-002/evidence/phase-b-verification.md`):

```
cmake -S . -B build/debug \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH=/home/smithkt/.local/hisha-sdk/0.2.1-mariadb \
  -DMariaDBConnectorC_ROOT=/home/smithkt/.local/mariadb-connector-c/3.4.11
cmake -S . -B build/release \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=/home/smithkt/.local/hisha-sdk/0.2.1-mariadb \
  -DMariaDBConnectorC_ROOT=/home/smithkt/.local/mariadb-connector-c/3.4.11
```

- Debug configure: exit 0. Note: an initial clean attempt that omitted
  `-DMariaDBConnectorC_ROOT` failed with the documented diagnostic
  `HishaFramework component MariaDB requires shared MariaDB Connector/C
  >= 3.4.11; set MariaDBConnectorC_ROOT to its installation prefix`
  (expected fail-closed behavior; the root CMakeLists.txt documents the
  external supply). With the canonical flags, `find_package(HishaFramework
  0.2 CONFIG REQUIRED COMPONENTS Core DatabaseHost MariaDB Runtime)`
  resolves successfully.
- Release configure: exit 0.
- Debug build `cmake --build build/debug -j$(nproc)`: exit 0, all targets
  built including `kepler1007-orbit-preview` and
  `kepler_orbit_preview_acceptance`.
- Release build `cmake --build build/release -j$(nproc)`: exit 0, same.
- No compiler warnings/errors surfaced in the final builds; no SDK files
  were modified.

## 4. Full CTest, both configurations

### Debug (clean build)

```
$ cd build/debug && timeout --kill-after=10s 1200s ctest --output-on-failure
 1/11 Test  #1: kepler_negative_host_failure ............   Passed
 2/11 Test  #2: kepler_positive_sdk_integration .........   Passed
 3/11 Test  #3: kepler_negative_package_discovery .......   Passed
 4/11 Test  #4: kepler_negative_database_configuration ...   Passed    0.00 sec
 5/11 Test  #5: kepler_validation_orbit_rules ...........   Passed
 6/11 Test  #6: kepler_validation_catalog ...............   Passed
 7/11 Test  #7: kepler_validation_server ................   Passed
 8/11 Test  #8: kepler_server_negative_startup ..........   Passed    0.02 sec
 9/11 Test  #9: kepler_validation_generation ............   Passed
10/11 Test #10: kepler_snapshot_generation_acceptance ....   Passed    1.72 sec
11/11 Test #11: kepler_orbit_preview_acceptance ..........   Passed   37.62 sec

100% tests passed, 0 tests failed out of 11
Total Test time (real) =  39.80 sec
```

### Release (clean build)

```
$ cd build/release && timeout --kill-after=10s 1200s ctest --output-on-failure
 1/11 Test  #1: kepler_negative_host_failure ............   Passed
 2/11 Test  #2: kepler_positive_sdk_integration .........   Passed
 3/11 Test  #3: kepler_negative_package_discovery .......   Passed
 4/11 Test  #4: kepler_negative_database_configuration ...   Passed
 5/11 Test  #5: kepler_validation_orbit_rules ...........   Passed    0.01 sec
 6/11 Test  #6: kepler_validation_catalog ...............   Passed    0.01 sec
 7/11 Test  #7: kepler_validation_server ................   Passed    0.01 sec
 8/11 Test  #8: kepler_server_negative_startup ..........   Passed    0.02 sec
 9/11 Test  #9: kepler_validation_generation ............   Passed    0.00 sec
10/11 Test #10: kepler_snapshot_generation_acceptance ....   Passed    0.30 sec
11/11 Test #11: kepler_orbit_preview_acceptance ..........   Passed    4.97 sec

100% tests passed, 0 tests failed out of 11
Total Test time (real) =   5.60 sec
```

Baseline was 10/10 in both configurations (Phase 0 preflight). The only
addition is `kepler_orbit_preview_acceptance` (test #11); all ten baseline
tests pass unchanged in both configurations. Live-DB/schema tests remain
OFF by default; the suite is deterministic and offline.

## 5. Permanent regression tests (`tests/test_orbit_preview.cpp`)

Acceptance binary `kepler_orbit_preview_acceptance` (registered via
`tests/orbit_preview_acceptance.cmake`, CTest TIMEOUT 300, pass condition
`kepler_orbit_preview_acceptance: PASS`):

```
$ build/debug/tests/kepler_orbit_preview_acceptance \
    /tmp/opencode/k1007-004-snapshot.csv /tmp/opencode/k1007-008-test-work
kepler_orbit_preview_acceptance: 276/276 checks passed
kepler_orbit_preview_acceptance: PASS
$ echo $?
0
```

- 276/276 checks passed against the pinned snapshot (Release binary also
  exercised via CTest; Debug direct run above).
- Idempotent: re-running in the same work directory passes again (stale
  outputs are removed/replaced by the harness, not appended).
- Checks are real runtime assertions (exit codes, stdout/stderr needles,
  JSON structure, byte-level determinism), not compiled out by `assert`
  (Release build executes the same binary; CTest Release run above).
- Coverage per `preview-contract.md` §9: CLI subprocess exit codes
  (0/2/3/4/5 paths), stdout/stderr diagnostics, JSON schema shape,
  deterministic reruns (byte-identical output, seed-independent), shuffled
  input rows (byte-identical after `input_sha256` normalization — the
  recorded-input hash legitimately differs, rationale documented in the
  test), `--output` overwrite refusal without `--force` and acceptance
  with `--force`, invalid/corrupted pins, malformed-value property-level
  rejection, μ/frame/phase golden cases (Kepler-1007 b, 11 Com b, 14 And b,
  1RXS J160929.1-210524 b, HIP 41378, 55 Cnc B b/c, KOINTREAU-4 b),
  excluded-host no-placeholder path, non-ASCII designation rejection,
  quarter-day epoch cases and 1e-9 round-trip bound, and an in-process μ
  cross-check cross-verified against CLI JSON output (algorithm_version
  0.1.0 coupling documented).

## 6. Independent real-subprocess CLI acceptance (beyond CTest)

Binary under test: `build/release/src/kepler1007-orbit-preview`. Input:
pinned snapshot (section 2). All invocations are real subprocesses.

| Invocation | Exit | Observed |
|---|---|---|
| `--help` | 0 | usage text |
| `--snapshot <csv> --format json` (summary) | 0 | bounded summary, see below |
| `--snapshot <csv> --system "Kepler-1007" --format json` | 0 | system mode, 1 draft |
| `--snapshot <csv> --planet "Kepler-1007 b" --format json` | 0 | planet mode, 1 draft |
| (no input option) | 2 | `kepler1007-orbit-preview: usage: exactly one input option is required: '--snapshot PATH' (pinned K1007-004 snapshot) or '--fixture PATH' (explicit offline fixture)` on stderr |
| `--snapshot /nonexistent/x.csv` | 3 | `kepler1007-orbit-preview: input: cannot open input file '/nonexistent/x.csv'` on stderr |

Summary-mode golden values (all confirmed):

- seed `20261215`; config_identity prefix `e4e317299d676882…` (full
  `e4e317299d67688268d4892122486fe00fa24d1d6cdd4475ac308588efecc7f9`)
- selection: 101 systems selected; 218 rejections, all
  `inconsistent_host_parameters`
- eligibility: 99 eligible; 2 excluded
  (`2MASS J11011926-7732383`, `2MASS J16262785-2625152`, reason
  `host_mass_unavailable`)
- drafts: 213 total, 213 completed; μ sources 180 relative-orbit +
  33 parent-mass
- flags: 21 `mu_crosscheck_mismatch`, 1 `low_quality_tperi`, 0
  normalization guards
- phase anchors: `tperi_derived_m0` 77, `generated_m0` 136,
  `low_quality_tperi` 1

Kepler-1007 b golden values (planet mode, confirmed):

- `semi_major_axis_m` = 7180697793.6 (observed)
- `lon_asc_node_deg` = 205.58909170754737 (generated)
- `arg_periapsis_deg` = 125.92411870415245 (generated)
- `mean_anomaly_at_epoch_deg` = 62.63677708070525 (generated from Tperi)
- `epoch_game_us` = 0 (derived)
- `mu_m3_s2` = 72834028426255785984 (derived)
- `inclination_deg` = 89.94 (observed, verbatim — never reinterpreted)
- flag: `mu_crosscheck_mismatch: relative difference 0.2482352921056694
  exceeds tolerance 0.1 (values preserved)`

Diagnostics format on stderr: `kepler1007-orbit-preview: <category>:
<detail>` (verified for usage and input categories).

## 7. Pure-core boundary and DB safety

The preview CLI links only the pure core; verified by linkage inspection:

```
$ ldd build/release/src/kepler1007-orbit-preview
        linux-vdso.so.1
        libm.so.6
        libstdc++.so.6
        libgcc_s.so.1
        libc.so.6
$ ldd build/release/src/kepler1007-orbit-preview | grep -ci "mariadb\|curl\|mysql"
0
```

No MariaDB, CURL, or any database/network dependency is present. The CMake
target (`src/CMakeLists.txt`) lists only pure sources (csv_parser,
normalize, selection, observations, eligibility, completion, canonical,
db/orbit_rules) — no SDK, CURL, or DB targets. No server behavior changed:
tests #1–#10 (including `kepler_validation_server` and
`kepler_server_negative_startup`) pass identically to baseline.

## 8. Repository hygiene

```
$ git diff --check
(clean — no whitespace errors)
$ git status --short
 M src/CMakeLists.txt
 M tests/CMakeLists.txt
?? assignments/K1007-006/
?? assignments/K1007-007-assignment.md
?? assignments/K1007-007/
?? assignments/K1007-008-assignment.md
?? assignments/K1007-008/
?? src/generation/
?? src/preview/
?? tests/orbit_preview_acceptance.cmake
?? tests/snapshot_generation_acceptance.cmake
?? tests/test_generation.cpp
?? tests/test_orbit_preview.cpp
?? tests/test_snapshot_generation.cpp
```

- `src/CMakeLists.txt` (+19 lines) and `tests/CMakeLists.txt` (+104 lines,
  including the pre-existing K1007-007 block that was already modified
  before this assignment) are the only tracked modifications; both are
  additive.
- Untracked K1007-006/007 work preserved untouched.
- No trailing whitespace in any new/modified file
  (`grep -rn ' $' src/preview/ tests/test_orbit_preview.cpp
  tests/orbit_preview_acceptance.cmake` → no matches).
- `.gitignore` covers `build/`; no build artifacts are tracked.
- Nothing staged, nothing committed.

## 9. Changed/added file inventory (this assignment)

| File | Disposition | sha256 |
|---|---|---|
| `src/preview/preview.hpp` | new | `40525a545dd7b6dac24a627bd592b714bda5456c04d4e666562b3bcdb5b9fd99` |
| `src/preview/preview.cpp` | new | `a2cbe9ed98c0919b1fac41c32b5353e66989744fdd771839b3e0bf5608144128` |
| `src/preview/preview_main.cpp` | new | `64ba7658b38965f75d6d62ed888f9f8af78d527d652e90c44a28788db60cade3` |
| `tests/test_orbit_preview.cpp` | new | `4288a1bce796b612404395c2974d5b0a8bc3e6f8cbf3ec2c62f0e65c079abfc9` |
| `tests/orbit_preview_acceptance.cmake` | new | `f1d11102ce119c5420724d868735fa3177d16898173368dc1a326d30935e8b44` |
| `src/CMakeLists.txt` | modified (+19) | `22fdb6f17a2fa4f8987fc15e4f44e3fe6a9fda22b39965f09fc1353c46ec9981` |
| `tests/CMakeLists.txt` | modified (+104, additive) | `71ff63ce369860efd31ad5860dfa072455ff51b6f4d61a60e6508899baf80bfb` |
| `assignments/K1007-008/**` | new (assignment docs + evidence) | see progress ledger |

No file outside the assignment scope, the preview source/test set, or the
two additive CMake files was changed.
