# K1007-014 — Clean Rebuild Comparison

## Procedure and scope

All rebuilds used `tests/rebuild-dev-db.sh` against only the authorized
loopback `kepler1007` MariaDB database. Each command validated the target,
retained NASA snapshot and metadata, authorized activation artifacts, and
V001–V012 source checksums before its guarded drop/recreate of that one
pre-LIVE schema. The rebuild path used no network acquisition. Each asteroid
batch was freshly previewed and applied with its matching batch hash.

The two independent full comparison runs were:

```text
timeout --kill-after=5s 3600s /usr/bin/time -v \
  -o assignments/K1007-014/evidence/rebuild-1-time.txt \
  env KEPLER_REBUILD_BUILD_DIR=build/release \
      KEPLER_UNIVERSE_TARGET_SYSTEM_COUNT=1101 \
      KEPLER_UNIVERSE_BATCH_SIZE=64 \
  bash tests/rebuild-dev-db.sh

timeout --kill-after=5s 3600s /usr/bin/time -v \
  -o assignments/K1007-014/evidence/rebuild-2-time.txt \
  env KEPLER_REBUILD_BUILD_DIR=build/release \
      KEPLER_UNIVERSE_TARGET_SYSTEM_COUNT=1101 \
      KEPLER_UNIVERSE_BATCH_SIZE=64 \
  bash tests/rebuild-dev-db.sh
```

Each exited 0. Rebuild 1 took 188 seconds per the script and 3:07.91 by
`/usr/bin/time -v`, with reported maximum RSS 88,880 KiB. Rebuild 2 took 182
seconds per the script and 3:02.49 measured wall time, with reported maximum
RSS 89,028 KiB. Complete stage output and timing transcripts are
`rebuild-1.log`, `rebuild-1-time.txt`, `rebuild-2.log`, and
`rebuild-2-time.txt`.

Between those two full comparison runs, the required observed-only baseline
was independently rebuilt with target 101 and batch size 64. It exited 0 in
23 seconds per the script (23.20 seconds measured wall time; maximum RSS
88,992 KiB). It had 101 systems, no V010/V2 synthetic rows, 933 bodies, 828
orbits, 7,679 catalog observations and 101 explicit asteroid outcomes:
57 generated-field outcomes, 25 zero-field outcomes and 19 reason-coded
deferrals. The asteroid ledger contained 108 fields, 482 pockets and 3,431
nodes/runtime rows in two batches. Its run and read-only validation are
recorded in `rebuild-101.log`, `rebuild-101-time.txt`,
`rebuild-101-database-metrics.txt`, and `rebuild-101-live-verify.txt`.

## Canonical equality

After each 1,101-system rebuild,
`tests/live-db-comparison-dump.sh` emitted a normalized,
surrogate-ID/timestamp-free scientific dump including V012 immutable asteroid
run, batch, completion, field, pocket and node definitions. Mutable runtime
mining state is excluded by design.

| Output | Uncompressed bytes | SHA-256 |
|---|---:|---|
| Rebuild 1 | 93,263,787 | `e58a5d2022b6e23da941154ff64a90fea185ad8c10918172c0c01c4ea104717c` |
| Rebuild 2 | 93,263,787 | `e58a5d2022b6e23da941154ff64a90fea185ad8c10918172c0c01c4ea104717c` |

`cmp` returned 0 for the two full dumps. Rebuild 1 also compared byte-for-byte
equal to the normalized dump captured from the pre-rebuild completed database.
The deterministic gzip artifacts are retained as
`rebuild-1-canonical-dump.txt.gz` and `rebuild-2-canonical-dump.txt.gz`; each
has SHA-256
`8f083f9fd4fa090ecb6b651613b425dede1a7c1347107ac4142ebd0f8a4a097d`.
Dump transcripts and per-section counts/hashes are in
`rebuild-1-dump.log` and `rebuild-2-dump.log`.

The dump reported 1,101 completions, 1,698 fields, 7,371 pockets and 51,031
mineable nodes. The run committed 18 bounded transactions (17 batches of 64
systems and a final 13-system batch). The previous normalized baseline
comparison found all 27 non-additive scientific sections byte-identical:
NASA systems/observations/provenance, activated orbit content, V010/V011
synthetic definitions and their population/moon ledgers. All 11 previous
migration rows, five prior generation-run records and 21 prior aggregate
count keys were retained; V012 and asteroid entries were additive. The
preservation details are in `prior-science-preservation.txt`.

## Position equality and final database state

The no-persistent-write `--verify-existing` acceptance completed after each
full rebuild. Its constraint and temporary-depletion probes were rolled back.
Complete outputs are `rebuild-1-live-verify.txt` and
`rebuild-2-live-verify.txt`; both files are byte-identical. The representative
node produced the same finite coordinates in both rebuilds:

| `game_time_us` | x (m) | y (m) | z (m) |
|---:|---:|---:|---:|
| 0 | 6.5849e9 | 1.82688e11 | 5.64542e9 |
| 64,326,180,000,000 | 7.57064e10 | -1.65437e11 | -1.75212e10 |
| 9,223,372,036,854,775,807 | -1.17705e11 | -1.39365e11 | 1.28142e10 |

The existing development database is left in the clean, reproducible
target-1,101 state from rebuild 2, with runtime rows initialized and no test
depletion persisted. No million-system database throughput is claimed; the
largest pure-generation scale separately executed is 100,000 systems.

