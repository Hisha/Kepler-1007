# K1007-013 — Assignment progress register

Assignment: `assignments/K1007-013/assignment.md` (REQ-013-001 … REQ-013-010).
Started: 2026-12-16. Status: **Phase 5 complete — AWAITING OWNER REVIEW** —
Phase 0 complete (`evidence/preflight.md`); Phase 1 complete
(policy of record, schema/identity contract, pure core, preview CLI, real-DB
preview validation with 617 moons over 144 planets, byte-identical reruns;
`evidence/generation-preview.md`). Phase 2 complete: V009 applied to the real
DB; two real-DB apply defects found, root-caused and fixed (uint64 seed bind
D07; per-system designation numbering D08, each with a permanent regression
test); gated apply committed run_id=6 (617 bodies/orbits/provenance/entries,
215 outcomes, 1959 warnings), idempotent reapply verified, 617/617 identity
match against the approved batch; `kepler_validation_moon_apply` PASS 1826
checks; Debug CTest 17/17. Phase 3 complete: hierarchical moon -> planet ->
star composition (propagator `hierarchical_position` + pure module
`src/sim/hierarchical_positions` + tool `--hierarchical` mode), permanent
HIER test sections (418/418 checks in `kepler_validation_server_orbits`),
real-DB 828-orbit tool smoke (211 planet rows bit-identical between modes,
617 moon rows composed), Debug CTest 17/17. Phase 4 complete:
`tests/rebuild-dev-db.sh` extended with the moon population (pinned-identity
verify -> gated apply -> post-moon golden verification; two stale V009
inventory spots fixed); Release rebuilt + CTest 17/17; TWO independent clean
rebuilds executed (exit 0, 16 s / 14 s); all seven canonical comparison
artifacts (moon content, outcomes, warnings, planet orbits, 828-orbit dump,
hierarchical positions at uptime and t=0) BIT-IDENTICAL between the two
rebuilds; fail-closed gates re-verified (wrong batch exit 4 no writes;
idempotent reapply zero new rows). Evidence:
`evidence/database-acceptance.md`, `evidence/simulation-acceptance.md`,
`evidence/rebuild-comparison.md`.
Phase 5 complete: integration matrix 19/19 (incl. real-MariaDB
`kepler_schema_live_integration` + `kepler_live_db_acceptance`), Debug
17/17 + Release 17/17 re-run, real-DB server load exit 0 (828 orbits,
zero-moon + deferred-parent tolerance), 211 planet orbits + NASA/snapshot/
migration hashes preserved, git/credential audit clean; `final-report.md`
written. Evidence: `evidence/database-acceptance.md`,
`evidence/simulation-acceptance.md`, `evidence/rebuild-comparison.md`,
`evidence/verification.md`.
**STOP — AWAITING OWNER REVIEW.** No further agent action authorized.

Authority chain: `AGENTS.md` (pre-LIVE disposable-DB policy), this assignment
and its §0 owner authorization, K1007-009 hybrid observation policy C
(P0–P3 ladder, W-01…W-06), K1007-008 frame/epoch and μ classification, K1007-011
rebuild contract, K1007-012 activation contract and reviewed 211/2 baseline.
Installed HishaFramework 0.2.1-mariadb SDK and its public headers are
authoritative for API claims.

## 1. Requirements register

