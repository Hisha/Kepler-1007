# K1007-011 preflight evidence

Recorded 2026-12-16 before any destructive action. Credentials are never
printed; all DB access uses `set -a; source .local/database.env; set +a`
(git-ignored; `KEPLER_DB_HOST/PORT/NAME/USER/PASSWORD/CA_FILE`).

## 1. Repository state (REQ-011-001)

- Branch `master`, HEAD `616b7709fda144c2c52ceeb2c93fca7deebf8fd2`
  (K1007-005). Nothing staged, nothing committed (kept that way).
- Tracked modifications (pre-existing, preserved):
  - `src/CMakeLists.txt`
  - `tests/CMakeLists.txt`
  - `tests/test_orbit_rules.cpp`
- Untracked (pre-existing, preserved): `assignments/K1007-006..011`,
  `migrations/V004..V008*.sql`, `src/generation/`, `src/persistence/`,
  `src/preview/`, `tests/test_generation.cpp`, `tests/test_orbit_preview.cpp`,
  `tests/test_persistence.cpp`, `tests/test_snapshot_generation.cpp`,
  `tests/orbit_preview_acceptance.cmake`, `tests/snapshot_generation_acceptance.cmake`,
  `assignments/K1007-007-assignment.md`, `assignments/K1007-008-assignment.md`.
- `sessions/` owner-managed (untouched); `.local/` preserved (not exposed).

## 2. Migration files and checksums (REQ-011-001)

`sha256sum migrations/*.sql` (8 files, V001–V008; none edited by this
assignment):

| File | SHA-256 |
|---|---|
| V001__foundation.sql | `1fd74db2dac48eac7bf61143e37dcf2d2b73b1af54321c907848416ef4b2af2f` |
| V002__bodies_and_orbits_core.sql | `94994b67d6670ff2e9a03a243d1af26dc92fed26c9bf4a1a854c204da062da62` |
| V003__provenance_and_clock.sql | `3994a8174924740913a9e069424f412cd6fdc4cf3b02e7c8c5b09ec29aa1340d` |
| V004__orbit_solutions.sql | `ca63e51526ac3f80fdfab457babe2575d44328b7e8766346db9d333d2919caed` |
| V005__orbit_element_provenance.sql | `8960b82c0460226b578b0bc51408b3c4ae20911f96e4eb3028a2b3c061624cb0` |
| V006__orbit_scientific_warnings.sql | `0a8f4b7bf96e40f0114ed6e71fb5ec05b29fd2b108ac2a3762cbfb33afeb544a` |
| V007__catalog_eligibility.sql | `3a63e28395f7d05839f0c5c84090832cf394f2b9f802158b3ec76d8e39f5d980` |
| V008__orbit_apply_ledger.sql | `3c2f86a61b72c757efb9861f740d437be88128506a269ae20698b29e709f5fa6` |

V004–V008 prefixes match the pins recorded in `tests/test_orbit_rules.cpp`
(`ca63e515…`, `8960b82c…`, `0a8f4b7b…`, `3a63e283…`, `3c2f86a6…`) and the
K1007-010 report. The importer enforces this exact mapping via its
migration-validity contract (`src/catalog/catalog_tool.cpp`,
`build_expected_migrations`).

### Addendum (Phase 2, first rebuild run): V005 defect and documented fix

The table above is the point-in-time preflight record. During the first
clean rebuild (Phase 2) the real migration runner **failed at V005** on
MariaDB 11.8.6:

```
ERROR 1901 (HY000): Function or expression 'source_observation_id' cannot be
used in the CHECK clause of `ck_oep_observed`
```

Root cause (isolated by minimal reproducible probes): MariaDB forbids a
CHECK constraint that references a column whose foreign key uses
`ON DELETE SET NULL`. The owner-approved K1007-009 design specified
`fk_oep_obs ... ON DELETE SET NULL` together with the scientific-integrity
CHECKs `ck_oep_observed` / `ck_oep_generated`, which must reference
`source_observation_id`; the two are mutually exclusive on this platform.
`CASCADE` and `RESTRICT` variants were probed and both succeed.

