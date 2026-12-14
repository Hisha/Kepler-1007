# K1007-003 — Dev-database migration apply and post-apply verification

Date: 2026-12-14. Register rows: R05, R06.
Environment: `.local/database.env` sourced into the environment only; credential
values are never displayed, logged, or recorded here. All queries via TLS with
server-certificate verification (`--ssl-verify-server-cert`, CA from
`KEPLER_DB_CA_FILE`). Pre-flight (identity/TLS/privileges/empty state) is
recorded in `devdb-preflight.md` and was re-confirmed green immediately before
the apply.

## 1. Authoritative first application (R05)

Vehicle: `build/test-db/src/kepler1007-schema-migrate` (rebuilt fresh from
current sources before the run). Reads `KEPLER_DB_*` only; verifies
`SELECT DATABASE()` equals the configured name before any DDL; applies via the
versioned runner (SHA-256 checksums, fail-closed, no destructive SQL).

Command:

```bash
set -a; . .local/database.env; set +a
timeout --kill-after=5s 120s ./build/test-db/src/kepler1007-schema-migrate migrations
```

Actual output (exit 0):

```
kepler1007-schema-migrate: migrations applied to 'kepler1007'
applied V1
applied V2
applied V3
```

## 2. Post-apply verification (R06)

### 2.1 Migration history and checksums

`schema_migrations` columns: `version, name, checksum_hex, applied_at, tool_id`.

| version | name | checksum_hex (history) | file SHA-256 (first 16) | match |
|---|---|---|---|---|
| 1 | foundation | `1fd74db2dac48eac7bf61143e37dcf2d2b73b1af54321c907848416ef4b2af2f` | `1fd74db2dac48eac` | YES |
| 2 | bodies_and_orbits_core | `94994b67d6670ff2e9a03a243d1af26dc92fed26c9bf4a1a854c204da062da62` | `94994b67d6670ff2` | YES |
| 3 | provenance_and_clock | `3994a8174924740913a9e069424f412cd6fdc4cf3b02e7c8c5b09ec29aa1340d` | `3994a81749247409` | YES |

`applied_by`/`tool_id` = `kepler1007-schema-migrate` for all three rows.
File checksums computed with `sha256sum migrations/V00*.sql`; full 64-hex
values match the stored rows exactly (prefixes above for readability).

### 2.2 Tables, seeds, data-table counts, constraints

| Check | Expected | Actual | Verdict |
|---|---|---|---|
| Table count in `kepler1007` | 13 | 13 | PASS |
| Tables | 13 approved names | asteroid_field_properties, body_provenance, body_types, catalog_observations, catalog_sources, celestial_bodies, game_constants, generation_runs, orbits, schema_migrations, simulation_clock, systems, system_catalog_ids | PASS |
| Seeds | 12 `game_constants`, 5 `body_types` | 12 / 5 | PASS |
| Data tables (10) | 0 rows each | systems=0, celestial_bodies=0, orbits=0, catalog_observations=0, body_provenance=0, generation_runs=0, catalog_sources=0, system_catalog_ids=0, asteroid_field_properties=0, simulation_clock=0 | PASS |
| Foreign keys | 14 (5 in V002 + 9 in V003) | `information_schema.TABLE_CONSTRAINTS` FOREIGN KEY count = 14 | PASS |
| CHECK constraints | 37 named in migrations | `information_schema.CHECK_CONSTRAINTS` distinct count = 37 | PASS |
| Unique indexes | 21 = 13 PRIMARY KEYs + 8 UNIQUE declarations | `information_schema.STATISTICS` NON_UNIQUE=0 distinct (table,index) = 21 | PASS |

### 2.3 Fixture residue at this point

All `K1007-TEST-*` fixture keys and the `K1007-TEST-BATCH` ingest batch: 0
rows (no fixtures have been inserted yet; the live suite has not run).

## 3. Idempotent re-run (P2/P11 repeatability, R05/R10)

Command: same as §1, re-run after the schema was applied.

**First attempt (before the defect fix below) FAILED** with a bogus
"CHECKSUM MISMATCH — history (empty)" error. Root cause and fix are recorded
in `defect-bytes-cell-mapping.md`. After the fix, the same command produced
(exit 0):

```
kepler1007-schema-migrate: migrations applied to 'kepler1007'
skipped (already applied, checksum verified) V1
skipped (already applied, checksum verified) V2
skipped (already applied, checksum verified) V3
```

This proves: history reads back correctly, checksums verify against the files,
and a re-run is a non-destructive no-op (nothing re-applied, nothing dropped).

## 4. Final state snapshot (after all of the above)

```
tables=13
history=3
game_constants=12
body_types=5
fixture_residue=0
```

## 5. Notes

- The apply executed exactly the approved V001–V003 statements plus the
  runner's `schema_migrations` bootstrap and three history inserts. No other
  DDL/DML was issued. No automatic drop/recreate recovery was attempted or
  needed.
- The app account performed the DDL with its existing privileges; no
  privilege, account, or server-configuration changes were made.
- One defect was found and fixed during this step (cell-type mapping); see
  `defect-bytes-cell-mapping.md`. No assertion was weakened; the fix is
  covered by new deterministic checks (127 total, 0 failures).