| ID | Requirement | Status | Deliverable / evidence |
|---|---|---|---|
| R001 | REQ-013-001 preflight: baseline inventory, DB state, hashes, baselines | **DONE** | `evidence/preflight.md` |
| R002 | REQ-013-002 explicit deterministic moon-generation contract (policy doc) | VERIFIED | `moon-generation-policy.md` + `evidence/generation-preview.md` (real-DB preview, 215 planets) |
| R003 | REQ-013-003 pure deterministic generation engine (no DB) | VERIFIED | `src/moons/` core; `kepler_validation_moons` PASS 1215 checks; double-run byte-identical + shuffled-input tests |
| R004 | REQ-013-004 provenance/schema/identity: additive migration, reuse of existing tables | VERIFIED | `schema-and-identity-contract.md` + `migrations/V009__moon_population.sql` (sha256 pinned); V009 applied to real DB (exit 0, V1–V8 checksum skips); `evidence/database-acceptance.md` §1 |
| R005 | REQ-013-005 offline preview CLI + guarded real-DB apply (idempotent, transactional) | VERIFIED | `kepler1007-moon-preview` verified; gated apply committed run_id=6 (617/617/215/1959), idempotent reapply zero-new-rows, two defect failures rolled back clean and fixed (D07/D08); `evidence/database-acceptance.md` |
| R006 | REQ-013-006 hierarchical Keplerian simulation integration (moons around planets) | VERIFIED | `hierarchical_position` propagator + `src/sim/hierarchical_positions` + tool `--hierarchical`; HIER test sections (418/418 checks); real-DB 828-orbit smoke; `evidence/simulation-acceptance.md` |
| R007 | REQ-013-007 scientific and negative verification tests (permanent) | VERIFIED | All permanent suites executed in BOTH configurations: Debug CTest 17/17 (Phase 3, 41.96 s), Release CTest 17/17 (Phase 4, 5.70 s); `kepler_validation_moon_apply` 1826 checks; real-MariaDB acceptance via two clean rebuilds + gate checks (wrong batch exit 4, idempotent reapply); offline/fake vs real-DB distinction documented per suite. Audit: `evidence/verification.md` (Phase 5) |
| R008 | REQ-013-008 one-command pre-LIVE reconstruction incl. moons; two clean rebuilds | VERIFIED | `tests/rebuild-dev-db.sh` stages moon-verify/moon-apply/verify-moons with pinned-identity fail-closed gates; two clean rebuilds exit 0 (16 s/14 s); seven canonical artifacts bit-identical between runs. `evidence/rebuild-comparison.md` |
| R009 | REQ-013-009 complete evidence: Debug/Release CTest, real-DB tests, audits | VERIFIED | Debug 17/17 (41.52 s), Release 17/17 (5.71 s), integration (LIVE_DB+SCHEMA_TESTS) 19/19 (7.79 s) incl. `kepler_schema_live_integration` + `kepler_live_db_acceptance`; server load exit 0 (101 systems/933 bodies/828 orbits, 5 bounded ticks); 211 planet orbits bit-match; NASA/snapshot/migration hashes verified in both rebuilds; `git diff --check` clean, nothing staged, HEAD 616b770, credential scan clean. `evidence/verification.md` |
| R010 | REQ-013-010 owner report and STOP; no stage/commit | VERIFIED | `final-report.md` written (numbers, physical validation, reproducibility, simulation acceptance, candid limitations, deliverables index); nothing staged/committed (HEAD 616b770); asteroid generation not started; STOP — AWAITING OWNER REVIEW |

## 2. Decisions and authorization

