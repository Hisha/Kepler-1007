# K1007-006 Phase 0 — Preflight evidence

Executed 2026-12-14/15 on the development machine. All commands run from the
repository root `/home/smithkt/git/Kepler-1007`.

## R-006-00a — Git baseline

```
$ git status --porcelain
?? assignments/K1007-006/
$ git log --oneline -1
616b770 K1007-005: Implement dedicated server and simulation foundation
$ git branch --show-current
master
```

Result: working tree clean at HEAD `616b770` (K1007-005) on `master`; the
only untracked path is this assignment's own directory. K1007-005 is
committed. PASS — no stop condition.

## R-006-00b — Installed SDK

- Location: `~/.local/hisha-sdk/0.2.1-mariadb` (version 0.2.1,
  MariaDB-enabled variant), consumed via externally supplied
  `CMAKE_PREFIX_PATH` (never hardcoded in tracked files).
- Components needed by a future generator tool: `Database`, `DatabaseHost`,
  `MariaDB` (same closure as `kepler1007-db-connect` /
  `kepler1007-schema-migrate` in `src/CMakeLists.txt`).
- Transaction contract re-verified in the public header
  `include/hisha/database/Database.hpp` and the installed recipe
  `share/doc/HishaFramework/recipes/database/transactions-and-failure-handling.md`:
  single-level transactions; `CommitOutcome::Unknown` ⇒ the outcome is not
  retryable automatically (the recipe directs inspect-then-decide). This
  shapes the generator's atomicity design (`architecture-proposal.md` §6).
- Result: no SDK changes required; no new dependencies. PASS.

## R-006-00c — Live database state (read-only)

Credentials sourced from `.local/database.env` into the environment only;
no values printed or recorded. Connection pattern: `mariadb` CLI with
`--ssl-ca` + `--ssl-verify-server-cert`, all queries wrapped in
`timeout --kill-after=5s 60s`.

```
SELECT VERSION();                 -> 11.8.6-MariaDB
SELECT version, name FROM schema_migrations ORDER BY version;
  1 foundation / 2 bodies_and_orbits_core / 3 provenance_and_clock
SHOW CREATE TABLE orbits;         -> matches migrations/V003__provenance_and_clock.sql exactly
```

Counts (all verified this assignment):

| table | count | notes |
|---|---|---|
| systems | 101 | all `membership_status='candidate'`; positions NULL/'unknown' |
| system_catalog_ids | 101 | |
| celestial_bodies | 316 | 101 stars + 215 planets; 0 moons/belts/barycenters |
| catalog_sources | 1 | pinned pscomppars snapshot |
| catalog_observations | 7679 | 6867 reported / 812 not_reported; 56 property keys |
| body_provenance | 316 | all `origin='catalog'` |
| orbits | 0 | D-ORBITS (K1007-004) |
| generation_runs | 0 | |
| asteroid_field_properties | 0 | |
| simulation_clock | 0 | |
| game_constants | 12 | incl. `moon_mass_kg = 7.342e22` |
| body_types | 5 | star, planet, moon, barycenter, asteroid_field — **no `asteroid`** |
| schema_migrations | 3 | |

Kepler-1007 identity: system_id 295, star body_id 988, planet body_id 989.

Body attribute quality distribution (verified):

| type_key | mass_quality | temperature_quality | n | has_mass | has_temp |
|---|---|---|---|---|---|
| planet | measured | unknown | 215 | 215 | 0 |
| star | measured | measured | 98 | 98 | 98 |
| star | measured | unknown | 1 | 1 | 0 |
| star | unknown | measured | 1 | 0 | 1 |
| star | unknown | unknown | 1 | 0 | 0 |

(`pl_bmasse` is M·sin i — stored as reported; caveat documented in
K1007-004 catalog-mapping §5.4. `pl_eqt` stays observation-only per
K1007-004 §6.3 — no planet has `temperature_k`.)

Observation property inventory (56 keys, `GROUP BY property_key`): the
orbital keys among the selected 215 planets are pl_orbper 197 reported,
pl_orbsmax 198, pl_orbeccen 178, pl_orbtper 77, pl_orbincl 117, pl_bmasse
215, pl_rade 188, pl_eqt 200; every key has a matching `*_reflink` and (where
applicable) `*_err2` observation rows. Stellar keys among 101 hosts: st_teff
99, st_mass 99, st_rad 96, st_lum 96, st_met 82, st_spectype 81. Full
per-host detail in `evidence/phase-1-gap-statistics.txt`.

Access note: app user `kepler1007_app` has DML only (no DDL); server binary
has no binlog configured. No write activity occurred in this assignment.
PASS — state matches K1007-004/005 documentation exactly.

## R-006-00d — Pinned snapshot artifact

- Committed artifact: `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz`
  — 1,085,150 bytes, sha256
  `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3`
  (matches K1007-004 `installation-artifacts.md`).
- Uncompressed analysis input: `build/catalog-cache/pscomppars-k1007-004.csv`
  (Git-ignored cache) — 15,296,268 bytes, sha256
  `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`
  (re-verified this assignment; matches the sidecar identity).
- 6,477 planet rows / 4,868 distinct hostnames; 73 columns.
- **Column inventory (critical for REQ-006-002):** orbital columns present:
  `pl_orbper`, `pl_orbsmax`, `pl_orbeccen`, `pl_orbtper` (BJD),
  `pl_orbincl`, plus `pl_bmasse` (M·sin i), `pl_rade`, `pl_eqt`,
  `pl_controv_flag`. **Absent entirely: longitude of ascending node,
  argument of periapsis, mean anomaly, and any orbital epoch column.** No
  NASA network access was used; all analysis reads the pinned artifact only.
PASS.

## R-006-00e — Baseline build/test state

```
$ timeout --kill-after=5s 120s ctest --test-dir build/debug    -> 100% tests passed, 0 failed out of 8
$ timeout --kill-after=5s 120s ctest --test-dir build/release  -> 100% tests passed, 0 failed out of 8
```

Toolchain: g++ 15.2.0, CMake 4.2.3, MariaDB server 11.8.6, Connector/C
3.4.11. PASS — baseline green before any design work.

## R-006-00f — Repository context read

- `src/db/orbit_rules.hpp` (R1–R6; `Limits{max_planets=12, max_moons=20,
  max_asteroid_fields=15}` — per-system counts; R1 matrix has no `asteroid`
  row), `src/db/universe_store.hpp` (transactional `apply`; no
  provenance/generation-run/field-property write APIs; `BodyChange` lacks
  luminosity/temperature/spectral_class), `src/server/universe_loader.*`
  (stars + planets only; orbits not loaded), `src/catalog/normalize.hpp` and
  `src/catalog/importer.cpp` (quality policy, unit conversions, st_lum is
  log₁₀(L/L☉)).
- Assignments: K1007-003 `phase-a-proposal.md` (§5.7 orbits NOT NULL design,
  §5.10 run immutability/idempotency, §6.4 mu derivations, §6.6 locking,
  §13 acceptance cases, §16 D1–D14); K1007-004
  `catalog-mapping-and-selection.md` (§5.6 observation keys, §6.1 D-ORBITS,
  §6.2 multi-star, §6.3 modeled quantities, §6.4 limitations); K1007-005
  `architecture.md`, `final-report.md`, preflight (format template).
PASS — context complete; no missing-context stop condition.

## Conclusion

All preflight checks PASS. The repository is at a clean committed baseline,
the live DB matches documentation, the pinned snapshot is verifiable, and the
required context is present. Proceed to design phases. No implementation,
migration, or write activity was performed or is authorized by this
assignment.
