# K1007-014 — Database Acceptance Evidence

## Target and migration

Acceptance used only the existing local pre-LIVE `kepler1007` MariaDB
(`127.0.0.1`, MariaDB 11.8.6). No second database or remote service was used.
The installed HishaFramework 0.2.1 SDK supplied the production connection and
transaction path.

V012 was applied with the real `kepler1007-schema-migrate` executable after
the preflight source and database identity checks. The recorded migration
history was V001–V012 and the V012 checksum matched
`89e461197325a0f36ad3269c502daa9a08bdca723660b218511e750970bffc7f`.
V001–V011 files and the existing V002 `asteroid_field_properties` table were
left unchanged.

## Guarded preview/apply and recovery

The opt-in test was built and run with:

```text
timeout --kill-after=5s 600s cmake --build build/debug \
  --target kepler_validation_asteroid_live kepler1007-asteroids --parallel 2
timeout --kill-after=5s 610s bash tests/asteroid-live-acceptance.sh \
  build/debug/tests/kepler_validation_asteroid_live
```

The first attempt exposed an installed-SDK limitation: HishaFramework rejects
a `WITH` CTE inside a transaction. It failed closed during transactional
source revalidation before any asteroid row was persisted; a read-only check
confirmed zero asteroid run, completion, definition and runtime rows. The
transactional query was changed to equivalent nested SELECTs and the guarded
acceptance was rerun.

The successful run reported passing checks for:

- exact local database identity and fresh V012 asteroid tables;
- read-only preview shape and refusal of wrong batch approval, seed and policy;
- altered V010 expansion and V011 population identities;
- injected mid-batch failure and transaction rollback;
- concurrent apply serialization (one transaction commits);
- interruption/resume and uncertain-commit reconciliation;
- concurrent depletion, overdraw rejection, due respawn and idempotent retry.

The acceptance harness exercised its controlled first two batches. The
remaining batch ranges were each freshly previewed and applied with that
preview's approval hash using the production `kepler1007-asteroids` CLI:

```text
--target-system-count=1101 --batch-size=64
--apply --approved-batch=<fresh-preview-hash>
```

The resulting run completed through ordinal 1,101. A subsequent read-only
query reported 18 committed batches, 1,101 evaluated systems, 1,698 fields,
7,371 pockets and 51,031 nodes. The last batch contained 13 systems; all
others were bounded at 64 or fewer.

## Persisted data and invariants

Before the authorized clean rebuild, `pre-rebuild-database-metrics.txt`
recorded:

- Observed: 101 systems; 57 generated fields, 25 explicit zero-field outcomes
  and 19 reason-coded deferrals.
- Synthetic: 1,000 systems; 703 generated-field outcomes, 296 explicit
  zero-field outcomes and one reason-coded deferral.
- Host frames: 1,505 single-star, 101 binary S-type and 92 binary P-type
  fields.
- Per-system fields: 341 systems with zero, 316 with one, 205 with two, and
  decreasing positive counts through ten; none exceeded the configured
  0–15 bound.
- Per-field mineable nodes: all 1,698 fields were within the required 10–50
  range. The observed distribution had a minimum of 10 and maximum of 50.
- Per-field resource pockets: all fields had 1–8 pockets.
- Runtime-state cardinality: exactly 51,031 rows for 51,031 immutable nodes.

Post-apply checks found zero missing runtime rows, zero fields outside the
10–50 node bound and zero runtime quantities/state violating the schema
invariants. MariaDB table data/index allocation for asteroid tables is
recorded in the same metrics file.

## Constraints and read-only recheck

The live harness used isolated transactions to attempt a duplicate field
natural key, nonexistent host FK, invalid field width CHECK, and negative
runtime quantity CHECK. Each statement was rejected and its transaction rolled
back. The original host identity remained unchanged.

The production CLI identity negatives were then executed against the completed
clean 1,101-system run:

- Wrong seed with a stale approval exited 5 and reported
  `approved batch hash does not match the fresh preview`.
- Wrong policy exited 5 and reported
  `orphan asteroid generation_runs row is not adoptable`.
- A fresh production preview after both refusals still reported the run
  complete/idempotent through ordinal 1,101.

Captured outputs: `asteroid-cli-identity-negatives.txt` and
`final-cli-preview-after-negatives.txt`. Missing approval was independently
verified to exit 2 before a database connection in `asteroid-cli-negative.txt`.
The original fresh-run live harness also refused a wrong batch approval and
altered V010/V011 identities.

After acceptance, the test was extended with a no-persistent-write
`--verify-existing` mode and rerun. Its constraint and depletion probes execute
only in transactions that are rolled back:

```text
timeout --kill-after=5s 610s bash tests/asteroid-live-acceptance.sh \
  build/debug/tests/kepler_validation_asteroid_live --verify-existing
```

Exit status was 0; the complete captured output is
`database-acceptance-existing-readonly.txt`. It rechecked completed status,
counts, field/node/runtime invariants, FK/CHECK/unique rejection, and finite
representative node positions at game times 0, 64,326,180,000,000 microseconds
(2 years + 14 days + 23 minutes), and `INT64_MAX`. A rollback-only transaction
also marked a node depleted, projected it successfully, then verified the
runtime state was exactly restored by rollback.

## Preservation

Before the clean rebuild, the current normalized scientific dump was retained
as `pre-rebuild-canonical-dump.txt.gz`; its uncompressed SHA-256 is
`e58a5d2022b6e23da941154ff64a90fea185ad8c10918172c0c01c4ea104717c`.
Comparing it to the preflight baseline found 27 prior-science sections
byte-identical. Only schema migration, generation-run and aggregate-count
sections differed as expected from adding V012 and the independent asteroid
run. The two clean-rebuild comparison is recorded separately in
`rebuild-comparison.md`.

