# K1007-011 — Clean rebuild run #1 (evidence)

- **Assignment:** `assignments/K1007-011/assignment.md` (REQ-011-002, -003,
  -004, -005 partial).
- **Command:** `tests/rebuild-dev-db.sh` (repo root; default
  `KEPLER_REBUILD_BUILD_DIR=build/release`).
- **Run window:** 2026-12-16 (UTC), completed `2026-12-16T12:31:01Z`.
- **Wall time reported by script:** 11 s. **Exit status:** `0`.
- **Target:** local development database `kepler1007` @ `127.0.0.1:3306`
  (MariaDB 11.8.6-Ubuntu), account `kepler1007_app@127.0.0.1`. No other
  schema/host touched.
- **Binaries (Release, built from current sources at HEAD
  `616b7709fda144c2c52ceeb2c93fca7deebf8fd2`):**
  `build/release/src/kepler1007-schema-migrate`,
  `build/release/src/kepler1007-catalog`,
  `build/release/src/kepler1007-orbit-apply`.
- **Credentials:** supplied only via git-ignored `.local/database.env`; the
  script authenticates through `MYSQL_PWD` and never prints secret values.
- **Raw log:** reproduced verbatim below (119 lines).

## Result summary

| Stage | Outcome |
|---|---|
| env (identity + reachability) | OK — `kepler1007` @ 127.0.0.1, user `kepler1007_app@127.0.0.1` |
| inputs (snapshot + migration pins) | OK — snapshot sha256/size verified; 8/8 migration pins match |
| drop-create | OK — `kepler1007` dropped + recreated (utf8mb4), only this DB |
| migrate | OK — V1–V8 applied in order; 8 history rows, checksums match pins |
| import | OK — 101 systems, 101 catalog_ids, 316 bodies, 316 provenance, 7,679 observations; committed, no network |
| preview | OK — no DB access; 213 solutions, 1,704 provenance, 22 warnings, 101 eligibility |
| batch gate | OK — fresh preview batch_hash equals approved batch identity |
| apply | OK — **committed**; 2,040 ledger entries written, 0 skipped |
| verify | OK — all golden counts exact; source identity + ingest_batch confirmed |

### Deterministic identities (match K1007-010 recorded values)

- `manifest_hash`: `ef2c9f63f59c81fd929d2156edbf88198ba9b2b54ed52eb570b87e55f210d3bf`
- `batch_hash`: `bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a`
- catalog source: `nasa-nexsci-pscomppars` / `20261214T211546Z`
- ingest_batch: `k1007-004-20261214T211546Z`

### Golden verification counts (all hard checks passed)

| Quantity | Expected | Observed |
|---|---|---|
| schema_migrations | 8 | 8 |
| catalog_sources | 1 | 1 |
| systems | 101 | 101 |
| celestial_bodies | 316 | 316 |
| stars | 101 | 101 |
| planets | 215 | 215 |
| catalog_observations | 7,679 | 7,679 |
| body_provenance | 316 | 316 |
| system_catalog_ids | 101 | 101 |
| catalog_eligibility | 101 | 101 |
| eligible_systems | 99 | 99 |
| excluded_systems | 2 | 2 |
| generation_runs | 1 | 1 |
| orbit_apply_batches | 1 | 1 |
| committed_batches | 1 | 1 |
| orbit_apply_entries | 2,040 | 2,040 |
| orbit_solutions | 213 | 213 |
| draft_solutions (`lifecycle_status='draft'`) | 213 | 213 |
| orbits (activation NOT authorized) | 0 | 0 |
| asteroid_field_properties (no V009) | 0 | 0 |
| provenance_rows (observed, not forced) | 1,704 (K1007-010) | **1,704** |
| warnings (observed, not forced) | 22 (K1007-010) | **22** |

The observed provenance (1,704) and warnings (22) **exactly match** the
K1007-010 offline expectations — no scientific-content drift (REQ-011-004).

### Distinction: drafts vs stored solutions vs active orbits (REQ-011-010)

- **In-memory drafts:** 213 orbital solutions computed by the preview/apply
  pipeline (not written until apply).