| ID | Decision | Date | Source / rationale |
|---|---|---|---|
| D01 | Proceed through all six phases under current assignment authorization; no new approval needed for routine deterministic moon generation decisions within the scientific boundary | 2026-12-16 | Assignment §0 authorizes all phases; §1 requires scientific provenance |
| D02 | Use only existing `kepler1007` development database and `tests/rebuild-dev-db.sh`; no new database | 2026-12-16 | AGENTS.md pre-LIVE policy; K1007-011 rebuild contract; assignment Phase 2 |
| D03 | Preserve K1007-012 reviewed 211 activated orbits and 2 circumbinary deferrals; no reinterpretation of scientific decisions | 2026-12-16 | Assignment §0 and REQ-013-001 |
| D04 | Moon schema will be additive V009; no edits to completed V001–V008 migrations | 2026-12-16 | Assignment Phase 2; preserve immutable schema history |
| D05 | Warning severity mapping (not specified in policy/contract): `parent_radius_assumed`/`large_satellite_exception` = 'warn' (reviewer-visible assumption exceptions); `density_assumed`/`inclination_plane_assumed`/`synthetic_phase` = 'info' (unconditional informational assumptions). Unknown codes fail closed as a defect | 2026-12-16 | `moon_apply_engine.cpp`; V009 `severity` ENUM accepts the mapping |
| D06 | `kepler1007-moon-apply` target guard adds a configured-host check (must be `127.0.0.1`) on top of the `SELECT DATABASE()` identity check used by the K1007-010/012 tools, per schema-and-identity-contract.md §4 | 2026-12-16 | Contract §4 target guard; values compared, never printed |
| D07 | Fix for first real-DB apply failure (MariaDB error 1264 on `body_provenance.body_seed`, BIGINT UNSIGNED): extend `catalog::DbParam` with `Kind::UInt64` + `make_uint64` (Kind order mirrors SDK `Parameter` variant; SDK recipe `prepared-statements-and-crud.md` authoritative); bind all three engine seed sites as UInt64; `DbValue` read side intentionally unchanged (fails closed above INT64_MAX; nothing SELECTs `moon_seed`); run-seed binds stay int64 (pinned seed small). Permanent regression test `test_uint64_seed_binds` (fixture: 7 of 11 seeds > INT64_MAX) | 2026-12-16 | First apply attempt failure signature + clean rollback; `evidence/database-acceptance.md` §3 |
| D08 | Fix for second real-DB apply failure (conflict on `14 Her-M01`): moon `designation_number` is contiguous **per system** across all its planets' surviving moons in sorted processing order (policy §6 + `uq_bodies_system_designation`), not per planet. `designation_number` is absent from canonical text, so batch hash unchanged (re-verified). Consumers updated: preview tool check, `test_moons.cpp`; permanent regression test `test_multi_planet_designations` (two-planet fixture, 11+5 moons, M01–M16) | 2026-12-16 | Second apply attempt conflict + clean rollback; `evidence/database-acceptance.md` §4 |
| D09 | Hierarchical composition frame: all 101 catalog systems carry `position_quality='unknown'` (NULL galactic position), so no absolute galactic frame is representable. Moon positions are composed in the system frame with the chain anchor (the chain-terminating body, always the system star in this catalog) as origin; this is documented as a limitation in `kepler_propagation.hpp` and never fabricated. Deferred-parent anchors (orbitless parents) fail closed in `absolute_body_position` | 2026-12-16 | DB verification (101/101 unknown positions); propagator header contract comment |
| D10 | Phase 3 consumption vehicle: the hierarchical stack is a pure module (`sim/hierarchical_positions`) linked into `kepler1007-server`, exercised by permanent tests and the offline `kepler1007-orbit-positions --hierarchical` mode. The server loader stays the generic validating read path (unchanged — moon rows are ordinary orbit rows); no new runtime tick subsystem is invented (K1007-012 precedent: startup loads orbits, propagation is evaluated on demand) | 2026-12-16 | K1007-012 precedent; assignment REQ-013-006 "existing dedicated-server active-orbit path" |

## 3. Preflight findings

- Repository is at `master`, HEAD `616b770` (K1007-005 commit; all later
  assignment work is uncommitted by owner policy); no staged changes. Working tree
  contains extensive pre-existing modifications and untracked files from prior
  assignments. They are preserved; no reset, clean, stage, or commit performed.
- Historical assignments K1007-003…K1007-012 reviewed for relevant contracts:
  - K1007-006/007/008/009: deterministic generation architecture, P0–P3
    provenance ladder, sky/system-plane frame rules, epoch/time conventions,
    and μ classification.
  - K1007-011: single-command rebuild pipeline; only `kepler1007` at
    `127.0.0.1:3306`; schema V001–V008; catalog and orbit drafts.
  - K1007-012: 213 drafts → 211 activated orbits + 2 documented
    circumbinary deferrals; final report and acceptance evidence exist.
- Existing schema already contains `celestial_bodies`, `orbits`,
  `generation_runs`, provenance, warning, eligibility, and apply-ledger tables.
  New moon work must add a separate additive migration using the next free
  version.
- Assignment requires reading the HishaFramework skill before SDK work; it has
  been loaded. SDK installation and actual public headers remain authoritative.
- No `assignment.json` exists under `assignments/K1007-013/`; engineering
  verification proceeds through normal CMake/CTest plus recorded assignment
  evidence unless an owner-approved contract is discovered later.

## 4. Verification plan (summary)

1. Complete Phase 0: inspect actual DB state, rebuild pipeline, installed SDK,
   snapshot/migration hashes, and baseline Debug/Release + opt-in real-DB
   tests with explicit timeouts.
2. Phase 1: document the moon-generation policy (population + stability +
   identity + exclusions); implement deterministic preview and validate on
   representative rocky, giant, close-in and binary systems.
3. Phase 2: additive schema migration + guarded real-DB apply with
   idempotence, conflicts, rollback, provenance and permanent tests.
