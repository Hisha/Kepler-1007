# K1007-013 Phase 2 — Real-DB migration and gated apply acceptance

Date: 2026-12-16. Target: existing local `kepler1007` database at
`127.0.0.1:3306` (pre-LIVE disposable-DB policy, AGENTS.md). No new database
created. Credentials sourced from `.local/database.env` and never printed.

Toolchain: CMake 4.2.3, GCC 15.2.0, HishaFramework SDK 0.2.1-mariadb
(`CMAKE_PREFIX_PATH` in build caches only), MariaDB server per
`.local/database.env`. Debug build (`build/debug`).

## 1. V009 migration apply

- `migrations/V009__moon_population.sql` sha256
  `bcf1bda7b87b1a2bf701a158c12166a9d536e98910d4e27634b7bb1ebefe0110`
  (pinned in `tests/rebuild-dev-db.sh`; V001–V008 untouched).
- `./build/debug/src/kepler1007-schema-migrate` → exit 0: applied V9;
  V1–V8 checksum-verified skips. `schema_migrations` max version = 9.
- Migration inventories updated 8 → 9 in `tests/rebuild-dev-db.sh`,
  `tests/test_orbit_rules.cpp`, `tests/test_schema_live.cpp` (additive).

## 2. Verify mode (default, read-only)

`./build/debug/src/kepler1007-moon-apply` (no flags) → exit 0, repeated
with identical output before and after the failed attempts below (baseline
stayed at zero through both rollbacks):

```
generator_key=moon-populate algorithm_version=0.1.0 policy_version=k1007-moons-v1
seed=322947788855 config_identity=bff014d0a1ebd4ddfec80a313e07a268cf63c8692573d9d2f1febf88899039a1
planets=215 outcomes=215
decisions: moons_generated=144 zero_moons=43 skipped=28
  skip no_stable_slot: 24
  skip parent_not_activated: 4
total_moons=617
database baseline: moon bodies=0 entries=0 outcomes=0
batch_hash=a17bfaedfabb123e2e887652eac2bf8da17f8df40273cea2bc2e63a8c58a4a31
verify complete; NO WRITES performed
```

Negative gates (all exercised against the real DB, read-only):

| Case | Exit |
|---|---|
| wrong `--approved-batch` hash | 4 (refusal; no writes) |
| `--apply` without `--approved-batch` | 2 (usage) |
| malformed arguments | 2 (usage) |

Exit-code contract (tool): 0 success, 2 usage, 3 environment/guard,
4 pipeline (batch mismatch, engine error, non-committed status).

## 3. First apply attempt — FAILURE and root cause (uint64 seed bind)

`./build/debug/src/kepler1007-moon-apply --apply --approved-batch a17bfaed…a31`
→ engine error path, exit 4 (tool `kExitPipeline`), full rollback verified:

```
moon provenance insert failed for '11 Com/11 Com b/11 Com-M01':
execute failed: code=12 sqlstate=22003 native=1264 operation=execute
```

Report at failure: `run_id=4, bodies written=1`, then rollback. Post-rollback
DB verified: 0 moon bodies / entries / outcomes / warnings; 0
`moon-populate` rows in `generation_runs`; 211 orbits unchanged.

Root cause: `body_provenance.body_seed` and `moon_population_entries.moon_seed`
are `BIGINT UNSIGNED`. The engine bound `GeneratedMoon::moon_seed` (uint64)
via `static_cast<int64_t>` through `DbParam::Kind::Integer`; seeds ≥ 2^63
wrapped negative and MariaDB rejected them (error 1264, sqlstate 22003).
`11 Com-M01` carries seed `18423063191104165488` (> INT64_MAX).

Fix (design decision D07): `catalog::DbParam` extended with `Kind::UInt64`
+ `make_uint64` (Kind order mirrors the SDK `Parameter` variant: Null,
Integer, UInt64, Double, Text; contract confirmed in the installed SDK
recipe `recipes/database/prepared-statements-and-crud.md`); text binding
rejected for precision; `DbValue` (read side) intentionally unchanged — it
fails closed above INT64_MAX and nothing SELECTs `moon_seed`. All three
engine seed-bind sites (entry lookup, provenance insert, entry insert) now
bind `make_uint64(moon.moon_seed)`. Run-seed binds stay `int64` (pinned seed
`0x4B31303037` = 322947788855 is small). Permanent regression test
`test_uint64_seed_binds` (`tests/test_moon_apply.cpp`): the deterministic
fixture generates 11 moons, 7 above INT64_MAX; the test asserts every
seed-bearing statement binds `Kind::UInt64` with exact values equal to the
generated multiset, and that stored seed cells round-trip unsigned exactly.

## 4. Second apply attempt — FAILURE and root cause (designation collision)

Re-run after the seed fix → engine conflict refusal, exit 4, full rollback
verified (baseline zero again):

```
apply status: conflict
run_id=5, bodies written=25 orbits=25 provenance=25
entries written=25 outcomes written=5 warnings written=76
conflict: moon body '14 Her/HD 145675 c/14 Her-M01' already exists in
system 5 without a moon_population_entries row for run 5; refusing to
overwrite; owner review required
```

Root cause: policy §6 defines `local_designation = "<system>-M<k>"` with k
**contiguous over a system's surviving moons**, UNIQUE within system under
the existing `uq_bodies_system_designation` constraint. The generator numbered
k **per planet** (`designation_number = k + 1` per outcome), so a system's
second moon-bearing planet restarted at M01 and collided with the first
planet's moons — a hard schema-constraint violation. This was a defect
against the policy of record, not a database problem.

