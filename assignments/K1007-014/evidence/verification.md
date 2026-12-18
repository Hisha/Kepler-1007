# K1007-014 — Verification, Preservation and Scope Audit

## Toolchain and build

Toolchain evidence is in `toolchain.txt`: GCC 15.2.0, CMake 4.2.3,
MariaDB 11.8.6 client/server, HishaFramework 0.2.1 installed at
`/home/smithkt/.local/hisha-sdk/0.2.1-mariadb`, and MariaDB Connector/C 3.4.11.
The application configured against the installed package with Debug and
Release build directories; no SDK source was vendored or built.

The final complete builds exited 0:

```text
timeout --kill-after=5s 600s cmake --build build/debug --parallel 2
timeout --kill-after=5s 600s cmake --build build/release --parallel 2
```

Captured output: `debug-build.log` and `release-build.log`. The real-DB
asteroid acceptance executable was built separately in Debug with
`KEPLER_ENABLE_ASTEROID_DB_TESTS=ON`; the setting was returned to `OFF` before
running the default suites so no mutating live test was registered in CTest.

## Automated and CLI tests

Final full CTest commands (each test has a 300-second timeout; the whole
command has a 600-second timeout) both exited 0:

```text
timeout --kill-after=5s 600s ctest --test-dir build/debug \
  --output-on-failure --timeout 300 --parallel 2
timeout --kill-after=5s 600s ctest --test-dir build/release \
  --output-on-failure --timeout 300 --parallel 2
```

Debug: 25/25 passed in 89.15 seconds. Release: 25/25 passed in 13.82 seconds.
The complete logs are `debug-ctest.log` and `release-ctest.log`. They include
the negative database-package-discovery configuration, positive installed-SDK
integration, pure asteroid science/boundary tests and the 100,000-system
streamed scale test.

After adding planetless/no-asteroid-row and binary-host loader fixtures,
`kepler_validation_server_orbits` passed in Debug and Release. Full
application builds passed after the fixture change.

CLI checks:

- The Release asteroid CLI `--help` path exited 0 (`asteroid-cli-help.txt`).
- `kepler1007-asteroids --apply` without `--approved-batch` exited 2 before
  database connection, as required (`asteroid-cli-negative.txt`).
- Against the completed database, production CLI wrong-seed and wrong-policy
  apply attempts each exited 5 before writes with captured refusal diagnostics;
  the subsequent preview remained complete/idempotent
  (`asteroid-cli-identity-negatives.txt`,
  `final-cli-preview-after-negatives.txt`).
- Read-only preview at target 101 and 1,101 produced the same first-batch hash
  before persistence. The final target-1,101 preview returned
  `status=complete idempotent=yes completed_through=1101` and made no writes
  (`final-cli-preview.txt`).

Pure scale evidence records 101, 1,000, 10,000 and 100,000 generated systems,
prefix/batch invariance at 1/7/64/256, and 4,596 KiB peak RSS for the measured
100,000-system run. This does not claim million-system throughput.

## Live database, rebuild and preservation

The opt-in real-MariaDB acceptance, transactional failures, constraints,
concurrency, resume, uncertain-commit reconciliation, depletion/respawn, and
bounded projection evidence is detailed in `database-acceptance.md` and
`mining-and-simulation.md`. Two independent target-1,101 clean rebuilds and a
target-101 observed-only baseline passed; complete transcripts, timing, SQL
metrics, canonical dumps and prior-science comparison are in
`rebuild-comparison.md` and its linked files.

Before each clean drop, the rebuild script checked the exact loopback
`kepler1007` target, retained NASA snapshot/metadata and activation artifacts,
and SHA-256 pins for migrations V001–V012. It restored from retained local
inputs only if needed; no network acquisition was used. Rebuild 2 left the
existing database in a completed 1,101-system state.

The clean normalized dump matched the pre-rebuild dump and each other
byte-for-byte. The preflight-to-rebuild section comparison found 27 prior
scientific sections unchanged, all 11 prior migration rows present, all five
prior generation-run records preserved, and all prior aggregate count keys
preserved. New V012/asteroid entries are additive. NASA observations and
provenance, 211 activated observed orbits, two deferred orbit candidates, 617
observed-parent moons, and V010/V011 synthetic definitions and ledgers remain
unchanged.

## Scope, secrets and repository state

- `bash -n` passed for `tests/rebuild-dev-db.sh`,
  `tests/live-db-comparison-dump.sh`, and
  `tests/asteroid-live-acceptance.sh`.
- `git diff --check` and `git diff --cached --check` exited 0.
- Final `git diff --cached --quiet` confirmed no staged changes. No commit,
  reset, clean, restore, checkout, or unrelated deletion was performed.
- Current porcelain status and tracked diff path list are retained in
  `final-git-status.txt` and `final-tracked-diff-files.txt`. The working tree
  includes extensive predecessor work documented in
  `pre-existing-git-status.txt`; it was preserved.
- Compared with the captured preflight status, there are 54 new status paths:
  asteroid implementation/tests and K1007-014 evidence/deliverables. The only
  newly modified tracked path is root `CMakeLists.txt`, where this assignment
  adds the opt-in live-test switch. The other 15 tracked diff paths were already
  modified at preflight and were left intact.
- An assignment-evidence pattern scan found no embedded database password,
  `MYSQL_PWD`, or bearer token. `.local/database.env` was not copied into
  evidence or printed.
- Ignored Debug/Release build products and temporary plaintext comparison
  dumps/CLI captures under `/tmp/opencode/k14-*` were retained; canonical
  compressed dumps and owner-facing transcripts are in this assignment's
  evidence directory.
- No matching CTest, asteroid test binary, rebuild script, or dump script
  process remained after verification.

## Verified limits

- Actual database scale: 1,101 total systems, including 1,000 synthetic;
  actual observed-only clean baseline: 101 systems.
- Largest pure generation scale executed: 100,000 systems.
- One million systems remains a configuration/design target, not a tested
  capacity result.
- Stability, abundance and resource-kind choices remain documented P2
  approximations; no N-body stability proof or measured asteroid mineralogy
  is claimed.