4. Phase 3: hierarchical parent-child Keplerian propagation and server
   consumption; long-uptime, zero-moon and invalid-parent tests.
5. Phase 4: run actual MariaDB acceptance, Debug/Release suites and two
   independent clean rebuilds; compare scientific-content and position hashes.
6. Phase 5: reconcile every requirement, document results, STOP for owner
   review; no stage/commit.

## 5. Actions and evidence log

- 2026-12-16: Loaded engineering-discipline, scope-discipline, and
  hishaframework skills.
- 2026-12-16: Read K1007-013 assignment and relevant historical assignment
  material (K1007-003…K1007-012).
- 2026-12-16: Inspected repository status and project structure; created this
  progress register before implementation.
- 2026-12-16: Phase 0 complete — DB state verified (316 bodies, 211 orbits,
  213 solutions [211 applied + 2 deferred drafts], 0 moons), all migration
  and snapshot pins match, SDK 0.2.1-mariadb resolved; baseline Debug
  15/15, Release 15/15, real-MariaDB integration 17/17 all passed. Evidence:
  `evidence/preflight.md`.
- 2026-12-16 (prior session): Phase 1 design of record written —
  `moon-generation-policy.md` (population bands, stability geometry, mass
  model, P0–P3 tiers, determinism architecture, canonical hashing) and
  `schema-and-identity-contract.md` (V009 additive tables
  `moon_population_entries`/`outcomes`/`warnings`, reuse decisions, write
  surface). Pure core `src/moons/{config,moon_plan}` + offline CLI
  `src/moons/moon_preview_tool.cpp` implemented; `tests/test_moons.cpp`
  registered as `kepler_validation_moons`.
- 2026-12-16 (resumed session): Recovered from interrupted edit in
  `moon_preview_tool.cpp` — the `std::ostream* moons_out` conversion was
  half-applied (header done, dump loop still referenced removed
  `moons_stream`). Completed the conversion (`(*moons_out) <<`,
  `moons_out->flush()`, `if (!*moons_out)`). Debug rebuild
  (`cmake --build build/debug -j`) exit 0, all targets incl.
  `kepler1007-moon-preview`; `kepler_validation_moons` PASS (1215 checks),
  exit 0.
- 2026-12-16 (resumed session, Phase 1 validation): Extracted the 215-planet
  input dump read-only from the real `kepler1007` DB (14-column TSV, query
  retained in `evidence/generation-preview.md` §2 for the Phase 4 rebuild
  stage). Completed the interrupted `std::ostream*` conversion; fixed two
  incorrect tool checks (band-index `-1` unsigned wraparound; ladder-order
  check contradicting the documented gap contract). Preview: exit 0, 617
  moons / 144 generated + 43 zero + 28 skipped (24 `no_stable_slot`, 4
  `parent_not_activated`), 13,223 independent physical checks 0 violations,
  two runs byte-identical (moons/outcomes/summary), batch_hash
  `a17bfaed…a31`. Negative paths: exit 2 (usage), 3 (bad/empty dump).
  Debug CTest 16/16. Evidence: `evidence/generation-preview.md`.
- 2026-12-16 (Phase 2 implementation): Authored `migrations/
  V009__moon_population.sql` verbatim from `schema-and-identity-contract.md`
  §2 (three additive tables; sha256 `bcf1bda7…e0110` pinned in
  `tests/rebuild-dev-db.sh`; V001–V008 untouched). Implemented
  `src/moons/moon_apply_engine.{hpp,cpp}` (K1007-010 OrbitApplyEngine
  pattern: authorization gate before any statement, one explicit
  transaction, fail-closed INSERT/SELECT-only statement guard, run-row
  resolve/create with exact parameters-JSON match, per-outcome and
  per-moon skip/conflict classification, never overwrites, rollback on any
  failure) and `src/moons/moon_apply_tool.cpp`
  (`kepler1007-moon-apply`: default read-only verify mode with DB-name +
  host + V009 + pinned-constant guards; opt-in `--apply --approved-batch`).
  Added permanent test `tests/test_moon_apply.cpp`
  (`kepler_validation_moon_apply`, fake ICatalogConnection: gate refusal
  with zero statements, happy-path row shapes, idempotent reapply, four
  conflict classes, missing-parent fail closed, fault injection at every
  query/execute/commit boundary with rollback-to-zero, statement audit,
  severity mapping) — PASS 1750 checks. Updated migration inventories for
  V009 in `tests/rebuild-dev-db.sh`, `tests/test_orbit_rules.cpp` and
  `tests/test_schema_live.cpp` (8 → 9; additive updates only). Debug full
  build clean; CTest 17/17 PASS (600s wrapper timeout). No database writes
  performed.