- **Stored solutions:** 213 rows persisted in `orbit_solutions`, all
  `lifecycle_status='draft'` — this is the approved current milestone.
- **Active `orbits`:** 0 rows. The apply pipeline deliberately does NOT
  activate orbits or create/modify `celestial_bodies` (controlled-activation
  requirement REQ-011-005 / R044). No new bodies, moons, or asteroids
  (asteroid_field_properties = 0).

## Notes on this run

- This run follows two earlier partial attempts that correctly failed closed
  and are documented in `assignment-progress.md`:
  1. V005 migration defect (MariaDB 11.8 error 1901: CHECK on an
     `ON DELETE SET NULL` FK column) — fixed by changing `fk_oep_obs` to
     `ON DELETE RESTRICT` (documented deviation, `rebuild-contract.md` §4;
     revised V005 sha256 `0903efc4…36690`).
  2. A truncated approved-batch-hash pin (51 chars) in the rebuild script —
     corrected to the full 64-char hash byte-identical to the K1007-010
     verified value (`evidence/verification.md`).
- The catalog cache (`build/catalog-cache/pscomppars-k1007-004.csv`) was
  present and hash-verified, so the retained-`.gz` restore path was not
  exercised in this run (it is implemented and hash-gated; see
  `rebuild-contract.md` §3).
- No ad-hoc SQL data fixes: every row originates from the migration runner,
  the catalog importer, or the gated apply engine.

## Negative target-identity guards (R008/R012)

Valid sandbox tests (env file copied with the `export ` prefix handled
correctly; the earlier invalid attempt is documented in
`assignment-progress.md`). In each sandbox, `tests/rebuild-dev-db.sh` was
run with a single corrupted identity variable:

| Corrupted variable | Value | Result |
|---|---|---|
| `KEPLER_DB_NAME` | `kepler1007_negtest_guard` | Refused at `stage=env`: "refusing to rebuild anything other than 'kepler1007'", exit `1`, no DB connection attempted |
| `KEPLER_DB_HOST` | `10.99.99.99` | Refused at `stage=env`: "this script only rebuilds the LOCAL development database at 127.0.0.1", exit `1` |

After both refusals the real database was queried read-only and was
unchanged (still the pre-run half-migrated state V001–V004), confirming the
guards fail closed before any destructive or remote operation. Sandboxes
were deleted after the test.

## Full command output (verbatim)

