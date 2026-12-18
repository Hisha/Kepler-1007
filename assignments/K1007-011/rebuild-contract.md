# K1007-011 — Rebuild contract

Normative description of the single, repeatable clean-rebuild process for
the local development `kepler1007` MariaDB database. Implemented by
`tests/rebuild-dev-db.sh` (owner-authorized, K1007-011). Policy basis:
`AGENTS.md` § "Pre-LIVE data policy" and `assignments/K1007-011/assignment.md`
REQ-011-002.

## 1. Scope and authorization

- Target: ONLY the local development database `kepler1007` at
  `127.0.0.1:3306` (MariaDB 11.8.6, Ubuntu). No other schema, database, or
  host is ever touched. The script refuses to run if `KEPLER_DB_NAME` is not
  `kepler1007` or `KEPLER_DB_HOST` is not `127.0.0.1`.
- Pre-LIVE policy: all database state is disposable and must be
  reconstructible from retained inputs (see `AGENTS.md`). No backup of the
  old database is taken or required; the retained source artifacts below are
  the reconstruction basis.
- Authorization: owner-approved assignment K1007-011 (repeated drop/rebuild
  of the identified dev database). Re-running the script is always safe.

## 2. Single rebuild command

```bash
# From the repository root, with the routine Release binaries built:
tests/rebuild-dev-db.sh
```

Optional override of the binary tree (must contain the three tools):

```bash
KEPLER_REBUILD_BUILD_DIR=build/debug tests/rebuild-dev-db.sh
```

Required environment: `.local/database.env` (git-ignored; sourced by the
script) supplying `KEPLER_DB_HOST`, `KEPLER_DB_PORT`, `KEPLER_DB_NAME`,
`KEPLER_DB_USER`, `KEPLER_DB_PASSWORD`, `KEPLER_DB_CA_FILE`. Credential
values are never printed; the DB client authenticates via `MYSQL_PWD` and
the tools report variable NAMES only.

Exit status: `0` only when every stage succeeded and all golden checks
passed; nonzero with a `REBUILD FAILED [stage=...]` diagnostic otherwise.
The script never claims success from leftover rows: every stage runs against
a freshly created empty database.

## 3. Reconstructible data sources (pinned)

| Input | Location | Pin |
|---|---|---|
| NASA pscomppars snapshot (cache copy) | `build/catalog-cache/pscomppars-k1007-004.csv` | sha256 `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`, 15,296,268 bytes, 6,477 data rows |
| Snapshot cache metadata | `build/catalog-cache/pscomppars-k1007-004.meta` | `retrieved_utc=20261214T211546Z`, `sha256`/`byte_count` must match the pin above |
| Retained protected artifact (recovery) | `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` | sha256 `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3`, 1,085,150 bytes |
| Retained evidence metadata | `assignments/K1007-004/evidence/pscomppars-k1007-004.meta` | byte-identical to the cache `.meta` |
| Migrations V001–V008 | `migrations/*.sql` | 8 sha256 pins embedded in the script (table in §4) |

Network recovery path: if the cache `.csv`/`.meta` is missing, the script
restores it deterministically from the retained `.gz` (hash-verified) and
the retained `.meta` — no NASA re-download. A fresh download is only a
last-resort owner-approved recovery path (AGENTS.md pre-LIVE policy) and is
NOT part of this contract.

## 4. Schema (V001–V008) and checksum pins

Applied in version order by the real migration runner
(`kepler1007-schema-migrate`), which records and checksum-verifies every
file. The catalog importer independently enforces the identical mapping
before import. Pins (sha256 of file bytes):