- 2026-12-16 (Phase 2 real-DB apply, session part 1): V009 applied to the
  real DB via `kepler1007-schema-migrate` (exit 0; V1–V8 checksum-verified
  skips; schema_migrations=9). Verify mode reproduced the Phase 1 identity
  exactly (batch_hash `a17bfaed…a31`, 215 planets, 144/43/28, 617 moons).
  Negative gates: wrong batch → exit 4, missing `--approved-batch` → exit 2,
  bad usage → exit 2. First gated apply FAILED (MariaDB error 1264 on
  `body_provenance.body_seed` for '11 Com/11 Com b/11 Com-M01'); rollback
  verified clean (0 moon rows, 0 runs, 211 orbits). Root cause: uint64
  `moon_seed` bound through `Kind::Integer` (`static_cast<int64_t>`), seeds
  ≥ 2^63 wrapped negative. Fix D07: `DbParam::Kind::UInt64` + `make_uint64`,
  three engine bind sites, SDK-verified uint64 parameter contract; read-side
  `DbValue` unchanged (fails closed; nothing SELECTs `moon_seed`).
- 2026-12-16 (Phase 2 real-DB apply, session part 2): Added permanent
  regression sections `test_uint64_seed_binds` (fixture seeds: 7 of 11 above
  INT64_MAX; exact UInt64 binds at all three sites; unsigned round-trip) and
  `test_multi_planet_designations`. Second apply attempt then FAILED as a
  conflict ('14 Her/HD 145675 c/14 Her-M01' already exists): root cause is a
  generator defect against policy §6 — `designation_number` was contiguous
  per PLANET, colliding on `<system>-M01` for a system's second
  moon-bearing planet, violating `uq_bodies_system_designation`. Fix D08:
  per-system contiguous numbering (map keyed by designation, processing
  order); canonical text untouched → batch hash re-verified identical,
  fresh previews byte-identical, only designation columns changed (197
  rows); preview-tool and `test_moons.cpp` checks updated. Debug rebuild
  clean; `kepler_validation_moon_apply` PASS 1826 checks; full Debug CTest
  17/17 PASS.
- 2026-12-16 (Phase 2 real-DB apply, committed): Third apply attempt
  COMMITTED (exit 0): run_id=6, 617 bodies/orbits/provenance/entries, 215
  outcomes, 1959 warnings. Idempotent reapply: zero new rows, 617+215
  idempotent skips. Post-apply verification (read-only): 828 orbits
  (211 planet unchanged + 617 moon), 933 bodies, every moon orbit parented
  to a planet, 0 orphans, run-row parameters exact, decisions 144/43/28
  exact, warning severities match D05 (73+35 warn, 3×617 info), 306 seeds
  above INT64_MAX stored exactly (max 18423063191104165488), and
  617/617 `(system, designation, seed, canonical_hash)` match against the
  approved preview dump. Epoch 0 on moon orbits is the inherited parent
  epoch (all 211 planet orbits carry 0 from K1007-012; policy gates only
  negative epochs). Evidence: `evidence/database-acceptance.md`. Next:
  Phase 3 simulation integration.
- 2026-12-16 (Phase 3 implementation): Hierarchical composition layer
  implemented and verified. (1) `hierarchical_position(chain_bottom_up, t,
  out, err)` added to `src/sim/kepler_propagation.{hpp,cpp}`: each link
  propagates with the production two-body operation order at its OWN epoch;
  bottom-up accumulation in a fixed order (bit-reproducibility); fail closed
  on empty chain, any link failure, or non-finite sum; D09 frame contract
  documented in the header. (2) New pure module
  `src/sim/hierarchical_positions.{hpp,cpp}`: `build_orbit_chain` (walks
  attached orbits bottom-up, visited-set cycle guard, depth cap 1024,
  cross-system guard, reports the anchor body) and `absolute_body_position`
  (fails closed with an actionable diagnostic when the anchor is not the
  system star — the deferred-parent case). (3) Both wired into
  `kepler1007-server` and `kepler_validation_server_orbits` targets.
  (4) `kepler1007-orbit-positions` gains `--hierarchical` (two-pass chain
  walk over the 10-column dump; parent-without-row = anchor; fail closed on
  cycles, duplicate body_ids, depth cap; default focus-relative mode
  byte-identical to K1007-012). Loader and migrations UNCHANGED (the read
  path is fully generic; moon rows are ordinary orbit rows).