```text
== [stage=env] environment, credentials (names only), target identity ==
target database : kepler1007 @ 127.0.0.1:3306
build dir       : build/release

== [stage=env] server reachability ==
server=11.8.6-MariaDB-5ubuntu0.1 from Ubuntu user=kepler1007_app@127.0.0.1

== [stage=inputs] pinned snapshot, metadata, migration checksums ==
retained artifact: assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz (hash verified)
snapshot        : build/catalog-cache/pscomppars-k1007-004.csv (15296268 bytes, sha256 verified)
migrations      : 8 files (V001-V008), all checksums match pins

== [stage=drop-create] drop and recreate kepler1007 (only this database) ==
database kepler1007 dropped and recreated (utf8mb4)

== [stage=migrate] apply migrations V001-V008 (real runner, checksum-verified) ==
kepler1007-schema-migrate: migrations applied to 'kepler1007'
applied V1
applied V2
applied V3
applied V4
applied V5
applied V6
applied V7
applied V8
schema_migrations: 8 rows, versions 1-8, all checksums match pins

== [stage=import] initialize NASA catalog from the pinned local snapshot ==
kepler1007-catalog import: LIVE WRITE MODE (--import) (one-time initialization)
snapshot: retrieved=20261214T211546Z rows=6477 precount=6477 bytes=15296268
sha256: 0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c
selection: systems=101 rejections=218
slot 0 (reserved): Kepler-1007
ingest_batch: k1007-004-20261214T211546Z
expected migrations: 8
source_id: 1
systems: created=101
catalog_ids: created=101
bodies: created=316
provenance: created=316
observations: created=7679
property rejections: 32
  rejected: host=14 Her planet= column=disc_year reason=inconsistent_system_parameter
  rejected: host=14 Her planet= column=disc_facility reason=inconsistent_system_parameter
  rejected: host=2MASS J19383260+4603591 planet= column=disc_year reason=inconsistent_system_parameter
  rejected: host=2MASS J19383260+4603591 planet= column=disc_facility reason=inconsistent_system_parameter
  rejected: host=47 UMa planet= column=disc_year reason=inconsistent_system_parameter
  rejected: host=7 CMa planet= column=disc_year reason=inconsistent_system_parameter
  rejected: host=7 CMa planet= column=disc_facility reason=inconsistent_system_parameter
  rejected: host=75 Cet planet= column=disc_year reason=inconsistent_system_parameter
  rejected: host=BD-11 4672 planet= column=disc_year reason=inconsistent_system_parameter
  rejected: host=BD-11 4672 planet= column=disc_facility reason=inconsistent_system_parameter
  rejected: host=Barnard's star planet= column=disc_year reason=inconsistent_system_parameter
  rejected: host=Barnard's star planet= column=disc_facility reason=inconsistent_system_parameter
  rejected: host=HD 108236 planet= column=disc_year reason=inconsistent_system_parameter
  rejected: host=HD 108236 planet= column=disc_facility reason=inconsistent_system_parameter
  rejected: host=HD 160691 planet= column=disc_year reason=inconsistent_system_parameter
  rejected: host=HD 160691 planet= column=disc_facility reason=inconsistent_system_parameter
  rejected: host=HD 176986 planet= column=disc_year reason=inconsistent_system_parameter
  rejected: host=HD 191939 planet= column=disc_year reason=inconsistent_system_parameter
  rejected: host=HD 191939 planet= column=discoverymethod reason=inconsistent_system_parameter
  rejected: host=HD 191939 planet= column=disc_facility reason=inconsistent_system_parameter
committed: yes dry_run: no

== [stage=preview] offline preview (no database access) ==
kepler1007-orbit-apply: preview (NO DATABASE ACCESSED)
solutions: 213 (P3_deferred: 0)
provenance rows: 1704
warnings: 22
eligibility rows: 101 (eligible: 99, excluded: 2)
manifest_hash: ef2c9f63f59c81fd929d2156edbf88198ba9b2b54ed52eb570b87e55f210d3bf
batch_hash: bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a
apply requires: --apply --approved-batch bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a
batch identity  : bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a (matches approved batch)
manifest hash   : ef2c9f63f59c81fd929d2156edbf88198ba9b2b54ed52eb570b87e55f210d3bf

== [stage=apply] transactional apply (gated, real SDK connection) ==
kepler1007-orbit-apply: preview (NO DATABASE ACCESSED)
solutions: 213 (P3_deferred: 0)
provenance rows: 1704
warnings: 22
eligibility rows: 101 (eligible: 99, excluded: 2)
manifest_hash: ef2c9f63f59c81fd929d2156edbf88198ba9b2b54ed52eb570b87e55f210d3bf
batch_hash: bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a
apply requires: --apply --approved-batch bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a
kepler1007-orbit-apply: apply status: committed
batch_hash: bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c5d455f630234c9e4a
ledger entries written: 2040
targets skipped (idempotent): 0
batch committed to 'kepler1007'

== [stage=verify] golden counts, source identity, committed state ==
  schema_migrations          8
  catalog_sources            1
  systems                    101
  celestial_bodies           316
  stars                      101
  planets                    215
  catalog_observations       7679
  body_provenance            316
  system_catalog_ids         101
  catalog_eligibility        101
  eligible_systems           99
  excluded_systems           2
  generation_runs            1
  orbit_apply_batches        1
  committed_batches          1
  orbit_apply_entries        2040
  orbit_solutions            213
  draft_solutions            213
  orbits                     0
  asteroid_field_properties  0
  catalog_source             nasa-nexsci-pscomppars|20261214T211546Z
  ingest_batch               k1007-004-20261214T211546Z
  provenance_rows            1704 (K1007-010 offline expectation: 1704)
  warnings                   22 (K1007-010 offline expectation: 22)

REBUILD OK: kepler1007 rebuilt from pinned inputs in 11s (stage=verify complete)
```

Exit status: `0` (`PIPE_EXIT=0`).