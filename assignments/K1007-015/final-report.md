# K1007-015 — Repository Housekeeping and Assignment Closure Audit

**Status: AUDIT COMPLETE — MANIFEST APPROVED 2026-12-18 — STOP**

## Executive summary

The 2026-12-18 K1007-014 owner-acceptance addendum is recorded in its progress
file and final report. The K1007-006 through K1007-014, K1007-014A, and
K1007-014B folders all contain the standard assignment, progress, and
final-report files. The K1007-007/008 standalone assignment sources are
byte-identical to their folder copies. No assignment-folder temporary or
scratch-named files were found.

The full existing Debug and Release CTest suites passed (25/25 each). A
read-only check of the existing loopback `kepler1007` database found its
before/after SELECT snapshots identical; no database rebuild or write was
performed. A proposed baseline manifest lists every modified or untracked
repository path for owner review. Nothing was staged, committed, deleted,
moved, renamed, reset, cleaned, or restored.

## Scope, baseline, and proposed manifest

- Audit started on `master` at HEAD
  `616b7709fda144c2c52ceeb2c93fca7deebf8fd2`.
- Initial Git state: 16 modified tracked files, 312 untracked files, and no
  staged changes. The two requested K1007-015 records added two untracked
  paths; the audit manifest and this report add two more.
- The proposed disposition is to include all 16 modified tracked files and
  every untracked path in a candidate baseline, subject to owner review.
  Rationale is recorded per path in
  [`proposed-baseline-manifest.md`](proposed-baseline-manifest.md).
- No path is staged or committed. This recommendation does not authorize a
  Git operation, duplicate consolidation, or deletion.
- All inspected work is in the application/build/test areas, versioned
  migrations, or the assignment folders. Generated build outputs and local
  configuration remain outside the candidate list.

## Assignment closure and content audit

### Standard records and assignment-file comparisons

The following 11 folders each contain `assignment.md`,
`assignment-progress.md`, and `final-report.md`:
K1007-006 through K1007-014, plus K1007-014A and K1007-014B. No standard
document is missing.

| Pair | Result |
|---|---|
| `assignments/K1007-007-assignment.md` and `assignments/K1007-007/assignment.md` | `diff -u` exit 0; SHA-256 `50191045cd9b4d389fe028b105071d01d2c30b864f1aa43e354a28f467a0647d` for both. |
| `assignments/K1007-008-assignment.md` and `assignments/K1007-008/assignment.md` | `diff -u` exit 0; SHA-256 `4db109dd59641eaab4e4ba91b972a030f0e9fefa249cfefdff4f82b5e8c0ea48` for both. |

Both standalone files are owner-provided authorization sources cited by
existing records. The folder copies are also retained; exact equality alone
does not authorize removing either copy.

K1007-006's `K1007-006-design-revision-assignment.md` is a distinct approved
design task, not a duplicate of its main assignment. One kickoff note points
to `design-revision-assignment.md`; the actual file is named
`K1007-006-design-revision-assignment.md`. This stale reference is reported,
not changed.

### Duplicate evidence and temporary artifacts

These are exact-byte duplicate groups. They remain preserved because the
assignment records associate them with separate runs or checks:

| Assignment | Duplicate group | SHA-256 |
|---|---|---|
| K1007-011 | `evidence/comparison-dump-run2.txt`, `comparison-dump-run3.txt` (2,074,139 bytes combined) | `f5c78ccc88d3fc5fbbe4bb07c281c67455dcf6bf58bc75c900bd54345fb80ed0` |
| K1007-012 | `evidence/comparison-dump-run-2.txt`, `comparison-dump-run-3.txt` (2,186,182 bytes combined) | `6cdcb7d10c8f0d0214ea4cb28fd07a90203b389eccd8b5ddc6222a991d170d62` |
| K1007-012 | `evidence/rebuild-run-1.log`, `rebuild-run-2.log`, `rebuild-run-3.log` (10,420 bytes combined) | `dbe582d5f2976cd8e60cb74854fe56a0f734220d12b9b48c5634a4c4a1b3b543` |
| K1007-014 | `evidence/pre-rebuild-canonical-dump.txt.gz`, `rebuild-1-canonical-dump.txt.gz`, `rebuild-2-canonical-dump.txt.gz` (18,482,419 bytes combined) | `8f083f9fd4fa090ecb6b651613b425dede1a7c1347107ac4142ebd0f8a4a097d` |
| K1007-014 | `evidence/database-acceptance-existing-readonly.txt`, `rebuild-1-live-verify.txt`, `rebuild-2-live-verify.txt` (1,676 bytes combined) | `a6e6b74c4394d6d38554e4d3c8dfff41de1df606e35d9429fa971da4bfbd47cd` |
| K1007-014 | `evidence/final-cli-preview.txt`, `final-cli-preview-after-negatives.txt` (157 bytes combined) | `c40caa3f814b5c475ecc1bdea82312dad21640870b1a94911075c0a18f243e12` |

