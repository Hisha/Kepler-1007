# K1007-014B — Verification and Preservation Audit

Date: 2026-12-17

Repository: `/home/smithkt/git/Kepler-1007`

Database target: only local pre-LIVE `kepler1007` at `127.0.0.1:3306`.

## Toolchain and installed SDK

- GCC 15.2.0 (`c++ (Ubuntu 15.2.0-16ubuntu1)`).
- CMake 4.2.3.
- MariaDB server 11.8.6.
- Installed HishaFramework 0.2.1, MariaDB-enabled, at
  `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb`; CMake package resolved from
  this prefix. No HishaFramework sources were vendored, changed or rebuilt.

## Build and test suites

After the final pure-generation test additions (cramped-orbit-space outcome,
unique body keys and eight-worker deterministic scheduling):

```text
timeout --kill-after=30s 1200s cmake --build build/debug --parallel 2
exit 0
timeout --kill-after=30s 1200s ctest --test-dir build/debug \
  --output-on-failure --timeout 600
exit 0; 22/22 passed in 127.91s

timeout --kill-after=30s 1200s cmake --build build/release --parallel 2
exit 0
timeout --kill-after=30s 1200s ctest --test-dir build/release \
  --output-on-failure --timeout 600
exit 0; 22/22 passed in 17.93s
```

Final integration configuration, with the authorized ignored local DB
environment sourced for live tests:

```text
timeout --kill-after=30s 1200s cmake --build build/integration --parallel 2
exit 0
source .local/database.env (values were not printed)
timeout --kill-after=30s 1800s ctest --test-dir build/integration \
  --output-on-failure --timeout 600
exit 0; 24/24 passed in 20.19s, including kepler_live_db_acceptance and
kepler_schema_live_integration
```

One earlier integration CTest invocation omitted the required environment:
22 offline tests passed, while the two live tests failed closed and explicitly
reported missing DB environment variables before I/O. Sourcing the local
environment and rerunning produced the 24/24 pass above. No application or
database change was made to mask that environment prerequisite.

The full pure scale CTest includes 101, 1,000, 10,000 and 100,000 generated
systems. The 1,000-system canonical prefix matches at batch sizes 1, 7, 64 and
256. A direct Debug measurement recorded 8,260 KiB peak RSS and 78.9488s for
100,000 systems at batch 64; the final Debug and Release CTest scale cases
passed in 80.99s and 11.17s respectively. This is pure generation, not
100,000-system database or moon throughput.

## Live MariaDB and rebuild checks

- `tests/live-db-constraints.sh`: exit 0, 46 pass/0 fail, V011 foreign-key,
  uniqueness, JSON and range/check violations rejected, positive control
  rolled back, before/after counts and content digests identical.
- `tests/live-synthetic-population.sh`: exit 0 against the local DB. Wrong
  approval, changed population seed and changed moon policy refused; population
  and moon concurrent applies serialized without duplicate ledgers; injected
  post-commit interruption resumed idempotently; an interrupted open
  transaction left checkpoint, body, provenance, orbit, metadata and ledger
  counts unchanged; the exact approved batch recovered; observed/NASA/moon/
  orbit protected snapshot and first-1,000 synthetic hashes were byte-identical.
  Complete output and hashes are in `evidence/database-acceptance.md`.
- Clean target-101 rebuild: exit 0, 16.20s, maximum RSS 88,872 KiB; normalized
  dump SHA-256 `1dac587f9bae1116e4a7ecc975002f3bd72dfaafd5f322b6705a35240feb78e8`.
- Three clean target-1,101 rebuilds: all exit 0; normalized dumps are
  58,312,572 bytes and match byte-for-byte, SHA-256
  `da639fcdc1cacb8f4768048be77957b6b2d9d89839dd6effd8879ab34d262cfa`.
  Two runs form the independent rebuild comparison in
  `evidence/rebuild-comparison.md`; the third is the final restored local DB.