| Version | File | SHA-256 |
|---|---|---|
| V001 | `V001__foundation.sql` | `1fd74db2dac48eac7bf61143e37dcf2d2b73b1af54321c907848416ef4b2af2f` |
| V002 | `V002__bodies_and_orbits_core.sql` | `94994b67d6670ff2e9a03a243d1af26dc92fed26c9bf4a1a854c204da062da62` |
| V003 | `V003__provenance_and_clock.sql` | `3994a8174924740913a9e069424f412cd6fdc4cf3b02e7c8c5b09ec29aa1340d` |
| V004 | `V004__orbit_solutions.sql` | `ca63e51526ac3f80fdfab457babe2575d44328b7e8766346db9d333d2919caed` |
| V005 | `V005__orbit_element_provenance.sql` | `0903efc49f57b846da75be6ca48eccc44e1f092bd5f3c4910d4c60a30ee36690` † |
| V006 | `V006__orbit_scientific_warnings.sql` | `0a8f4b7bf96e40f0114ed6e71fb5ec05b29fd2b108ac2a3762cbfb33afeb544a` |
| V007 | `V007__catalog_eligibility.sql` | `3a63e28395f7d05839f0c5c84090832cf394f2b9f802158b3ec76d8e39f5d980` |
| V008 | `V008__orbit_apply_ledger.sql` | `3c2f86a61b72c757efb9861f740d437be88128506a269ae20698b29e709f5fa6` |

