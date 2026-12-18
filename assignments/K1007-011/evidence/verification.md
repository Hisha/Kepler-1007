# K1007-011 — Verification and scope audit

- **Assignment:** `assignments/K1007-011/assignment.md` (REQ-011-009;
  register R010, R020, R056, R060, R066, R067, R069–R072, D05, D07).
- **Audit date:** 2026-12-16 (UTC), repo `/home/smithkt/git/Kepler-1007`,
  branch `master`, HEAD `616b7709fda144c2c52ceeb2c93fca7deebf8fd2`.
- **Toolchain:** CMake 4.2.3; GCC 15.2.0 (Ubuntu 15.2.0-16ubuntu1);
  Ninja 1.13.2; bash 5.3.9; MariaDB 11.8.6-MariaDB-5ubuntu0.1 (Ubuntu);
  HishaFramework SDK 0.2.1-mariadb (`~/.local/hisha-sdk/0.2.1-mariadb`).
- **Safety:** every execution in this evidence ran under
  `timeout --kill-after=…`; credentials only via git-ignored
  `.local/database.env` (never printed); post-run orphan-process check:
  **none** (no kepler/ctest/live-db/rebuild/strace processes remain).

## 1. Builds and offline CTest (R060, R066, R067)

Both default build trees (gated DB tests OFF:
`KEPLER_ENABLE_SCHEMA_TESTS=OFF`, `KEPLER_ENABLE_LIVE_DB_TESTS=OFF`) were
rebuilt from the current working tree, then the full offline suite run:

| Config | Build command | Build exit | CTest command | Result |
|---|---|---|---|---|
| Debug | `cmake --build build/debug -j$(nproc)` | 0 | `ctest --output-on-failure` (in `build/debug`) | **12/12 passed**, 0 failed, 39.13 s, exit 0 |
| Release | `cmake --build build/release -j$(nproc)` | 0 | `ctest --output-on-failure` (in `build/release`) | **12/12 passed**, 0 failed, 5.51 s, exit 0 |

Logs: `evidence/build-debug.log`, `evidence/build-release.log`,
`evidence/ctest-debug.log`
(sha256 `99d0628831ceab802ef790210fed65a3934457267518b88e6d9e6ac7df125c79`),
`evidence/ctest-release.log`
(sha256 `5078f90f106e2ca96e71b7d0ce49070f1efbe4b74d92744c00832b2e758a4f5a`).

Test list (identical, same order, both configs):

1. `kepler_negative_host_failure` — negative: host failure path
2. `kepler_positive_sdk_integration` — positive real-SDK run
3. `kepler_negative_package_discovery` — negative CMake configuration
   check (fails when package discovery is deliberately disabled)
4. `kepler_negative_database_configuration` — negative DB config
5. `kepler_validation_orbit_rules` — migration-runner semantics incl.
   sha256 known vectors + checksum-tamper hard-fail (fake connection)
6. `kepler_validation_persistence` — apply-engine semantics (fake)
7. `kepler_validation_catalog` — catalog pipeline semantics (fake)
8. `kepler_validation_server` — server core semantics
9. `kepler_server_negative_startup` — negative server startup
10. `kepler_validation_generation` — body generation semantics
11. `kepler_snapshot_generation_acceptance` — **K1007-008 acceptance**
12. `kepler_orbit_preview_acceptance` — **K1007-010 acceptance**

**R060:** the existing offline K1007-007/008/010 acceptance tests are
retained unchanged (no test removed, disabled, or modified in this
assignment) and pass in both configurations. The default suite remains
deterministic and database-independent (gated tests compile only in the
dedicated gated trees `build/test-db` / `build/live-db`).

## 2. Gated live-DB integration (R068 — cross-reference)

Executed against the real local MariaDB with recorded commands and exit
codes: `evidence/database-acceptance.md` §D (schema-live tree 13/13;
live-db tree 13/13 incl. `kepler_live_db_acceptance`). No skipped DB test
is labeled PASS anywhere (R059). The `test_schema_live` 3→8 update is
purely additive (diff re-confirmed at audit: 3 hunks, all stale
3-version expectations updated to 8 with the 5 new migration names
extended; the original 3 names + checksum verification retained;
18 insertions / 9 deletions where every deleted line is the replaced
3-version line).

## 3. Git scope audit (R069)

### 3.1 `git status` vs preflight inventory (R010)

