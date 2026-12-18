# K1007-012 — Phase 0 preflight evidence (REQ-012-001)

Date: 2026-12-16. Repository: `~/git/Kepler-1007`. No files outside
`assignments/K1007-012/` were modified during preflight. All pre-existing
tracked/untracked work preserved.

## 1. Git state

- Branch `master`, HEAD `616b7709fda144c2c52ceeb2c93fca7deebf8fd2`.
- Pre-existing modified (preserved, untouched): `AGENTS.md`,
  `src/CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/test_orbit_rules.cpp`,
  `tests/test_schema_live.cpp`.
- Pre-existing untracked (preserved, untouched): `assignments/K1007-006/` …
  `assignments/K1007-012/`, `migrations/V004`–`V008`, `src/generation/`,
  `src/persistence/`, `src/preview/`, `tests/` (rebuild-dev-db.sh,
  live-db-*.sh, test_generation.cpp, test_orbit_preview.cpp,
  test_persistence.cpp, test_snapshot_generation.cpp,
  orbit_preview_acceptance.cmake, snapshot_generation_acceptance.cmake).
- Nothing staged; no commits made (assignment forbids).

## 2. Toolchain and SDK

| Component | Version / path |
|---|---|
| CMake | 4.2.3 |
| GCC | 15.2.0 (Ubuntu 15.2.0-16ubuntu1) |
| Ninja | 1.13.2 |
| MariaDB client | 11.8.6 (client 15.2, debian) |
| MariaDB server | 11.8.6-MariaDB-5ubuntu0.1 (Ubuntu) |
| HishaFramework SDK | 0.2.1-mariadb at `~/.local/hisha-sdk/0.2.1-mariadb` (from build caches; `HishaFramework_DIR=<sdk>/lib/cmake/HishaFramework`) |
| Build dirs | `build/debug`, `build/release` (plus `build/test-db`, `build/live-db`, `build/integration` gated dirs from K1007-010/011) |

## 3. Migration pins (V001–V008) — file bytes == DB == rebuild contract

All eight `sha256sum migrations/*.sql` values equal the K1007-011
`rebuild-contract.md` §4 pins **and** the live DB `schema_migrations.checksum_hex`:

| V | file | sha256 | applied (DB) |
|---|---|---|---|
| 1 | V001__foundation.sql | `1fd74db2dac48eac7bf61143e37dcf2d2b73b1af54321c907848416ef4b2af2f` | 2026-12-16 14:32:07.621026 |
| 2 | V002__bodies_and_orbits_core.sql | `94994b67d6670ff2e9a03a243d1af26dc92fed26c9bf4a1a854c204da062da62` | 2026-12-16 14:32:08.344200 |
| 3 | V003__provenance_and_clock.sql | `3994a8174924740913a9e069424f412cd6fdc4cf3b02e7c8c5b09ec29aa1340d` | 2026-12-16 14:32:08.994219 |
| 4 | V004__orbit_solutions.sql | `ca63e51526ac3f80fdfab457babe2575d44328b7e8766346db9d333d2919caed` | 2026-12-16 14:32:09.262467 |
| 5 | V005__orbit_element_provenance.sql | `0903efc49f57b846da75be6ca48eccc44e1f092bd5f3c4910d4c60a30ee36690` | 2026-12-16 14:32:09.427307 |
| 6 | V006__orbit_scientific_warnings.sql | `0a8f4b7bf96e40f0114ed6e71fb5ec05b29fd2b108ac2a3762cbfb33afeb544a` | 2026-12-16 14:32:09.579119 |
| 7 | V007__catalog_eligibility.sql | `3a63e28395f7d05839f0c5c84090832cf394f2b9f802158b3ec76d8e39f5d980` | 2026-12-16 14:32:09.743978 |
| 8 | V008__orbit_apply_ledger.sql | `3c2f86a61b72c757efb9861f740d437be88128506a269ae20698b29e709f5fa6` | 2026-12-16 14:32:10.085806 |

Applied by tool `kepler1007-schema-migrate`. Checksums must remain untouched
(REQ-012-004); activation is expected to need **no** new migration (D-012-03).

## 4. NASA snapshot pins (unchanged, read-only)

| Artifact | sha256 | Status |
|---|---|---|
| `build/catalog-cache/pscomppars-k1007-004.csv` (expanded, 15,296,268 B, 6,477 data rows) | `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c` | matches pin |
| `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz` (1,085,150 B) | `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3` | matches pin |
| `build/catalog-cache/pscomppars-k1007-004.meta` | retrieved_utc=20261214T211546Z, endpoint/url/query recorded | present |

