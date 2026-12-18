# K1007-011 — Clean rebuild runs #2 and #3, deterministic comparison (evidence)

- **Assignment:** `assignments/K1007-011/assignment.md` (REQ-011-008;
  register R040, R061–R065).
- **Command:** `tests/rebuild-dev-db.sh` (repo root; default
  `KEPLER_REBUILD_BUILD_DIR=build/release`), executed under
  `timeout --kill-after=10s 300s`.
- **Run window:** 2026-12-16 (UTC), after the fault-acceptance suite
  (`evidence/faults-run.log`, 54/54) had left the database golden.
- **Target:** local development database `kepler1007` @ `127.0.0.1:3306`
  (MariaDB 11.8.6-Ubuntu), account `kepler1007_app@127.0.0.1`. No other
  schema/host touched.
- **Binaries (Release, current sources):**
  `build/release/src/kepler1007-schema-migrate`,
  `build/release/src/kepler1007-catalog`,
  `build/release/src/kepler1007-orbit-apply`.
- **Credentials:** supplied only via git-ignored `.local/database.env`;
  never printed.
- **Raw logs:** `evidence/rebuild-run-2.log`
  (sha256 `1ca7614ff295ab0d31f619efbe5ebef283c42e5abb852a7388333637e91b3370`),
  `evidence/rebuild-run-3.log`
  (sha256 `fb86c0b5bcff580e10dbc82bf54444c42c35a744a01c58767e5d0c05aa82cb14`).
- **Comparison dumps:** `evidence/comparison-dump-run2.txt`,
  `evidence/comparison-dump-run3.txt` (each 2,074,139 bytes).

## 1. Why two extra runs

REQ-011-008 requires **at least two clean rebuilds from empty
`kepler1007`** compared against each other. Run #1
(`evidence/rebuild-run-1.md`) predates the comparison-dump tool; this
evidence adds runs #2 and #3 so that two clean rebuilds exist **with**
byte-level scientific-content comparison, plus a third independent
rebuild on the normal path.

| Run | Cache state at start | Path exercised | Wall time | Exit |
|---|---|---|---|---|
| #1 | cache present | normal (verified) | 11 s (script) | 0 |
| #2 | cache CSV **moved aside** | **retained-`.gz` restore (recovery path)** | 9.9 s (`time real 0m9.908s`; script: 10 s) | 0 |
| #3 | cache present | normal | 10.2 s (`time real 0m10.241s`; script: 10 s) | 0 |

## 2. Run #2 — automated recovery path demonstrated live (R064)

Before run #2 the cached CSV was moved aside
(`build/catalog-cache/pscomppars-k1007-004.csv` → `*.pre-run2.bak`; the
backup's sha256 `0ce2537e…a42c` was recorded). The script then ran with
**no network access and no manual data entry**:

```text
== [stage=inputs] pinned snapshot, metadata, migration checksums ==
retained artifact: assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz (hash verified)
cache incomplete — restoring from retained artifact (no network)
snapshot        : build/catalog-cache/pscomppars-k1007-004.csv (15296268 bytes, sha256 verified)
migrations      : 8 files (V001-V008), all checksums match pins
```

The restored CSV was verified **byte-identical** to the backup
(sha256 `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`
both before and after restore); the backup was then deleted. This is the
implemented automated recovery path of `rebuild-contract.md` §3 exercised
end-to-end — nothing in the rebuild depends on the network or on manual
steps, so no BLOCKED report is required.

All downstream stages of run #2 passed identically to run #1: drop/create
(only `kepler1007`), V1–V8 checksum-verified, importer committed
(101/101/316/316/7,679), preview no-DB-access, batch gate matched the
approved identity, apply **committed** (2,040 ledger entries, 0 skipped),
verify stage all golden counts exact. Final line:

```text
REBUILD OK: kepler1007 rebuilt from pinned inputs in 10s (stage=verify complete)
```

## 3. Run #3 — second clean rebuild, normal path

Run #3 executed the same script with the cache present (no restore line in
the log — the normal path). Same result: exit 0, 10 s, all golden counts
exact, same pinned identities.