Fix: per-system contiguous numbering in `src/moons/moon_plan.cpp` — a
`std::map<std::string, std::size_t>` counter keyed by system designation
(never iterated → deterministic), incremented across all of a system's
planets in the generator's sorted processing order. `designation_number`
does **not** enter the canonical text (identity is `ladder_index` +
`moon_seed`), so `canonical_hash` and the approved `batch_hash` are
unchanged — re-verified: fresh preview dumps byte-identical to each other,
batch hash identical, only the two designation columns changed (197 rows),
all other columns byte-identical, designations unique per system.
Consumers updated: `moon_preview_tool.cpp` per-system continuity check,
`tests/test_moons.cpp` representative fixture check. Permanent regression
test `test_multi_planet_designations`: two Jupiter-like planets in one
system (probe-verified 11 + 5 = 16 moons) must commit with designations
M01–M16 contiguous per system, and idempotent reapply.

## 5. Third apply attempt — COMMIT

`./build/debug/src/kepler1007-moon-apply --apply --approved-batch a17bfaed…a31`
→ exit 0:

```
apply status: committed
run_id=6
bodies written=617 orbits=617 provenance=617
entries written=617 outcomes written=215 warnings written=1959
idempotent skips: moons=0 outcomes=0
batch committed to 'kepler1007'
```

## 6. Idempotent reapply

Same command re-run → exit 0, zero new rows:

```
apply status: committed
run_id=6
bodies written=0 orbits=0 provenance=0
entries written=0 outcomes written=0 warnings written=0
idempotent skips: moons=617 outcomes=215
```

## 7. Post-apply database verification (read-only queries)

Counts (all exact matches to Phase 1 approved batch):

| Quantity | Value |
|---|---|
| total orbits | 828 = 211 planet + 617 moon |
| planet orbits (K1007-012 baseline) | 211 — unchanged |
| moon bodies / entries / outcomes | 617 / 617 / 215 |
| moon warnings | 1959 |
| `generation_runs` rows for `moon-populate` | 1 (run_id=6) |
| celestial bodies total | 933 = 316 pre-existing + 617 |
| every moon body has an orbit | 617/617 |
| every moon orbit's parent is a planet | 617/617 (0 violations) |
| orphan moon bodies / entries | 0 / 0 |
| `schema_migrations` max version | 9 |

Run row: `run_id=6, generator_key=moon-populate, generator_version=0.1.0,
seed=322947788855, status=completed`, parameters JSON carries
`config_identity=bff014d0a1ebd4ddfec80a313e07a268cf63c8692573d9d2f1febf88899039a1`,
`policy_version=k1007-moons-v1`, `algorithm_version=0.1.0`.

Outcome decisions: `moons_generated=144, zero_moons=43, skipped=28` — exact
match to the Phase 1 approved batch.

Warning severity distribution (D05 mapping verified in the database):

| code | severity | count |
|---|---|---|
| density_assumed | info | 617 |
| inclination_plane_assumed | info | 617 |
| synthetic_phase | info | 617 |
| parent_radius_assumed | warn | 73 |
| large_satellite_exception | warn | 35 |

Unsigned seed round-trip (the D07 defect case):

- `MAX(body_seed) = MAX(moon_seed) = 18423063191104165488` — stored exactly.
- **306** of 617 seeds exceed INT64_MAX; all stored correctly.

Full identity cross-check: DB `(system, local_designation, moon_seed,
canonical_hash)` for all 617 entries compared against the approved Phase 1
preview dump (columns 1, 4, 5, 21), both sorted: **617/617 exact match**
(`FULL_617_IDENTITY_MATCH`). The committed database content is derived from
exactly the canonical texts that produced the approved batch hash.

Per-system moon counts match the preview dump top entries (HD 191939: 21,
47 UMa: 21, 2MASS J19383260+4603591: 20, HD 181433: 19, BD+20 2457: 14).

Epoch note: all 617 moon orbits carry `epoch_game_us=0`, which is the
inherited parent-planet epoch — all 211 planet orbits in the database carry
epoch 0 (the state recorded by K1007-012 activation). Policy gate rejects
only *negative* epochs; the preview tool asserts epoch inheritance
(`moon_preview_tool.cpp`), and the generator inherits verbatim
(`moon_plan.cpp`: `moon.epoch_game_us = in.epoch_game_us`). Consistent;
not a defect of this assignment.

## 8. Permanent test status

- `kepler_validation_moon_apply`: PASS **1826 checks** (exit 0), including
  the two new regression sections (uint64 seed binds; multi-planet
  per-system designations).
- Full Debug CTest: **17/17 PASS** (`ctest --test-dir build/debug`,
  600 s wrapper timeout; longest test 40.16 s).
- Fresh preview regeneration after the numbering fix: two runs
  byte-identical (moons/outcomes/summary), batch hash unchanged.

## 9. Scope audit

- Only the existing `kepler1007` database touched. No new database.
- V001–V008 migrations and protected NASA snapshots untouched.
- No NASA source-table writes; the apply write surface is
  `celestial_bodies`/`orbits`/`body_provenance` inserts, the three moon
  tables, and `generation_runs` — INSERT/SELECT-only, audited by the
  permanent statement-audit test.
- Nothing staged or committed; all work uncommitted by owner policy.