Generation identity (K1007-011 contract): seed 20261215, generation_run
`universe-populate` 0.1.0, batch_hash `bbf4fdda…`, manifest_hash `ef2c9f63…`.

## 5. Live DB baseline (local `kepler1007`, pre-LIVE, disposable/rebuildable)

Golden counts (match K1007-011 rebuild contract):

| Table | Rows |
|---|---|
| orbit_solutions | 213 (all `lifecycle_status='draft'`, `system_id=NULL`, `selected_rung='P1_derived'`) |
| orbits | **0** |
| celestial_bodies | 316 (215 planets + 101 stars) |
| systems | 101 (exactly one star body per system; verified) |
| catalog_observations | 7679 (NASA originals, immutable) |
| orbit_apply_entries | 2040 (K1007-010 apply ledger history) |
| orbit_scientific_warnings | 22 (21×W-01 + 1×W-06) |
| orbit_element_provenance | 1704 (8 rows × 213) |
| schema_migrations | 8 (V001–V008, §3) |

Draft element state: zero NULLs and zero out-of-range values across all 213
drafts for (a, e, i, Ω, ω, M0, epoch, μ) against the ck_orbit_*/ck_sol_*
domains. `epoch_game_us = 0` for all (E0=2450000 BJD convention, R-CMP-EP1).
`mu_source`: 180×`derived_from_relative_orbit` (MU1: 4π²a³/P²), 33×
`derived_from_parent_mass` (MU2: G(M★+M_pl) from reported M·sin i). No
`catalog_gm`/`generated`/`estimated` μ. `dominant_observation_id` NULL for all.
`solution_key` format: `pscomppars:k1007-004:<subject_key>` (unique per run).

## 6. Activation target schema (`orbits`, V003)

Required per row: `body_id` (UNIQUE `uq_orbits_body` — one orbit per body),
`parent_body_id` (NOT NULL, FK → celestial_bodies), the 8 elements (NOT NULL),
`mu_source`, `orbit_provenance` ENUM(`catalog_derived`,`generated`,`adjusted`,
`manual`), optional `derived_from_observation_id`. CHECKs mirror ck_sol_*
domains + `ck_orbit_no_self`. Mapping for activation (to be fixed in
`activation-contract.md`): `body_id` = the subject planet's body;
`parent_body_id` = the system's single star body; `orbit_provenance` =
`catalog_derived` for P0/P1 catalog-derived drafts. `orbit_solutions` already
carries the lifecycle transition fields (`reviewed/approved/applied`,
`applied_body_id`) — no schema change foreseen (D-012-03).

## 7. Body/parent binding facts (REQ-012-005 input)

- All 213 `subject_key`s match exactly one planet `local_designation`
  (`type_key='planet'`); binding unambiguous for every draft.
- Every one of the 99 candidate systems contains **exactly one star body**
  (the multi-star appearance in raw queries was a join artifact; the DB models
  each catalog host component as its own `systems` row). Parent binding = that
  star; μ MU2 mass observations bind to it via
  `catalog_observations.subject_body_id` (e.g. obs 298: 16 Cyg B → body 12).
- Two planets have **no draft** and are not candidates — the two eligibility
  exclusions of policy C §6.3 (`st_mass` not_reported ⇒ `host_mass_unavailable`,
  R-ELIG-02, no substitution): body 40 `2MASS J11011926-7732383 b` (system
  `2MASS J11011926-7732383`) and body 46 `KOINTREAU-4 b` (system internal
  designation `2MASS J16262785-2625152`). 215 planets = 213 drafts + 2 excluded.
- **Circumbinary subjects**: `BEBOP-4 AB b` (system 68, W-01 binary_host) and
  `2MASS J01033563-5515561 AB b` (system 12, coherent) carry an "AB" pair
  designation — the planet orbits a binary pair — but each DB system holds only
  one star body ("…A"). The second component is not represented; `orbits`
  supports a single `parent_body_id` only. Binding these to star A alone would
  silently misrepresent the host; inventing a barycenter body is forbidden.
  → classified `review_required` with `BIND-CIRCUMBINARY-INCOMPLETE` (policy §6).
- 19 candidate subjects live in systems with catalog `sy_snum ≥ 2` (informational
  multi-star host context; not a blocker by itself — the single bound star is
  the μ host, e.g. 16 Cyg B, 55 Cnc B, BD-14 3065 A).

## 8. μ audit cross-tab (K1007-008 artifact, pinned input)

`assignments/K1007-008/evidence/mu-classification.json`: the DB's 21 W-01
subjects are exactly the 21 audit-flagged planets. Audit classes:

| Class | n | Subjects |
|---|---|---|
| consistent_within_uncertainty | 8 | mismatch within reported uncertainties (fixed 0.1 tolerance artifact) |
| explainable_catalog_mismatch_mixed_sources | 7 | incl. **Kepler-1007 b** (a from Q1_Q17_DR25_KOI_TABLE, P/M★ from MORTON_ET_AL__2016; rel_diff 0.2482352921056694) |
| explainable_catalog_mismatch_binary_host | 3 | BD-14 3065 b (sy_snum=3), BEBOP-3 b, BEBOP-4 AB b (sy_snum=2, circumbinary) |
| unresolved | 3 | **BD-10 3166 b** (3.2σ, σ(a)=0 + W-05), **Kepler-32 b** (2.1σ), **Kepler-32 c** (13.8σ, largest tension) |

DB coherence mapping (`persistence.hpp:159-160`): 191 `coherent` + 21
`mixed_source` (the W-01 set) + 1 `incomplete` (BD+15 2375 b, W-06: σ(Tperi)
=700 d > 0.5·P, value preserved). All rungs P1_derived.

## 9. Provenance and frame distribution (all 213 drafts, 8 rows each)

| Element | observed | derived | generated | frames |
|---|---|---|---|---|
| semi_major_axis_m | 196 | 17 | 0 | n/a |
| eccentricity | 178 | 0 | 35 (R-CMP-E1 circular, canonical ω=0) | n/a |
| inclination_deg | 117 | 0 | 96 (R-CMP-I1 seeded near_coplanar draw) | 117 `sky` + 96 `system_plane` — sky-vs-system-plane preserved per element (ck_oep_sky_i enforced) |
| lon_asc_node_deg | 0 | 0 | 213 | unspecified-completion |
| arg_periapsis_deg | 0 | 0 | 213 | unspecified-completion |
| mean_anomaly_at_epoch_deg | 0 | 77 (R-CMP-M0-1 from reported Tperi) | 136 (R-CMP-M0-2 generated) | n/a |
| epoch_game_us | 0 | 213 (R-CMP-EP1) | 0 | n/a |
| mu_m3_s2 | 0 | 213 (MU1/MU2) | 0 | n/a |

Phase rule honored: period alone never determines absolute phase; every M0
traceably derives from a reported Tperi or is an explicitly generated fallback
recorded in provenance. No element→state-vector conversion exists in `src/`
yet (required for REQ-012-006; 3-1-3 right-handed convention per
K1007-008 `reference-frame-and-epoch.md` §3).

## 10. API/tooling inventory (actual sources)

- `src/persistence/apply_engine.{hpp,cpp}` + `apply_tool.cpp`: the gated-apply
  pattern to mirror for activation — authorization gate (explicit operator flag
  + owner-approved batch identity) before any connection use, statement
  whitelist, ledger writes. Exit codes: 0 success, 2 usage, 3 input/pin
  violation, 4 pipeline hard failure, 6 apply refused/conflict/failed.
- `src/server/` (server_main, server_application, server_config,
  sdk_query_source, db_startup, universe_loader) + `src/sim/fixed_step_runtime`:
  dedicated-server read path (DatabaseModule/MariaDB, KEPLER_DB_* env contract)
  — the consumer for REQ-012-006 active-orbit loading.
- `tests/rebuild-dev-db.sh`: K1007-011 one-command rebuild (migrations +
  import + generation + apply replay); extension point for REQ-012-008.
- Known K1007-011 caveat: explicit engine ROLLBACK can fail under connection
  errors; correctness relied on InnoDB connection-close rollback — relevant to
  REQ-012-007 rollback/concurrency tests.
- Credentials: `.local/database.env` (KEPLER_DB_*), never printed/committed.

## 11. Baseline verification (pre-change)

| Build | Command | Result |
|---|---|---|
| Debug | `cmake --build build/debug -j && timeout --kill-after=5s 300s ctest --test-dir build/debug --output-on-failure` | exit 0 — **12/12 passed**, 40.58 s |
| Release | same over `build/release` | exit 0 — **12/12 passed**, 5.58 s |

Logs: `/tmp/opencode/k1007-012-baseline-debug-{build,ctest}.log`,
`/tmp/opencode/k1007-012-baseline-release-{build,ctest}.log`.

**Preflight conclusion:** environment, pins, baselines and APIs are consistent
with the K1007-008…011 evidence; the live DB is in the expected pre-activation
state (213 drafts, 0 orbits). No blockers to Phase 1.