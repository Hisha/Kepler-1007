# K1007-010 — Offline verification evidence (Phase 4)

Date: 2026-12-16. Scope: offline verification ONLY — per assignment §0B no
SQL was executed and no MariaDB database was accessed or modified anywhere
(including disposable/development). Every database-required case below is
**NOT RUN / BLOCKED**, never PASS.

Toolchain (observed): cmake 4.2.3, ctest 4.2.3, g++ (Ubuntu 15.2.0-16ubuntu1)
15.2.0; HishaFramework SDK `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb`
(0.2.x installed package, consumed via external `CMAKE_PREFIX_PATH`);
MariaDB Connector/C 3.4.11 (`/home/smithkt/.local/mariadb-connector-c/3.4.11`).

## 1. Clean from-scratch builds (both configurations)

Both build trees were deleted and reconfigured/built from scratch (the
previous trees' cached configure commands were reproduced exactly, with the
prefix supplied externally as required):

```
cmake -S . -B build/debug   -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH=/home/smithkt/.local/hisha-sdk/0.2.1-mariadb \
  -DMariaDBConnectorC_ROOT=/home/smithkt/.local/mariadb-connector-c/3.4.11 \
  -DKEPLER_ENABLE_LIVE_DB_TESTS=OFF -DKEPLER_ENABLE_SCHEMA_TESTS=OFF
cmake --build build/debug -j4                      → exit 0, no warnings-as-errors hits
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release   (same flags)
cmake --build build/release -j4                    → exit 0
```

Both configurations register the two new always-on offline targets:
`kepler1007-orbit-apply` (src) and `kepler_validation_persistence` (test).
No live-DB or schema test is registered in either tree (flags OFF; verified
in `tests/CMakeLists.txt` gating and in the CTest lists below).

## 2. Full offline CTest (both configurations)

```
cd build/debug   && timeout --kill-after=5s 300s ctest --output-on-failure
→ exit 0: 100% tests passed, 0 tests failed out of 12; total 39.39 s
cd build/release && timeout --kill-after=5s 300s ctest --output-on-failure
→ exit 0: 100% tests passed, 0 tests failed out of 12; total  5.67 s
```

Registered suite (12 in both configs; was 11 at the preflight baseline —
the addition is the new `kepler_validation_persistence`):

| # | Test | Result |
|---|---|---|
| 1 | kepler_negative_host_failure | Passed |
| 2 | kepler_positive_sdk_integration | Passed |
| 3 | kepler_negative_package_discovery | Passed |
| 4 | kepler_negative_database_configuration | Passed |
| 5 | kepler_validation_orbit_rules | Passed |
| 6 | kepler_validation_persistence (NEW — 127 checks, 0 failures) | Passed |
| 7 | kepler_validation_catalog | Passed |
| 8 | kepler_validation_server | Passed |
| 9 | kepler_server_negative_startup | Passed |
| 10 | kepler_validation_generation | Passed |
| 11 | kepler_snapshot_generation_acceptance | Passed (1.77 s Debug) |
| 12 | kepler_orbit_preview_acceptance | Passed (37.15 s Debug / 5.04 s Release) |

Baseline preservation (REQ-010-008): the preflight baseline was 11/11 in
both configs (evidence/preflight.md §6); every baseline test still passes.
The snapshot/generation baselines are re-verified inside the acceptance
runs: 101 systems, 215 observed planets, 218 rejections, 99 eligible,
2 excluded hosts, 213 Completed drafts, 21 mu_crosscheck_mismatch flags,
1 low_quality_tperi — all unchanged.

## 3. New persistence suite (fake-connection; NOT MariaDB integration)

`kepler_validation_persistence`: 127 checks, 0 failures in BOTH Debug and
Release (explicit result inspections, no `assert`; active in Release).
Coverage: mapping validation negatives, P3 nullity, determinism +
change-sensitivity, authorization gate (refusal before any connection use,
zero statements), happy-path apply over the in-memory fake
`ICatalogConnection`, fault injection at every execute/query/commit
boundary (rollback ⇒ zero partial state), recovery classification, and the
protected-table statement audit. This verifies the engine against the fake
connection contract only; real-MariaDB behavior is the owner-gated
`database-acceptance-plan.md` (NOT EXECUTED).

## 4. CLI tool behavior (offline runs only)

Preview against the pinned K1007-004 snapshot (Debug tree; identical output
in Release):

```
cd build/debug/src
timeout --kill-after=5s 120s ./kepler1007-orbit-apply \
  --snapshot ../tests/pscomppars-k1007-004.csv \
  --metadata ../../../assignments/K1007-004/evidence/pscomppars-k1007-004.meta
→ exit 0; "preview (NO DATABASE ACCESSED)"
  solutions: 213 (P3_deferred: 0)
  provenance rows: 1704
  warnings: 22
  eligibility rows: 101 (eligible: 99, excluded: 2)
  manifest_hash: ef2c9f63f59c81fd929d2156edbf88198ba9b2b54ed52eb570b87e55f210d3bf
  batch_hash:    bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a
```

Golden T-26 counts match exactly (213 / 1,704 / ≥22 / 101 = 99+2).

Determinism: two consecutive preview runs produce the identical
`batch_hash` (verified: `DETERMINISTIC`).

Authorization refusal (negative, offline):

```
./kepler1007-orbit-apply --snapshot … --metadata … --apply
→ exit 6: "APPLY REFUSED before any database access — --apply requires the
  explicit owner-approved batch identity"
```

No connection was opened on any path above; no `KEPLER_DB_*` variable was
read or printed.

## 5. Production defect found and fixed during testing

`finite_in()` in `src/persistence/persistence.cpp` ignored its
`hi_inclusive` parameter (both branches used `value <= hi`), which would
have accepted `eccentricity = 1.0` and `angle = 360`. Caught by the new
mapping-negative tests; fixed (both bounds now honored) and re-verified
(127/127 checks; golden preview identities unchanged — all real snapshot
values are interior to the ranges).

## 6. Repository audit (final)

- `git diff --check` → exit 0 (no whitespace errors).
- Tracked modifications are exactly the three authorized files:
  `src/CMakeLists.txt` (additive target), `tests/CMakeLists.txt` (additive
  target), `tests/test_orbit_rules.cpp` (authorized additive 3→8 migration
  count/checksum update; no assertion removed or weakened).
- Protected files byte-identical to preflight (sha256 re-verified this
  phase): V001 `1fd74db2…`, V002 `94994b67…`, V003 `3994a817…`,
  snapshot gz `6a049dd7…`. V004–V008 checksums match the values pinned in
  `tests/test_orbit_rules.cpp` and `schema-implementation-notes.md`.
- No server/importer/simulation/snapshot source touched; no V009; nothing
  staged or committed; `build/integration`, `build/live-db`, `build/test-db`
  untouched.
- Secret review: the tool prints environment variable NAMES only; no
  credential material appears in any produced output, log, or file.

## 7. Database-required cases (BLOCKED by §0B — NOT RUN)

| Case class | Status |
|---|---|
| Migration runner execution of V004–V008 against a real database | NOT RUN / BLOCKED |
| Real MariaDB apply (happy path, idempotent re-apply, fault injection) | NOT RUN / BLOCKED |
| CHECK/FK/ENUM enforcement under real InnoDB | NOT RUN / BLOCKED |
| Live schema-integration test (`kepler_schema_live_integration`) | NOT RUN / BLOCKED (gated OFF; also needs the P1 count follow-up — see database-acceptance-plan.md) |

The unexecuted procedure for all of the above is
`assignments/K1007-010/database-acceptance-plan.md`.
