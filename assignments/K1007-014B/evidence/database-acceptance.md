# K1007-014B — Database Acceptance Evidence

Date: 2026-12-17  
Target: only the authorized local pre-LIVE `kepler1007` MariaDB 11.8.6 at
`127.0.0.1:3306`. Credentials were sourced from the ignored local environment
file and were not printed. No second database was used.

## V011 migration

The real Release migration runner was invoked after checking the configured
database name and loopback host:

```text
timeout --kill-after=5s 120s ./build/release/src/kepler1007-schema-migrate migrations
exit 0
applied V11
skipped V1–V10 (already applied, checksum verified)
```

V011 SHA-256:
`910b07247e6603829f22bfc07f9462348602686955bbc06dd4e6c19a7df04f83`.
MariaDB reported migration history 11 and all 10 new V011 tables. After
migration, before population, counts were 10,000 systems, 10,832 bodies, 828
orbits, two protected draft candidates and 7,679 catalog observations.

`tests/live-db-comparison-dump.sh` was run before and after the migration.
All 13 pre-existing core section row-count/hash headers matched byte-for-byte;
only schema-history and aggregate-count sections changed. The V011 schema-live
CTest initially exposed the stale `game_constants=12` cleanup expectation;
V011 correctly adds two constants. The expectation was updated to 14 and
rerun:

```text
timeout --kill-after=30s 600s cmake --build build/integration \
  --target kepler_schema_live_integration --parallel 2
exit 0
timeout --kill-after=30s 420s ctest --test-dir build/integration \
  -R '^kepler_schema_live_integration$' --output-on-failure --timeout 300
exit 0; 1/1 passed in 1.97s
```

The actual database had no `simulation_clock` row. Population preview uses
epoch zero in this state and does not initialize or mutate the runtime clock.

## Live population and generated moons

Population and moon previews are read-only and each approved apply commits one
bounded transaction. The first run targeted total ordinal 102, batch size 1.
The population preview hash was
`92d121cf1db661ab4e854b655c2a6df645dd80d2aa5542c7003050ea531ce6a2`.
An all-zero wrong approval exited 5 and created no population run. The correct
approval combined with `--fault-after-commits=1` exited 5 after commit and
reported resume at 103; DB inspection confirmed checkpoint 102 and exactly one
system row, four body metadata rows and three active orbit decisions. A normal
rerun returned `status=complete idempotent=yes`.

The generated-moon preview for ordinal 102 reported three planets, three
candidate moons and one zero-moon outcome. A wrong hash exited 5 with no moon
run row. The approved hash
`c768f8c6062686189dc056c5cdcc5ea333c23adf4f4e24495ca8d3263ac2d379`
committed three moons and three parent-relative orbits. The rerun returned
`status=complete idempotent=yes`. Observed-parent moon entries remained 617.

The same existing V2 identities were then resumed from ordinal 102 through
1,000 (899 synthetic systems) and then through 1,101 (1,000 synthetic
systems), with batch size 64. Each batch used a fresh preview hash followed by
the exact approved apply hash. Release elapsed wall times reported by the
bounded shell driver were 31 seconds to total count 1,000 and 3 seconds to
total count 1,101 for population. Generated-moon completion to total count
1,101 took 38 seconds. Logs were captured under `/tmp/opencode/` during the
run; these are temporary execution artifacts, not repository deliverables.

Population was expanded from total count 1,101 to 1,102, and generated moons
were completed through the same new ordinal. Before and after this target
increase, the joined ordered canonical population and moon hashes for the
first 1,000 synthetic ordinals (102–1,101) were identical:

```text
sha256: e8b892b5e6f0798d37a756058e836da42a2aaee44754a5f4cff13c09bcb8cc5c
before and after files compare byte-for-byte; target increased 1101 -> 1102
```

At total V2 target 1,102 (1,001 completed synthetic systems), the DB reported:

- 870 single-star systems; 131 binary systems (78 S-type, 53 P-type).
- 5,658 generated planets; 12 systems with zero planets; maximum observed
  population was 14 planets/system (policy maximum is 15).
- 5,658 generated-planet moon outcomes: 2,802 generated, 2,378 zero-moon,
  478 skipped; 5,927 generated moons.
- Protected observed counts remained 215 catalog planets, 617 observed-parent
  moons and two draft orbit candidates. Total active planetary orbits were
  5,869 (211 observed plus 5,658 generated); total lunar orbits were 6,544
  (617 observed plus 5,927 generated).

This is live evidence at one expansion target and a one-system target-growth
check, not the required two-clean-rebuild comparison, full 10,000-system
population, full concurrency/failure matrix, or million-system throughput.

## Permanent V011 constraints and population acceptance

`tests/live-db-constraints.sh` was extended to assert the 35-table V001–V011
schema and exercise V011 FK, unique-key, JSON and range/check constraints. The
first run reported 45 pass/1 fail: the proposed moon count 99,999 exceeded the
SQL `SMALLINT UNSIGNED` storage range before the intended domain CHECK. The
fixture was corrected to 30,000, still above the system-level bound but within
the storage type. Rerun:

```text
bash -n tests/live-db-constraints.sh
timeout --kill-after=10s 300s tests/live-db-constraints.sh
exit 0; 46 passed, 0 failed; counts/digests byte-identical before/after
```