- After final integration CTest, a fresh normalized dump matched the clean
  target-1,101 dump byte-for-byte. The database is left cleanly rebuilt and V2
  complete through target 1,101, not at the expanded temporary acceptance
  target 1,109.
- Run-scoped ordinal `EXPLAIN` plans selected the composite
  `(population_run_id, system_ordinal)` and
  `(moon_population_run_id, system_ordinal)` indexes as covering range scans.
  Index definitions, output rows and the representative plan are captured in
  `/tmp/opencode/k14b-db-final-audit.txt` (temporary evidence).

## Protected inputs, migrations, scope and repository state

The clean rebuild revalidated V001–V011 migration pins and the retained NASA
snapshot/metadata. Current file hashes:

| Input | SHA-256 |
|---|---|
| V001 | `1fd74db2dac48eac7bf61143e37dcf2d2b73b1af54321c907848416ef4b2af2f` |
| V002 | `94994b67d6670ff2e9a03a243d1af26dc92fed26c9bf4a1a854c204da062da62` |
| V003 | `3994a8174924740913a9e069424f412cd6fdc4cf3b02e7c8c5b09ec29aa1340d` |
| V004 | `ca63e51526ac3f80fdfab457babe2575d44328b7e8766346db9d333d2919caed` |
| V005 | `0903efc49f57b846da75be6ca48eccc44e1f092bd5f3c4910d4c60a30ee36690` |
| V006 | `0a8f4b7bf96e40f0114ed6e71fb5ec05b29fd2b108ac2a3762cbfb33afeb544a` |
| V007 | `3a63e28395f7d05839f0c5c84090832cf394f2b9f802158b3ec76d8e39f5d980` |
| V008 | `3c2f86a61b72c757efb9861f740d437be88128506a269ae20698b29e709f5fa6` |
| V009 | `bcf1bda7b87b1a2bf701a158c12166a9d536e98910d4e27634b7bb1ebefe0110` |
| V010 | `9456e4da56f9be656991f1820af30749f9264d599de45eb81207fc36a7984a7c` |
| V011 | `910b07247e6603829f22bfc07f9462348602686955bbc06dd4e6c19a7df04f83` |
| Retained compressed NASA snapshot | `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3` |
| Retained metadata | `a3e0657e2549788e6c4d661efb595303d4e5d30a349f4309047deb24d450622c` |

No V001–V010 migration or NASA snapshot was edited. Final live DB counts include
the protected 211 activated observed planetary orbits, 617 observed-parent
moons and two protected draft orbit candidates. The protected-row content hash
comparison is recorded in `evidence/database-acceptance.md`.

`git diff --cached --quiet` exited 0 (nothing staged); `git diff --check`
passed. The repository has extensive pre-existing modifications and untracked
files from earlier assignments, recorded in
`evidence/pre-existing-git-status.txt`; they were preserved. No credential
values were printed or added to assignment artifacts. Local DB credentials
were read only from ignored `.local/database.env`. No commit, stage, reset,
clean, remote database, second database or asteroid work was performed.

A broad credential-literal heuristic matched the deliberate
`database.password=secret-value` rejection fixture in the existing
`tests/test_server_core.cpp` and environment-variable forwarding in a live
test script. Inspection confirmed these are test data/references, not the
local DB credentials; the ignored credential file was not read during this
audit.

## Measured limits and remaining scope

- Largest pure generation run: 100,000 systems.
- Largest clean full database: 1,101 total / 1,000 V2-completed synthetic
  systems. No 10,000-system V2 database run was performed.
- One million remains an owner-configurable design target, not a measured
  throughput claim.
- The model is a deterministic bounded P2 approximation with conservative
  stability checks; no astrophysical population calibration or N-body
  stability claim is made.
- Generated moon outcomes for unsupported binary host hierarchy remain skipped
  and reason-coded.

No test or diagnostic process was left running. Build directories and
temporary evidence remain in their ignored build paths and `/tmp/opencode/`;
no generated artifact was added to source control.