No `.tmp`, `.temp`, `.bak`, `.orig`, or scratch-named artifact was found in
the inventoried assignment folders. The three K1007-014 compressed dumps
passed gzip integrity reads. No invalid JSON, merge-conflict markers, or
unreadable paths were found in the changed/untracked snapshot. A broad
credential-pattern scan matched a deliberate `database.password=secret-value`
negative-test fixture; inspection confirmed it is test data, not a live
credential.

The text hygiene scan found 72 files without a final newline. These are
existing assignment, evidence, and source/test artifacts; this audit did not
normalize them. It also found 17 paths with trailing whitespace: 15
assignment Markdown lines use two spaces as intentional hard-break syntax,
one generated metrics text line has trailing whitespace, and
`src/universe_generation/universe_apply.cpp:108` has a trailing space after
an adjacent string literal. The latter two are left unchanged pending owner
direction. `git diff --check` passes for the tracked diff; the findings above
include untracked files that Git's ordinary diff check does not inspect.

An accepted cross-assignment time-fixture convention differs by 12 hours:
K1007-013 records `64,282,980,000,000` microseconds for “2 years + 14 days +
23 minutes” using 365-day years, whereas K1007-014 uses `64,326,180,000,000`
microseconds using 365.25-day years. Both historical records are preserved;
use one declared year convention before treating them as shared goldens.

Source inspection also identified two dormant migration-test issues, left
unchanged:

- `tests/test_orbit_rules.cpp:184` first expects 12 migration files, but its
  guard at line 184 checks `files.size() == 11` before the V001–V012
  assertions.
- `tests/test_schema_live.cpp:470` expects 11 applied/skipped migrations while
  checking 12 history rows and listing only V001–V011. The live schema test is
  opt-in and was not run because it may change the database.

## `.gitignore` and generated files

The existing ignore rules cover `build/`, CMake/CTest generated files,
editor/OS artifacts, `/sessions/`, `/.local/`, and
`assignments/*/evidence/backup-*.sql`. `git check-ignore` confirmed representative
build outputs, the local environment file, and the retained K1007-004 SQL
backup match those rules.

There is deliberately no broad rule for `.log`, `.txt`, `.csv`, `.json`, or
generic temporary names; those extensions include legitimate source inputs
and acceptance evidence. The audited assignment folders had no temp-named
files. Existing generated test artifacts inspected were within ignored
`build/` paths. None were removed.

## Verification

### Debug and Release suites

Both configurations had the asteroid DB and live schema test options OFF.
Commands used an explicit per-test timeout, an outer timeout, and bounded
parallelism:

```text
timeout --kill-after=5s 600s ctest --test-dir build/debug --output-on-failure --timeout 300 --parallel 2 --output-log /tmp/opencode/k15-debug-ctest.log
Result: exit 0; 25/25 passed; total 90.37 seconds.

timeout --kill-after=5s 600s ctest --test-dir build/release --output-on-failure --timeout 300 --parallel 2 --output-log /tmp/opencode/k15-release-ctest.log
Result: exit 0; 25/25 passed; total 13.66 seconds.
```

The test processes exited; no remaining CTest or validation process was found.
`git diff --check` completed successfully.

### Existing MariaDB state

The only database inspected was the loopback development database
`kepler1007` (MariaDB 11.8.6). No rebuild or migration ran. A production
default asteroid preview (`build/release/src/kepler1007-asteroids
--target-system-count=1101 --batch-size=64`) returned
`status=complete idempotent=yes completed_through=1101`.

SELECT-only snapshots taken immediately before and after the preview were
byte-identical (`/tmp/opencode/k15-db-before.txt` and
`/tmp/opencode/k15-db-after.txt`; SHA-256
`dee88da1cb45c8badf01d88affcc7a889e6950d53db0bc999630a8047447b85e`).
The observed state included 1,101 systems, 13,770 celestial bodies, 12,665
orbits, 7,679 catalog observations, 1,698 asteroid fields, 7,371 pockets,
51,031 mineable nodes and 51,031 runtime rows; zero invalid runtime rows.

The separate `--verify-existing` acceptance mode was not run. Source
inspection showed it performs a temporary `UPDATE` followed by rollback; the
strictly read-only snapshot and production preview were used instead.

## Owner handoff

K1007-014 acceptance is recorded, the audit and proposed manifest are
complete, and all required non-mutating checks passed. The owner approved the
proposed manifest on 2026-12-18. That approval covers the proposed path list
only; no staging or commit was authorized or performed. The two dormant test
issues and the time-fixture discrepancy are disclosed above and do not alter
the preserved accepted results.

**STOP — MANIFEST APPROVED; NO STAGING OR COMMIT AUTHORIZED.** Any further
Git state change or file consolidation requires separate explicit
authorization.
