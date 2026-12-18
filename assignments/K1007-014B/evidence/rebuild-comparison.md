# K1007-014B — Clean Rebuild Comparison

Date: 2026-12-17  
Database: only local pre-LIVE `kepler1007` (MariaDB 11.8.6). Both executions
used retained snapshot inputs, target total 1,101 systems, batch size 64,
default pinned v2 population/moon seeds and policies, Release tools, and the
same owner-authorized `tests/rebuild-dev-db.sh` pipeline. Each run verified
the target identity, retained snapshot and metadata hashes, V001–V011 pins,
then dropped/recreated only `kepler1007`.

## Run 1

```text
/usr/bin/time -v timeout --kill-after=30s 540s env \
  KEPLER_UNIVERSE_TARGET_SYSTEM_COUNT=1101 \
  KEPLER_UNIVERSE_BATCH_SIZE=64 \
  KEPLER_REBUILD_BUILD_DIR=build/release \
  tests/rebuild-dev-db.sh
exit 0
REBUILD OK; 96s reported by pipeline
Elapsed wall time: 1:36.30
Maximum resident set size: 88,856 KiB
```

Final normalized scientific dump:
`da639fcdc1cacb8f4768048be77957b6b2d9d89839dd6effd8879ab34d262cfa`.
It contained 1,101 systems, 1,000 V010 synthetic system mappings and
populations, 5,653 generated planets, 5,922 generated moons, 12,665 active
orbits, 7,679 catalog observations, and the preserved 211 observed planetary
orbits plus two protected drafts.

## Run 2

The same command and environment were executed a second time:

```text
exit 0
REBUILD OK; 93s reported by pipeline
Elapsed wall time: 1:32.71
Maximum resident set size: 89,004 KiB
```

The run-2 normalized dump SHA-256 was again
`da639fcdc1cacb8f4768048be77957b6b2d9d89839dd6effd8879ab34d262cfa`.
`cmp -s` of the full run-1/run-2 58,312,572-byte normalized dumps succeeded.
The comparison excludes surrogate IDs and operational timestamps, as
documented in `tests/live-db-comparison-dump.sh`; scientific and provenance
content remain included.

## Hierarchical propagated positions

For each run, an orbit TSV was generated from the active `orbits` rows. To
avoid surrogate-ID dependencies, body and parent references were remapped to
stable ordinal IDs ordered by system and body natural designations. Each
complete hierarchy contained 12,665 active orbits. The production
`kepler1007-orbit-positions --hierarchical` executable completed successfully
at both:

- t = 0 us: 12,665 positions; SHA-256
  `e9f8e651568929b2f22142fed8f84c7352ab8ca43179c7234e68107113c0705d`.
- t = 64,282,980,000,000 us (730 days + 14 days + 23 minutes): 12,665
  positions; SHA-256
  `d70f37bbdf93817e8ad73c6e7c3e945b7921fafa2d4d10595f32bf47010ea82a`.

The stable-ID orbit TSVs and both propagated position outputs compared
byte-for-byte across rebuilds. Release server startup was also exercised on
run 1 with `universe.max_loaded_systems=256` and one bounded tick: it loaded
exactly 256 systems (2,985 bodies, 275 stars, 1,113 planets and 2,725 orbits),
started successfully and completed one 50 ms tick without skipped ticks.

These are measured results for a 1,101-system rebuild (1,000 synthetic
systems), not a 10,000- or 1,000,000-system throughput claim.

## Final clean restoration

After running the live acceptance scripts (which expand the disposable local
database for failure/resume and concurrency cases), a third clean
target-1,101 rebuild was performed from the retained pinned inputs. It exited
0 in 85s pipeline time, 1:25.05 wall time, with 88,988 KiB maximum RSS. Its
58,312,572-byte normalized dump has SHA-256
`da639fcdc1cacb8f4768048be77957b6b2d9d89839dd6effd8879ab34d262cfa` and
compares byte-for-byte with both independent rebuilds above. A fresh dump
after the final integration CTest also compares byte-for-byte with this final
clean state.

The required clean target-101 baseline was separately rebuilt from the same
pipeline and is documented in `evidence/database-acceptance.md`; it contained
only the fixed observed fixture and no synthetic expansion or V2 completion.