The permanent additive test `tests/live-synthetic-population.sh` was executed
against the clean target-1,101 rebuild. Its first attempt correctly refused a
population target beyond the current V010 expansion. The test was updated to
expand V010 first; an intermediate attempt also found that the lock-session
marker was buffered while the lock was held, so that client now uses
`--unbuffered`. A complete rerun exited 0 and verified:

- Wrong approved population/moon hashes exited 5 before data writes.
- Changed population seed and generated-moon policy were rejected as identity
  conflicts.
- Concurrent population applies exited 5/0; the loser reported
  `population checkpoint advanced after preview`. Exactly one ordinal row was
  committed.
- Injected post-commit interruption exited 5, retained the expected checkpoint,
  and normal rerun was idempotent.
- With a live metadata-table write lock, the next population transaction
  failed diagnostically. Its checkpoint, system ledger, body count,
  provenance count, orbit count and metadata count were unchanged; the exact
  approved batch then recovered successfully.
- Concurrent generated-moon applies serialized (one exit 0, one stale
  checkpoint exit 5), committing one set of system checkpoints.
- The first 1,000 joined population/moon canonical hashes remained byte
  identical, SHA-256
  `e8b892b5e6f0798d37a756058e836da42a2aaee44754a5f4cff13c09bcb8cc5c`.
- A protected snapshot covering observed systems/bodies, catalog observations,
  observed planetary and moon orbits, the 617 observed-parent moon entries and
  outcomes/warnings, orbit solutions and element provenance compared
  byte-for-byte before/after; SHA-256
  `2c95032f19565211da2a3747a8f418bf20d902fc5d1c2e804012f1d2480b03c1`.

The strengthened script was run again after adding explicit body,
provenance, orbit and metadata count assertions around the interrupted
transaction; it exited 0. Both script runs are additive. The test script
expanded V010 and V2 completion through total ordinal 1,109.

## Clean baseline and final rebuilt database

The required clean baseline rebuild used total target 101 and batch size 64:

```text
/usr/bin/time -v timeout --kill-after=30s 540s env \
  KEPLER_UNIVERSE_TARGET_SYSTEM_COUNT=101 \
  KEPLER_UNIVERSE_BATCH_SIZE=64 \
  KEPLER_REBUILD_BUILD_DIR=build/release \
  tests/rebuild-dev-db.sh
exit 0; pipeline 16s; wall 16.20s; maximum RSS 88,872 KiB
```

Its 2,447,175-byte normalized dump SHA-256 was
`1dac587f9bae1116e4a7ecc975002f3bd72dfaafd5f322b6705a35240feb78e8`.
It contained 101 observed systems, 933 bodies, 7,679 catalog observations,
828 active orbits (211 planetary plus 617 lunar), 213 orbit solutions (211
applied plus two protected drafts), and no V010 expansion or V2 completion
records.

The database was then rebuilt once more to total 1,101, batch size 64, through
the same pinned-input pipeline. Exit 0; pipeline time 85s, `/usr/bin/time -v`
wall 1:25.05 and maximum RSS 88,988 KiB. The normalized dump SHA-256 was
`da639fcdc1cacb8f4768048be77957b6b2d9d89839dd6effd8879ab34d262cfa`, matching
both independent clean-rebuild dumps byte-for-byte. The database is left in
this reproducible, fully populated state:

- 1,101 systems: 101 observed and 1,000 V010 synthetic, each with a completed
  V2 population and moon checkpoint.
- 1,232 stars total (101 observed, 1,000 existing synthetic primaries and 131
  generated companions); 869 synthetic single-star systems, 78 S-type and 53
  P-type binaries, with 131 barycenters.
- 5,653 generated planets, including 12 systems with zero planets; maximum
  generated population 14 planets/system (the policy cap is 15).
- 5,922 generated moons. Of 5,653 generated-planet moon decisions, 2,799
  generated moons, 2,376 returned a valid zero-moon outcome and 478 were
  skipped. Skip reasons: 444 `host_hierarchy_ambiguous`, 34 `no_stable_slot`.
- 12,665 active orbits: 5,864 planetary (211 observed plus 5,653 generated),
  6,539 lunar (617 observed plus 5,922 generated), and 262 binary-component
  orbits. The two protected observed orbit drafts remain.
- 16 population batches and 16 generated-moon batches; both run ledgers report
  `completed_through=1101`, `requested_target=1101`.

The generated orbit index `uq_synthetic_system_population_ordinal` and moon
index `uq_synthetic_moon_system_ordinal` are composite indexes led by their
run IDs and followed by `system_ordinal`. MariaDB `EXPLAIN` for run-scoped
ordinal range loads selected each composite index as a covering range scan
(`Using where; Using index`), estimating 1,000 rows for the exercised
full-prefix query. Final counts and index/plan details are also captured in
`/tmp/opencode/k14b-db-final-audit.txt` (temporary, not a repository
deliverable).

After the final integration CTest, a fresh normalized dump compared byte for
byte with the final clean target-1,101 dump. Temporary acceptance expansion
through 1,109 was therefore replaced by the clean retained-input rebuild.