† **K1007-011 documented deviation from the K1007-009/010 design.** The
owner-approved K1007-009 migration-proposal §3 specified
`fk_oep_obs ... ON DELETE SET NULL`, but MariaDB 11.8 (error 1901,
`Function or expression 'source_observation_id' cannot be used in the CHECK
clause`) forbids a CHECK constraint that references a column whose foreign
key uses `ON DELETE SET NULL`. The scientific-integrity CHECKs
(`ck_oep_observed`, `ck_oep_generated`) must reference
`source_observation_id`, so `SET NULL` is unimplementable on this platform.
V005 was therefore changed to `ON DELETE RESTRICT`: every CHECK constraint
and the FK itself are preserved, and a referenced NASA observation can no
longer be deleted or silently unbound (strengthening REQ-011-005 "original
NASA observation records must never be overwritten"). No import/apply
pipeline step deletes `catalog_observations`, so there is no functional
downside. The original V005 (sha256 `8960b82c…4cb0`) was **never applied**
to any database (it failed at V5 on first execution during K1007-011), so
this is a fix to an unapplied migration, fully documented with a rebuild and
the revised checksum above, as required by assignment §1. The K1007-010
evidence files retain the original checksum as a historical record and are
not modified.

Resulting tables (19): `game_constants`, `catalog_sources`,
`generation_runs` (V001); `body_types`, `systems`, `system_catalog_ids`,
`celestial_bodies`, `asteroid_field_properties` (V002);
`catalog_observations`, `orbits`, `body_provenance`, `simulation_clock`
(V003); `orbit_solutions` (V004); `orbit_element_provenance` (V005);
`orbit_scientific_warnings` (V006); `catalog_eligibility` (V007);
`orbit_apply_batches`, `orbit_apply_entries` (V008).

## 5. Reconstruction stages (fixed order)

1. **env** — source `.local/database.env`; guard DB name/host; verify the
   three tools exist; verify server reachability (identity only, no secrets).
2. **inputs** — verify retained artifact hash; restore cache from it if
   missing; verify snapshot sha256/byte size and cache metadata; verify all
   8 migration checksums against the pins. Fail closed before any DDL.
3. **drop-create** — `DROP DATABASE IF EXISTS kepler1007; CREATE DATABASE
   kepler1007 CHARACTER SET utf8mb4;` (fixed SQL naming exactly one
   database; no other schema can be affected). Verify recreation.
4. **migrate** — `kepler1007-schema-migrate migrations` (real runner;
   checksum-verified history). Verify 8 rows, versions 1–8, checksums.
5. **import** — `kepler1007-catalog import --import` (supported importer;
   transactional; refuses a populated catalog; enforces the migration
   mapping; offline, no network).
6. **preview** — `kepler1007-orbit-apply --snapshot <csv> --metadata <meta>`
   (offline; NO database access). Extract `batch_hash`; REQUIRE it to equal
   the approved batch identity
   `bbf4fdda32c7f4dcf38e21c62f9db4be4d00a5201e3124c9e4a`; refuse on drift.
7. **apply** — `kepler1007-orbit-apply ... --apply --approved-batch <hash>`
   (gated; one explicit transaction through the real HishaFramework MariaDB
   provider; ledger-classified idempotent recovery; fail-closed).
8. **verify** — golden counts (§6), catalog source identity, committed
   batch state. Any mismatch fails the rebuild with a diagnostic.

No ad-hoc SQL data fixes exist at any stage; every row in the final database
is produced by the migration runner, the catalog importer, or the apply
engine from the pinned inputs above.

## 6. Golden verification counts

Hard checks (rebuild fails on mismatch):

| Quantity | Expected |
|---|---|
| `schema_migrations` rows | 8 (V001–V008, pinned checksums) |
| `catalog_sources` | 1 (`nasa-nexsci-pscomppars`, `20261214T211546Z`, batch `k1007-004-20261214T211546Z`) |
| `systems` | 101 |
| `celestial_bodies` | 316 (101 stars + 215 planets) |
| `catalog_observations` | 7,679 |
| `body_provenance` | 316 |
| `system_catalog_ids` | 101 |
| `catalog_eligibility` | 101 (99 eligible + 2 excluded) |
| `generation_runs` | 1 |
| `orbit_apply_batches` | 1, state `committed` |
| `orbit_apply_entries` | 2,040 (213 solutions + 1,704 provenance + 22 warnings + 101 eligibility) |
| `orbit_solutions` | 213, all `lifecycle='draft'` |
| `orbits` | 0 (activation is NOT authorized by this pipeline) |
| `asteroid_field_properties` | 0 (no asteroid/moon generation) |

Observed-not-forced checks (recorded for owner review; mismatch does not
fail the rebuild — REQ-011-004 "do not force counts"):

- `orbit_element_provenance` rows (K1007-010 offline expectation: 1,704)
- `orbit_scientific_warnings` rows (K1007-010 offline expectation: 22)

## 7. Seed, generator, and determinism

- Seed: `20261215` (`preview::kDefaultSeed`), recorded in
  `generation_runs.seed`.
- Generator identity: pinned `GenerationConfig`
  (`generator_key`, `algorithm_version`, `config_identity`), recorded in
  `generation_runs`.
- Source identities: snapshot sha256/byte count, catalog version
  (`retrieved_utc`), source key — recorded in `catalog_sources` and the
  apply manifest; `manifest_hash`/`batch_hash` are deterministic over
  (identity, ordered drafts, eligibility) and were byte-identical across
  consecutive K1007-010 runs.
- Scientific content (counts, solution identities, provenance, warnings,
  hashes) is reproducible across rebuilds; database surrogate IDs
  (`*_id` AUTO_INCREMENT) and timestamps (`*_at`) are deliberately
  excluded from scientific comparison (REQ-011-008).

## 8. Failure semantics

- Every stage failure exits nonzero immediately with a stage-tagged
  diagnostic; no partial success is ever reported.
- The apply engine is transactional: a mid-apply failure rolls back to the
  pre-apply state (ledger-classified recovery on retry). Migration DDL is
  NOT transactional in MariaDB (implicit commits); recovery after a failed
  migration is always a full re-run of this script from stage 3.
- The catalog importer aborts cleanly on its fault hook and refuses a
  populated catalog; recovery is again a full script re-run.
- Idempotence: re-running `apply` without a rebuild is safe (all targets
  skipped, zero new rows); re-running the whole script is the canonical
  recovery to known-good state (REQ-011-006).

## 9. What this rebuild does NOT do

- No new celestial bodies, moons, asteroids, or V009 content.
- No activation: `orbits` stays empty; solutions remain `draft`.
- No network access; no NASA re-download while the pinned snapshot is valid.
- No writes to any database other than `kepler1007`.
- No git staging/commits; no modification of retained artifacts or prior
  assignment evidence.