Preflight (`evidence/preflight.md` §1) recorded, before any destructive
action:

- **Tracked modifications (pre-existing owner work, preserved):**
  `src/CMakeLists.txt`, `tests/CMakeLists.txt`,
  `tests/test_orbit_rules.cpp`.
- **Untracked (pre-existing, preserved):** `assignments/K1007-006..011`,
  `migrations/V004..V008*.sql`, `src/generation/`, `src/persistence/`,
  `src/preview/`, `tests/test_generation.cpp`, `tests/test_orbit_preview.cpp`,
  `tests/test_persistence.cpp`, `tests/test_snapshot_generation.cpp`,
  `tests/orbit_preview_acceptance.cmake`,
  `tests/snapshot_generation_acceptance.cmake`,
  `assignments/K1007-007-assignment.md`, `assignments/K1007-008-assignment.md`.

Current `git status --short` (audit) = exactly that inventory **plus**
only this assignment's own changes:

| Change | File(s) | Authorized by |
|---|---|---|
| Modified (tracked) | `AGENTS.md` (+13 lines: Pre-LIVE data policy section, evidence link; §4 below) | assignment §0/§2 |
| Modified (tracked) | `tests/test_schema_live.cpp` (stale 3→8 version assertions; §2 above) | REQ-011-007 |
| New (untracked) | `tests/rebuild-dev-db.sh` | REQ-011-002 |
| New (untracked) | `tests/live-db-constraints.sh` | REQ-011-003 |
| New (untracked) | `tests/live-db-persistence.sh` | REQ-011-005 |
| New (untracked) | `tests/live-db-faults.sh` | REQ-011-006 |
| New (untracked) | `tests/live-db-comparison-dump.sh` | REQ-011-008 |
| New (untracked) | `assignments/K1007-011/` deliverables + evidence | §4 deliverables |
| Modified (untracked) | `migrations/V005__orbit_element_provenance.sql` (the documented V005 platform fix; file was created untracked by K1007-010) | assignment minimal-fix authorization; `rebuild-contract.md` §4 |

No production source (`src/`) was modified by this assignment. The three
pre-existing tracked modifications were **not touched** (no write
operations were performed on them in this assignment; they remain modified
as found — not reverted, not extended). All pre-existing untracked files
remain present. `sessions/` untouched; `.local/` preserved (sourced only).

### 3.2 Whitespace / hygiene

- `git diff --check` → **clean** (no whitespace errors in any tracked
  modification).
- No trailing whitespace introduced in the new retained scripts (each
  ends with a single final newline).

### 3.3 Repository state

- **Nothing staged:** `git diff --cached` empty.
- **Nothing committed:** HEAD still `616b7709` (no commits created).
- No `git add`/`commit`/`push`/`reset`/`checkout`/`stash`/`clean` executed
  at any point.

## 4. AGENTS.md pre-LIVE policy (R020)

`git diff AGENTS.md`: exactly **13 insertions, 0 deletions** — the
"Pre-LIVE data policy" section (disposable-DB rule, reconstructibility
from retained inputs, rebuild-kepler1007 preference, no live-data policy
without owner declaration) with the authority/evidence link to
`assignments/K1007-011/assignment.md` §0 and `evidence/`. All other AGENTS.md
instructions preserved byte-identical.

## 5. Protected inputs unchanged (R070, R056)

Post-test hash verification (all test suites had already run):

| File | Recorded | Audit | Status |
|---|---|---|---|
| `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` | `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3` | identical | **unchanged** |
| `build/catalog-cache/pscomppars-k1007-004.csv` | `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c` | identical | **unchanged** |
| `assignments/K1007-004/evidence/pscomppars-k1007-004.meta` | (not pinned at preflight) | `a3e0657e2549788e6c4d661efb595303d4e5d30a349f4309047deb24d450622c` recorded here for future comparison | observed |

