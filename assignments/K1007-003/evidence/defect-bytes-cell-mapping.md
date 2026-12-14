# K1007-003 — Defect record: binary-collated text cells returned as `Bytes`

Date: 2026-12-14. Discovered during: dev-database migration apply / idempotent
re-run (register R05/R06; acceptance P2/P11). Status: **FIXED and VERIFIED**.

## 1. Symptom

After the successful first application of V001–V003 (history rows verified
correct in the table via the SQL client), the idempotent re-run of
`kepler1007-schema-migrate` failed with exit 1:

```
kepler1007-schema-migrate: CHECKSUM MISMATCH — migration V1 () checksum
mismatch: history , file 1fd74db2dac48eac...; the migration file was edited
after it was applied; refusing to proceed (fail closed)
```

The error shape was self-contradictory: the migration name printed as empty
(`V1 ()`) and the history checksum as empty (`history , file ...`), while the
database rows were verifiably correct (names `foundation`,
`bodies_and_orbits_core`, `provenance_and_clock`; full 64-hex checksums equal
to the file SHA-256 values).

## 2. Root cause (empirically established)

A read-only diagnostic probe (built against the installed SDK, printing only
variant indices/metadata — no values, no credentials) connected with the same
environment and configuration path as the tool and inspected the result cells:

```
== SELECT DATABASE()
columns: [DATABASE() type=Text nullable=1]
row 0: [cell 0 variant=string index=4 len=10]

== SELECT version, name, checksum_hex FROM schema_migrations ORDER BY version
columns: [version type=UnsignedInteger] [name type=Binary] [checksum_hex type=Binary]
row 0: [cell 0 variant=uint64] [cell 1 variant=Bytes index=5 len=10]
       [cell 2 variant=Bytes index=5 len=64]
row_count=3
```

Findings:

1. The HishaFramework MariaDB provider classifies result cells by the column
   collation reported by the server. The approved schema declares identifier
   columns `CHARACTER SET ascii COLLATE ascii_bin` (all 14 such columns across
   V001–V003, including `schema_migrations.name`, `checksum_hex`, `tool_id`,
   `celestial_bodies.type_key`, `catalog_sources.source_key`,
   `game_constants.constant_key`, …). The provider reports these as
   `ColumnType::Binary` and returns **`Bytes`** cells (`Cell` variant index 5).
2. Ordinary text columns and expressions (e.g. `DATABASE()`) are reported as
   `Text` and returned as **`std::string`** (index 4).
3. The readers used `std::get_if<std::string>` and **silently skipped** any
   other variant: `schema_migrate_tool.cpp` `load_history` left `row.name` /
   `row.checksum_hex` empty (no error branch), which the runner then compared
   against the correct file checksums and reported as a checksum mismatch.
   The data was present all along (Bytes lengths 10/22/64 match
   `foundation`/`bodies_and_orbits_core`/`provenance_and_clock`/64-hex).

The migration files themselves were never edited (checksums match; editing an
applied migration is forbidden by design), so the correction belongs entirely
in the application read paths. The migrations were already applied with their
approved content and locked checksums; no schema change was needed or made.

Scope check: the same silent-skip pattern existed in
`src/db/universe_store.cpp` `cell_string` (reads `type_key`, an `ascii_bin`
column — would have silently produced empty type keys in the live suite) and
in `tests/test_schema_live.cpp` (row capture + `cell_string` assertions on
`ascii_bin` columns, plus its own `LiveMigrationConnection::load_history`).
`src/db_connect.cpp` `read_text_cell` reads only `DATABASE()` and
`Ssl_cipher` (Text cells; T6-proven) and is fail-closed (errors on unexpected
types) — untouched. `schema_migrate_tool.cpp` `connected_database_name` reads
only `DATABASE()` (Text) and is fail-closed — untouched.

## 3. Fix

New shared header `src/db/db_cell.hpp`:

- `kepler::db::cell_to_text(const Cell&, std::string&)` — extracts text from
  `std::string` (Text columns) and `Bytes` (binary-collated text columns);
  rejects `Null`/numeric/other variants so callers fail closed.
- `kepler::db::normalize_binary_text_cell(Cell&)` — in-place Bytes→std::string
  normalization for single-ingestion-point row capture.

Applied at:

1. `src/db/schema_migrate_tool.cpp` `load_history` — name/checksum via
   `cell_to_text`, with explicit fail-closed errors on unexpected cell types
   (the silent skip is gone).
2. `src/db/universe_store.cpp` `cell_string` — via `cell_to_text` (existing
   contract preserved; coverage extended to Bytes).
3. `tests/test_schema_live.cpp` `query()` — normalizes every captured cell, so
   all downstream helpers (and the harness's own migration-history loader)
   see plain text. The schema contains no true binary columns (verified:
   zero BLOB/BINARY/VARBINARY/JSON declarations), so the conversion is
   lossless for every cell the schema can produce.

Build wiring: `kepler_validation_orbit_rules` now links
`HishaFramework::DatabaseHost` for the result-cell value types used by the new
deterministic checks (type/header-only use; no connection is created — the
test remains database-free and network-free, same pattern as T4).

## 4. Regression guard

`tests/test_orbit_rules.cpp` gained `test_cell_to_text()` (12 checks):
std::string passthrough; Bytes conversion (plain text and the exact incident
shape — a 64-hex-digit checksum); empty Bytes; rejection of Null/int64/uint64/
double with the output left untouched (fail-closed contract); in-place
normalization of Bytes→string with string/Null/int64 passthrough.

## 5. Verification (after fix)

| Check | Result |
|---|---|
| `build/test-db` full rebuild | exit 0, no warnings/errors |
| `kepler_validation_orbit_rules` | **127 checks, 0 failures** (was 115; +12 new), exit 0 |
| Idempotent re-run of `kepler1007-schema-migrate migrations` | exit 0: `skipped (already applied, checksum verified) V1/V2/V3` |
| Post-run database state | unchanged: 13 tables, 3 history rows, seeds 12/5, 10 data tables 0, fixture residue 0 |

No assertion was weakened; the deterministic suite grew. The live suite
(P2/P11 idempotent re-run, all history/checksum assertions) re-exercises the
fixed path against the real provider as part of the full run.

## 6. Diagnostic artifacts

The probe source was kept outside the repository (`/tmp/opencode/probe_cell.cpp`,
Git-ignored scratch area per workspace rules); it is a read-only diagnostic and
is not part of the deliverable. It printed no credential material and no cell
values (variant indices, column metadata, and string lengths only).