Minimal fix (assignment §1 authorizes "minimal fixes required for that
acceptance"; V005 had never been applied to any database): `fk_oep_obs`
changed `ON DELETE SET NULL` → `ON DELETE RESTRICT`. All CHECK constraints
and the FK are preserved; a referenced NASA observation can no longer be
deleted or silently unbound. No import/apply step deletes
`catalog_observations`, so there is no functional downside. Revised V005
sha256: `0903efc49f57b846da75be6ca48eccc44e1f092bd5f3c4910d4c60a30ee36690`
(original `8960b82c…4cb0` was never applied anywhere). The rebuild script
pin and `rebuild-contract.md` §4 were updated; the K1007-010 evidence keeps
the original checksum as a historical record and is not modified. Full
deviation note: `rebuild-contract.md` §4.

## 3. Catalog importer and pinned snapshot (REQ-011-001)

- Importer: `kepler1007-catalog` (`src/catalog/catalog_tool.cpp`), command
  `import --import` (explicit write authorization). Without `--import` it is
  a read-only dry run. It refuses an already-populated catalog database and
  requires `schema_migrations` to match the repo's V001–V008 files exactly
  (version + name + SHA-256 of file bytes) BEFORE any connection.
- Fault hook: `KEPLER_CATALOG_IMPORT_FAULT_AFTER=N` aborts the import
  transaction after N write statements (deterministic; used for rollback
  evidence).
- Ingest batch identity: `k1007-004-<retrieved_utc>` =
  `k1007-004-20261214T211546Z`.
- Pinned snapshot (cache copy, used by rebuild):
  `build/catalog-cache/pscomppars-k1007-004.csv`
  — sha256 `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`,
  15,296,268 bytes, 6,477 data rows. Matches `preview.hpp` pins
  (`kPinnedSnapshotBytes`, `kPinnedSnapshotSha256`, `kPinnedSelectionTarget=101`).
- Retained protected artifact:
  `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz`
  — sha256 `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3`,
  1,085,150 bytes; sidecar `.sha256` records the uncompressed pin chain
  (`0ce2537e…`, 15,296,268 B). This is the offline recovery path if the
  cache copy is lost — no new NASA download needed.
- Metadata for `orbit-apply --metadata`:
  `assignments/K1007-004/evidence/pscomppars-k1007-004.meta`
  (provides `retrieved_utc` = catalog_version and `sha256`).

## 4. Database identity (REQ-011-001)

- Server: MariaDB `11.8.6-MariaDB-5ubuntu0.1 from Ubuntu` at
  127.0.0.1:3306 (local development instance; no other hosts in scope).
- Account: `kepler1007_app@127.0.0.1` (verified via `CURRENT_USER()`;
  `SHOW GRANTS` avoided per the K1007-003 credential-leak incident note).
- Schema privileges (via `information_schema.SCHEMA_PRIVILEGES` for
  `kepler1007` only): ALTER, ALTER ROUTINE, CREATE, CREATE ROUTINE,
  CREATE TEMPORARY TABLES, CREATE VIEW, DELETE, DELETE HISTORY, DROP, EVENT,
  EXECUTE, INDEX, INSERT, LOCK TABLES, REFERENCES, SELECT, SHOW CREATE
  ROUTINE, SHOW VIEW, TRIGGER, UPDATE. Sufficient to drop/recreate the dev
  database and run migrations; no privileges outside `kepler1007` observed.
- Selected database: `kepler1007` (utf8mb4). The rebuild script guards on
  BOTH database name == `kepler1007` and host == 127.0.0.1 before any
  destructive statement (REQ-011-001 positive identification).

## 5. Current (pre-rebuild) database state — NOT accepted as result

Observed read-only; this is leftover state from K1007-004 era work and is
explicitly NOT relied upon (REQ-011-002 "never claim success from leftover
rows"):

- `schema_migrations`: 3 rows (V001–V003 only); V004–V008 not applied.
- 13 tables; `orbit_solutions`, `orbit_apply_batches`,
  `catalog_eligibility`, `orbit_scientific_warnings`,
  `orbit_element_provenance` do NOT exist yet.
- Catalog data present from the earlier import: 1 `catalog_sources`,
  101 `systems`, 316 `celestial_bodies`, 7,679 `catalog_observations`,
  316 `body_provenance`, 101 `system_catalog_ids`; `orbits` = 0,
  `generation_runs` = 0.

This state will be destroyed (drop/recreate `kepler1007`) by the first
clean rebuild; all resulting counts must come from the rebuild itself.

## 6. SDK and toolchain (REQ-011-001)

- HishaFramework SDK `0.2.1-mariadb`
  (`/home/smithkt/.local/hisha-sdk/0.2.1-mariadb`;
  `PACKAGE_VERSION "0.2.1"`; components Core, DatabaseHost, MariaDB,
  Runtime — the root `CMakeLists.txt` finds exactly these). Supplied via
  `CMAKE_PREFIX_PATH`; never hardcoded in tracked files.
- CMake 4.2.3; GCC 15.2.0 (Ubuntu 15.2.0-16ubuntu1); Ninja 1.13.2.
- Existing binaries (all present in `build/debug` and `build/release`):
  `kepler1007`, `kepler1007-server`, `kepler1007-catalog`,
  `kepler1007-schema-migrate`, `kepler1007-orbit-preview`,
  `kepler1007-orbit-apply`, `kepler1007-db-connect`.

## 7. Test inventory and gating (REQ-011-001)

- Offline CTest suite (always registered): 12 tests including
  `kepler_validation_orbit_rules` (pins the 8 migration checksums and
  ordering semantics), `kepler_validation_persistence`,
  `kepler_validation_generation`, `kepler_orbit_preview_acceptance`,
  `kepler_snapshot_generation_acceptance`, negative tests T2–T4.
- Gated, NEVER run by an unrestricted CTest:
  - `kepler_live_db_acceptance` — only with
    `-DKEPLER_ENABLE_LIVE_DB_TESTS=ON` (label `live-db`).
  - `kepler_schema_live_integration` — only with
    `-DKEPLER_ENABLE_SCHEMA_TESTS=ON` (label `schema-live`); requires the
    owner-authorized dev-DB environment.
- Build trees:
  - `build/debug`, `build/release`: routine trees, both gates OFF.
  - `build/integration` (Release, LIVE ON + SCHEMA ON),
    `build/live-db` (Release, LIVE ON),
    `build/test-db` (Debug, SCHEMA ON) — dedicated gated trees.
  This assignment uses dedicated gated trees for live runs and does not
  corrupt the routine debug/release trees beyond rebuilding from current
  sources.
- K1007-010 baseline: 12/12 offline passed; golden T-26 counts
  213 solutions / 1,704 provenance rows / 22 warnings / 101 = 99 eligible
  + 2 excluded; manifest `ef2c9f63…0d3bf`, batch `bbf4fdda…9e4a`.

## 8. Stale test assertions to fix (REQ-011-007)

`tests/test_schema_live.cpp` still assumes exactly three migration versions:

- line 460: prints "applying V001–V003"
- lines 467–469: `total == 3` ("all three versions accounted for")
- lines 471–476: `history.size() == 3`
- lines 490: per-row version/name/checksum expectations (V001–V003 pinned)
- lines 511–515: re-run `skipped_versions.size() == 3`

Fix must be ADDITIVE (recognize V004–V008, counts 3→8) and must NOT weaken
the V001–V003 assertions (REQ-011-007). Skipped live-DB tests are never
labeled PASS.

## 9. K1007-010 acceptance plan requirements (REQ-011-001)

`assignments/K1007-010/database-acceptance-plan.md` (unexecuted) defines the
live procedure this assignment executes: target identity checks, V001–V008
migration, catalog import, apply-pipeline persistence, negative/constraint
tests, rollback and idempotence evidence, and the `test_schema_live.cpp` P1
follow-up (3→8). Golden identities from the K1007-010 report are reused as
comparison targets, not as assumptions to force.

## 10. Preflight conclusion

All inputs required for a from-scratch rebuild are present and verified:
pinned snapshot (cache + retained artifact + metadata), 8 migration files
with pinned checksums, real toolchain (schema-migrate, catalog import,
orbit-apply), authorized local dev database with sufficient privileges,
built binaries, and gated test trees. Proceed to Phase 1 (rebuild contract,
script, AGENTS.md policy edit).