- 2026-12-16 (Phase 3 tests): `tests/test_server_orbits.cpp` extended with
  the HIER sections (81 named check literals): chain construction
  (two-link moon chain, single-link planet chains, star/unknown fail-closed);
  zero-moon-system startup; deferred-parent startup (load succeeds, chain
  anchors at the deferred planet, absolute position fails closed, output
  untouched); bit-exact composition identity `moon(t) = planet(t) +
  moon_focus_rel(t)` at six timestamps incl. the 2y+14d+23min uptime case;
  per-link epochs (moon epoch 5e8 µs vs planet 0, bit-exact per-link
  propagation identity); high-eccentricity bounds (e=0.9 fixture: exact
  periapsis a(1−e) / apoapsis a(1+e) at exact mean-anomaly times, radius
  bands, composed-offset identity, triangle bounds); parent motion (relative
  offset returns after one moon period, parent displacement non-vacuous,
  absolute displacement carries the parent's, moon stays in the planet band
  across 17 samples); repeatability (same universe and across loads,
  memcmp bit-identical); GOLD cross-check of the committed real 11 Com b /
  11 Com-M01 elements (fixture literals SQL-verified bit-exact against the
  stored doubles) against the hand-composed K1007-008 §3 reference sum at
  six timestamps incl. uptime. `kepler_validation_server_orbits` PASS
  418/418 checks, exit 0 (`timeout --kill-after=5s 60s`).
- 2026-12-16 (Phase 3 real-DB tool smoke): 828-orbit dump extracted
  read-only (retained as `evidence/k13-orbits-828.tsv`; working copy
  `/tmp/opencode/k13-orbits-828.tsv`). `--hierarchical` at uptime
  64282980000000 µs and t=0: 828 rows each, exit 0. The 211 planet rows are
  BIT-IDENTICAL between default and hierarchical modes (single-link
  composition is exact); all 617 moon rows differ (parent motion composed
  in). Rerun byte-identical. Error paths: empty dump exit 3, missing file
  exit 3, cyclic chain exit 3 (actionable), duplicate body_id exit 3
  (actionable), missing `--game-time-us` exit 2, no args exit 2.
- 2026-12-16 (Phase 3 verification): Debug full CTest 17/17 PASS
  (`ctest --test-dir build/debug --output-on-failure --timeout 120`, 600s
  wrapper, 41.96 s). DB preservation re-verified read-only: 828 orbits
  (211 planet + 617 moon), 933 bodies, schema_migrations=9. No database
  writes in Phase 3; V001–V009 migrations and NASA snapshots untouched.
  Evidence: `evidence/simulation-acceptance.md`. Next: Phase 4 rebuild
  pipeline extension + two clean rebuilds.
- 2026-12-16 (Phase 4 script extension): `tests/rebuild-dev-db.sh` extended
  after stage verify-activated with three stages: `moon-verify` (read-only
  verify; exact full-line gates on generator/algorithm/policy versions,
  seed+config_identity, planets/outcomes 215, decisions 144/43/28, skip
  reasons 24+4, total_moons 617, zero baseline, batch_hash, NO-WRITES
  marker), `moon-apply` (gated `--apply --approved-batch` against the pinned
  hash; requires committed status, exact write counts 617/617/617 and
  617/215/1959, ZERO idempotent skips on fresh DB, committed-batch marker),
  `verify-moons` (828 orbits = 211 planet + 617 moon; golden counts; one
  moon-populate run seed 322947788855 completed; zero config/policy drift;
  no orphan/parent violations; 211 planet orbits bit-match applied
  solutions; deferred candidates orbitless; NASA tables 7679/1704/22; 9
  migrations). Added `kepler1007-moon-apply` tool path check; fixed two
  stale V009 inventory spots (stage-6 `schema_migrations:8` hard check and
  the "8 rows, versions 1-8" printf — both would have failed against the
  current 9-migration state). `bash -n` syntax OK.