### Deterministic identities (identical in runs #1, #2, #3)

- `manifest_hash`: `ef2c9f63f59c81fd929d2156edbf88198ba9b2b54ed52eb570b87e55f210d3bf`
- `batch_hash`: `bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a`
- catalog source: `nasa-nexsci-pscomppars` / `20261214T211546Z`
- ingest_batch: `k1007-004-20261214T211546Z`
- snapshot sha256: `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`

## 4. Deterministic scientific-content comparison (R062, R063)

Tool: `tests/live-db-comparison-dump.sh` (new, retained). It dumps the
scientific content of `kepler1007` normalized and sorted by natural keys:

- **Excluded (R063, deliberately non-deterministic):** every surrogate
  `AUTO_INCREMENT` id (`source_id`, `system_id`, `body_id`,
  `observation_id`, `run_id`, `batch_id`, `entry_id`, `solution_id`,
  `eligibility_id`, `warning_id`) — all joins go through natural keys —
  and wall-clock timestamps (`created_at`, `updated_at`, `applied_at`,
  `completed_at`, `ingested_at`).
- **Included:** `catalog_observations.observed_at` (a scientific value
  carried from the pinned NASA snapshot, not an ingestion timestamp) and
  the pipeline's own content hashes (`canonical_hash`, `entry_hash`,
  `basis_hash`, migration `checksum_hex`) — deterministic by design.
- Per-section row counts + sha256, and one whole-dump sha256.
- The script refuses any target other than `kepler1007` @ `127.0.0.1` and
  aborts on any SQL error (an error can never masquerade as "0 rows").

### Result: byte-identical across three independent captures

| Capture | State | Dump sha256 |
|---|---|---|
| pre-run-2 dry run | post-fault-suite golden state | `f5c78ccc88d3fc5fbbe4bb07c281c67455dcf6bf58bc75c900bd54345fb80ed0` |
| run #2 dump | clean rebuild, recovery path | `f5c78ccc88d3fc5fbbe4bb07c281c67455dcf6bf58bc75c900bd54345fb80ed0` |
| run #3 dump | clean rebuild, normal path | `f5c78ccc88d3fc5fbbe4bb07c281c67455dcf6bf58bc75c900bd54345fb80ed0` |

`cmp` confirms **byte-identical** files (2,074,139 bytes each). Section
hashes (run-2 dump; run-3 identical):

| Section | Rows | sha256 (first 16) |
|---|---|---|
| schema_migrations | 8 | `436454a892d3b995` |
| catalog_sources | 1 | `77aa4846199a1c54` |
| generation_runs | 1 | `5b9babb587f54266` |
| orbit_apply_batches | 1 | `9429dfcbf3446f50` |
| systems | 101 | `8a18165f7bd8604e` |
| celestial_bodies | 316 | `16042b52e705320b` |
| catalog_observations | 7,679 | `4ce5996480804dc3` |
| body_provenance | 316 | `d800df0f18b8d12c` |
| catalog_eligibility | 101 | `03f35d17334cc2c3` |
| orbit_solutions | 213 | `b5caa030c6adfd62` |
| orbit_element_provenance | 1,704 | `2f2ccfc0992bddf4` |
| orbit_scientific_warnings | 22 | `46d6fb431453f335` |
| orbit_apply_entries | 2,040 | `921b5cc131949f4d` |
| orbits | 0 | `e3b0c44298fc1c14` (empty) |
| counts | 15 | `151c14500665d6ee` |

This covers every comparison dimension REQ-011-008 names: schema versions
(`schema_migrations` + checksums), catalog identity (`catalog_sources`,
`generation_runs` parameters incl. snapshot sha256), observed counts
(`counts`), orbital solution identities (`orbit_solutions` incl. per-row
`canonical_hash`), provenance (`orbit_element_provenance` 1,704),
warnings (`orbit_scientific_warnings` 22), and deterministic hashes
(per-section + whole-dump sha256).