No test wrote to any retained source input: the constraints/persistence
suites operate only inside rolled-back transactions or refuse before
writing; the fault suite only rebuilds the database itself; the rebuild
script only reads the retained `.gz` (hash-verified) and writes the
git-ignored cache CSV (restored byte-identically in run #2).

## 6. Prior scientific semantics unchanged (R071)

- **Migration files:** V001 `1fd74db2…`, V002 `94994b67…`,
  V003 `3994a817…`, V004 `ca63e515…`, V006 `0a8f4b7b…`,
  V007 `3a63e283…`, V008 `3c2f86a6…` — **byte-identical to the preflight
  record** (`evidence/preflight.md` §2). V005 is the single documented
  deviation (`8960b82c…` → `0903efc4…36690`, MariaDB 11.8 ERROR 1901
  platform fix; `evidence/preflight.md` addendum + `rebuild-contract.md`
  §4). K1007-010 evidence files keep the old checksum and were not
  touched (protected historical record).
- **Generation/preview behavior:** covered by the unchanged offline
  acceptance/validation suites (§1: tests 5–7, 10–12) — all pass; and by
  the gated live suites whose scientific expectations (213 solutions,
  1,704 provenance rows, 22 warnings, 99/2 eligibility) reproduce the
  K1007-010 offline expectations exactly (`evidence/rebuild-run-*.md`).
- The offline migration pin test verifies sha256 known vectors +
  tamper-detection semantics; the V005 checksum pin lives in
  `tests/rebuild-dev-db.sh` / `rebuild-contract.md` (updated to the
  revised V005, consistent with the applied schema).

## 7. Database scope (R072)

`SHOW DATABASES` as `kepler1007_app@127.0.0.1` (audit):

```text
information_schema
kepler1007
```

`kepler1007` is the **only** user schema on the server; every script and
manual command in this assignment pins the target to `kepler1007` @
`127.0.0.1:3306` (rebuild script, comparison-dump script, constraints,
persistence, fault suites, and gated ctest runs all refuse or fail on any
other name/host). No other database, host, or schema was created,
modified, or dropped. The app account holds USAGE globally and full
DDL+DML on `kepler1007.*` only — it could not have touched other schemas
even if a script erred.

## 8. `assignment.md` unchanged (D07)

- Audit-time sha256: `ed3377c8fedfffb445f57e1c08160e565cd752d0a1f285575833be030384ca02`
  (recorded here for any future comparison; the file is untracked, so git
  cannot prove it).
- Basis for "unchanged": **no write/edit operation was ever performed on
  `assignments/K1007-011/assignment.md` in this assignment** (it was only
  read); its mtime `2026-12-16 06:58:44 -0500` **predates the first
  artifact this assignment created** (`rebuild-contract.md` 07:23:36,
  `evidence/preflight.md` 07:24:07, same day).
- Honest gap note: preflight did not record a baseline hash of
  `assignment.md`; the mtime + zero-write evidence above is the basis,
  and the audit hash is now recorded so the check is repeatable.

## 9. New/changed source inventory (R073 input)

- **Changed:** `AGENTS.md` (+13, pre-LIVE policy);
  `tests/test_schema_live.cpp` (3→8 additive);
  `migrations/V005__orbit_element_provenance.sql` (documented platform
  fix; untracked K1007-010 file).
- **New:** `tests/rebuild-dev-db.sh`, `tests/live-db-constraints.sh`,
  `tests/live-db-persistence.sh`, `tests/live-db-faults.sh`,
  `tests/live-db-comparison-dump.sh`; `assignments/K1007-011/`
  (deliverables + evidence).
- **Production code (`src/`):** unchanged by this assignment.
- Deviations from K1007-009/010 decisions: only the V005 FK delete-rule
  fix (`rebuild-contract.md` §4; `evidence/preflight.md` addendum) and the
  `test_schema_live` version-count update (required by REQ-011-007). The
  engine rollback-failure observation (`database-acceptance.md` §E.2) and
  the fault-harness `set -e` defect (§E.3) are recorded observations, not
  semantic changes.

## 10. Register mapping

| Reg | Section | Result |
|---|---|---|
| R010 | §3.1 | preflight inventory fully preserved; only authorized additions |
| R020 | §4 | AGENTS.md +13-line policy, nothing else changed |
| R056 | §5 | retained inputs byte-identical after all tests |
| R060 | §1 | offline acceptance tests retained + passing both configs |
| R066 | §1 | Debug + Release builds exit 0 |
| R067 | §1 | offline CTest 12/12 both configs |
| R069 | §3 | status/diff --check/scope audit clean |
| R070 | §5 | snapshot gz + cache csv hashes unchanged |
| R071 | §6 | V001–V004/V006–V008 unchanged; behavior tests pass |
| R072 | §7 | only kepler1007 exists/touched; nothing staged/committed |
| D05 | — | this file |
| D07 | §8 | assignment.md unchanged (basis + audit hash recorded) |