- 2026-12-16 (Phase 4 build): `cmake --build build/release -j 8` exit 0
  (cache already Release + SDK prefix; moon tools and Phase 3 code
  compiled). Release CTest 17/17 PASS (5.70 s).
- 2026-12-16 (Phase 4 rebuilds): TWO independent clean rebuilds via the
  extended script, each DROP/CREATEing only `kepler1007`: run 1 exit 0
  (16 s, log `evidence/rebuild-run-1.log`), run 2 exit 0 (14 s, log
  `evidence/rebuild-run-2.log`); all stages through verify-moons, moon
  run_id=2 in the clean DB (deterministic; Phase 2 DB had run_id=6 from
  failed-attempt history — non-semantic). Captured seven canonical
  artifacts per run (moon canonical content 617, outcomes 215, warning
  distribution 5 groups, planet orbits 211, full orbit dump 828,
  hierarchical positions at uptime 64282980000000 µs and at t=0): ALL
  SEVEN BIT-IDENTICAL between the two rebuilds (cmp + sha256; run-2 copies
  under /tmp/opencode, run-1 set retained in evidence/). Orbit elements in
  the rebuild also match the Phase 2-era capture (only auto-increment IDs
  differed; `cut -f3-` identical).
- 2026-12-16 (Phase 4 gate checks): wrong approved batch → moon-apply exit
  4 with refusal diagnostic, zero writes (617/617 unchanged). Idempotent
  reapply with the correct batch → exit 0, written=0 everywhere,
  `idempotent skips: moons=617 outcomes=215`, state unchanged. Evidence:
  `evidence/rebuild-comparison.md`. Next: Phase 5 verification audit +
  owner handoff, then STOP.
- 2026-12-16 (Phase 5 integration matrix): `build/integration` (LIVE_DB=ON,
  SCHEMA_TESTS=ON) rebuilt from current source (exit 0); full CTest 19/19
  PASS (7.79 s, wrapper 1800 s, per-test timeout 300 s, KEPLER_DB_* env
  exported) incl. `kepler_schema_live_integration` (real MariaDB
  migration/constraints/persistence, K1007-TEST fixtures self-cleaned,
  2.07 s) and `kepler_live_db_acceptance` (read-only TLS). Post-run golden
  state re-verified read-only: 828 orbits / 933 bodies / 617 entries /
  7679 observations / 9 migrations / 0 K1007-TEST systems / 0 clock rows
  (no seeded clock row exists; 0 is the correct baseline). Log retained:
  `evidence/integration-ctest.log`.
- 2026-12-16 (Phase 5 server load): `kepler1007-server` (Release) against
  the rebuilt DB with `simulation.bounded_ticks=5` → exit 0;
  `universe loaded (systems=101, bodies=933, stars=101, planets=215,
  orbits=828)`; startup complete; 5 ticks clean. Real-data confirmation of
  zero-moon-system and deferred-parent startup tolerance. Log retained:
  `evidence/k13-server-load.log`.
- 2026-12-16 (Phase 5 routine suites re-run): Debug build exit 0 + CTest
  17/17 PASS (41.52 s); Release CTest 17/17 PASS (5.71 s). Logs retained:
  `evidence/k13-debug-ctest.log`, `evidence/k13-release-ctest.log`.
- 2026-12-16 (Phase 5 audit): `git diff --check` exit 0; nothing staged
  (`git diff --cached` empty); HEAD still 616b770; tracked/untracked scope
  attributed (K1007-013 code: src/moons, hierarchical_positions,
  kepler_propagation Phase 3 delta, orbit_positions_tool --hierarchical,
  moon tests, rebuild script, CMakeLists, V009; remaining M/?? entries are
  cumulative K1007-006…012 state); recursive credential-leak scan over all
  assignment files + changed/untracked files + logs → clean. Per-system
  distribution and report numbers queried read-only (verification.md §7).
  Evidence: `evidence/verification.md`.
- 2026-12-16 (Phase 5 handoff): `final-report.md` written (actual numbers,
  physical validation, reproducibility, simulation acceptance, candid
  limitations, deliverables index). All requirements R001–R010 VERIFIED by
  execution; no blocked items. **STOP — AWAITING OWNER REVIEW.**