**Run #1 equivalence note (honest scoping):** run #1 predates the dump
tool, so its equivalence to runs #2/#3 is established at the
identity-and-count level: every golden count, the manifest/batch hashes,
the source identity, and the ingest batch are identical across all three
runs (run-1 table §"Golden verification counts" vs run-2/3 logs). The
byte-level comparison applies to runs #2 vs #3 (and to the post-fault
golden state).

### Dump-design note found during development

The first dump attempt silently emitted 0 rows for `orbit_solutions`:
every persisted draft has `system_id = NULL` (system linkage is
established via `subject_key` at activation time, consistent with R035 —
drafts are independent of `celestial_bodies`). The query used an
`INNER JOIN systems` and dropped all rows; the `section()` helper did not
detect the resulting emptiness because the query itself succeeded. Fixed
by (a) `LEFT JOIN systems` for the solutions section and (b) making
`section()` abort on any SQL error so a failed query can never masquerade
as an empty section. The retained dump script contains both fixes.

## 5. Golden counts (runs #2 and #3; identical to run #1)

All hard checks in the script's verify stage passed:

| Quantity | Expected | Observed |
|---|---|---|
| schema_migrations | 8 | 8 |
| catalog_sources | 1 | 1 |
| systems | 101 | 101 |
| celestial_bodies | 316 | 316 |
| stars / planets | 101 / 215 | 101 / 215 |
| catalog_observations | 7,679 | 7,679 |
| body_provenance | 316 | 316 |
| system_catalog_ids | 101 | 101 |
| catalog_eligibility | 101 | 101 |
| eligible / excluded | 99 / 2 | 99 / 2 |
| generation_runs | 1 | 1 |
| orbit_apply_batches (committed) | 1 | 1 |
| orbit_apply_entries | 2,040 | 2,040 |
| orbit_solutions (all `draft`) | 213 | 213 |
| orbits (activation NOT authorized) | 0 | 0 |
| asteroid_field_properties | 0 | 0 |
| provenance_rows | 1,704 (K1007-010) | 1,704 |
| warnings | 22 (K1007-010) | 22 |

## 6. Recreability statement (pre-LIVE policy)

From an **empty** `kepler1007`, the retained inputs alone reproduce the
full golden state with no network and no manual data entry:

1. `migrations/V001..V008*.sql` (pinned sha256 in `rebuild-contract.md`
   §4; V005 revised `0903efc4…36690`);
2. `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz`
   (sha256 `6a049dd7…`, hash-verified by the script) +
   `assignments/K1007-004/evidence/pscomppars-k1007-004.meta`;
3. the retained scripts `tests/rebuild-dev-db.sh`,
   `tests/live-db-comparison-dump.sh`;
4. generator provenance is recorded in the database itself
   (`generation_runs.parameters`: algorithm_version, config_identity,
   snapshot_sha256, snapshot_bytes, catalog_version — deterministic).

Three independent rebuilds (plus the fault-suite recovery applies)
produced byte-identical scientific content. No prerequisite is missing;
no BLOCKED report is required.

## 7. Register mapping

| Reg | Covered by | Result |
|---|---|---|
| R040 | §3, §4 | manifest/batch hashes identical across runs #1–#3 + all apply events |
| R061 | §1–§3 | runs #2 and #3: two clean rebuilds from empty DB, exit 0 |
| R062 | §4 | all comparison dimensions equal (byte-identical dumps) |
| R063 | §4 | surrogate ids + wall-clock timestamps excluded; design documented |
| R064 | §2 | recovery path demonstrated live (cache removed → retained `.gz` restore, no network) |
| R065 | §1, logs | elapsed times recorded; verbatim logs retained |