# K1007-014 — Assignment Progress

## Current checkpoint

- Phase: 5 — acceptance, rebuild comparison, final audit and owner handoff.
- Status: COMPLETE — OWNER ACCEPTED 2026-12-18.
- Next exact action: none; acceptance does not authorize further implementation.
- Branch/HEAD observed: `master` /
  `616b7709fda144c2c52ceeb2c93fca7deebf8fd2`.
- Repository safety: the working tree already contains extensive modified and
  untracked K1007-006…014B work. Treat all existing paths as protected user work;
  no stage/commit/reset/clean or broad cleanup.
- Database safety: all database work used only local pre-LIVE `kepler1007`;
  final state is the pinned target-1,101 rebuild. No other database was used.

## Requirements register

| ID | Assignment section | Requirement / independently verifiable case | Verification method | Expected | Actual | Evidence | Status |
|---|---|---|---|---|---|---|---|
| R001a | REQ-014-001 | Repository branch/HEAD and full tracked, untracked, staged baseline | Git inspection, saved status | Exact baseline; no staged changes | `master`, HEAD `616b7709fda144c2c52ceeb2c93fca7deebf8fd2`; extensive prior paths preserved; staged diff empty; saved complete pre-implementation porcelain v2 status | `evidence/pre-existing-git-status.txt`; preflight | VERIFIED |
| R001b | REQ-014-001 | Read K1007-014A/B, relevant K1007-006…013 contracts, reports and evidence | Document/source review | Compatibility boundaries recorded | Read K006 generation/frame, K007 contracts/RNG, K008 frame/epoch, K009 hybrid/persistence, K010 apply, K011 rebuild, K012 activation, K013 moon contracts, and K014A/B specs/reports/contracts | Compatibility doc; this progress file | VERIFIED |
| R001c | REQ-014-001 | SDK version/prefix, public APIs and Hisha DB contracts | Installed package/docs/header review | Exact version/components; thread-owned connections verified | HishaFramework 0.2.1 at `/home/smithkt/.local/hisha-sdk/0.2.1-mariadb`; current CMake caches use Core/DatabaseHost/MariaDB/Runtime; installed recipes/API/header inspected; transactions/results are connection-affine and unknown commits require reconciliation | `evidence/preflight.md` | VERIFIED |
| R001d | REQ-014-001 | Migration/source/NASA pins and immutable baseline state | Hashes + read-only local DB inspection | Actual current pins/counts/hashes captured | V001–V011 and retained NASA/activation/moon pins match; local DB `kepler1007`@`127.0.0.1:3306`, MariaDB 11.8.6; 1,101 systems, 13,770 bodies, 12,665 orbits, 7,679 observations; 211 observed active orbits, two deferred drafts, 617 observed-parent moons; normalized dump `da639f…262cfa`; legacy asteroid-field table empty | `evidence/preflight.md`; `/tmp/opencode/k14-preflight-normalized-dump.txt` | VERIFIED |
| R001e | REQ-014-001 | Debug, Release and integration baseline; existing faults documented | Timeout-bounded CTest and live read-only dump | Actual exit/count/timing; no hidden failures | Debug 22/22 exit 0 (131.94s); Release 22/22 exit 0 (18.04s); integration 24/24 exit 0 (19.37s); before/after DB dump same bytes/hash; no pre-existing failure observed | `evidence/preflight.md` | VERIFIED |
| R002a | REQ-014-002 | V010/V011 identities, observed/generated boundaries, hierarchy, loader and rebuild flow | Source/schema review | Dependencies and additive extension points documented | V010/V011 identities and observed protections mapped; legacy V002 asteroid table identified as unsuitable; binary hierarchy, bounded loader, rebuild and existing pure K013 engines reviewed | `generation-dependency-and-compatibility.md` | VERIFIED |
| R002b | REQ-014-002 | New asteroid stage identity, canonical outputs, zero/defer outcomes, safe resume and v1/v2 compatibility | Design, implementation and clean-rebuild review | Independent versioned identity; no earlier science mutation | Separate V012 stage and immutable/mutable boundary documented; two canonical clean rebuilds match and preserve all prior stages. | Compatibility/schema contracts; `evidence/rebuild-comparison.md` | VERIFIED |
| R003a | REQ-014-003 | 0–15 elliptical fields/system; occurrence and count distribution/reasons | Policy review + deterministic tests | Bounded distribution; explicit zero/trim/defer | P2 policy documented; Debug fixture reached and asserted zero and 15 fields with explicit outcomes | Policy; `evidence/pure-generation.md` | VERIFIED |
| R003b | REQ-014-003 | Elliptical heliocentric/barycentric orbit vs zone thickness/angular extent | Geometry review + tests | Nonzero e/i/a/width/angular extent; distinct orbit/zone semantics | Debug assertions cover nonzero elliptical elements, radial thickness, angular zone and full node-orbit containment | Policy; pure evidence | VERIFIED |
| R003c | REQ-014-003 | Stability/clearance, planet zones, S/P binary hosts, collisions and deferrals | Positive/negative pure fixtures | Conservative documented approximations; no silent single-star binary | Single/S/P rules, planet and stellar clearance, overlapping fields and reason-coded invalid/narrow/blocked cases implemented and tested; astronomical stability remains an approximation | Policy; pure evidence | VERIFIED |
| R003d | REQ-014-003 | Resource pocket environment assumptions and 10–50 mineable nodes/field | Policy review + boundary tests | Labeled P2 proxies; bounded quantities; no NASA asteroid claim | P2 resource families, bounded pocket/node quantities and exact 10/50 node counts tested; no NASA asteroid claims | Policy; pure evidence | VERIFIED |
| R004a | REQ-014-004 | Pure deterministic generation and stable identities | C++ unit tests | Independent system/field/pocket/node streams; no DB/time/global RNG/`std::hash` | Implemented and focused Debug/Release tests pass; source is pure and each identity has a domain-separated stream | `evidence/pure-generation.md` | VERIFIED |
| R004b | REQ-014-004 | Canonical hashes, domain separation, target/batch/order/SQL-ID independence | Prefix/batch/shuffle/thread tests | Byte-identical shared outputs | Rerun, shuffled-input, independent target-prefix and batch sizes 1/7/64/256 tests pass; no SQL ID/target input in pure API | Pure-generation evidence | VERIFIED |
| R005a | REQ-014-005 | Field counts, node counts, finite/positive elements, ellipse and stable host validation | Boundary/invalid input tests | Invalid input fails closed with reason | Zero/15 fields and 10/50 nodes reached; non-finite invalid policy/constants fail closed; supported malformed scientific inputs are explicitly deferred | Pure evidence | VERIFIED |
| R005b | REQ-014-005 | Pocket containment, node uniqueness, resource limits and sparse mineable semantics | Geometry/invariant tests | All generated nodes valid and unique | Generated field/node keys unique; pocket radial/angular containment, complete node radial orbit and positive capacity bounded in Debug/Release tests | Pure evidence | VERIFIED |
| R005c | REQ-014-005 | Planetless, binary, close-binary, unstable/narrow-zone and eccentric fixtures | Permanent positive/negative tests | Correct host frame or explicit code | No-planet single-star, S/P binary host frames, inconsistent binary, close-binary no-stable-zone, narrow zone, planet-envelope rejection and eccentric zones tested | Pure evidence | VERIFIED |
| R006a | REQ-014-006 | Additive next migration; preview/apply approval and strict DB/schema/source/prior-identity checks | Migration + CLI/live DB tests | No V001–V011 edits; preview read-only; wrong identity/hash rejected | V012 checksum was verified; read-only preview and wrong approval/seed/policy plus altered V010/V011 identity refusals passed. The first live apply exposed an unsupported CTE inside Hisha transactions; source revalidation was rewritten as nested SELECTs. | `migrations/V012__asteroid_fields.sql`; `src/asteroids/asteroid_apply.cpp`; `evidence/database-acceptance.md` | VERIFIED |
| R006b | REQ-014-006 | Persist definitions, provenance, decisions, zero/defer outcomes and atomic batch ledger | Real local MariaDB | Atomic bounded chunks/checkpoints; no partial apply | All 1,101 ordinals committed in bounded batches; injected mid-batch failure rolled back; persisted counts and checkpoint validated read-only. | `src/asteroids/asteroid_apply.cpp`; `evidence/database-acceptance.md` | VERIFIED |
| R006c | REQ-014-006 | Crash resume, commit reconciliation, idempotence, duplicate/conflict rejection | Fault/restart/live tests | Exact rerun zero writes; unsafe adoption refused | Live harness passed interrupted-batch rollback/resume, concurrent apply serialization and unknown-commit reconciliation; final preview reports complete/idempotent. MariaDB unique-key probes reject duplicate natural keys; checkpoint and canonical definitions are reconciled before an existing run is adopted. | `src/asteroids/asteroid_apply.cpp`; `evidence/database-acceptance.md` | VERIFIED |
| R007a | REQ-014-007 | Immutable definitions separated from runtime node state | Schema/API review + tests | Mutable state cannot alter canonical field/node definitions | V012 separates field/pocket/node definitions from runtime state; real depletion/respawn checks preserved immutable hashes. | V012 schema; mining service; `evidence/database-acceptance.md` | VERIFIED |
| R007b | REQ-014-007 | Atomic depletion rejects invalid/negative/overdraw and concurrent races | Real DB tests | Quantity/state transitions atomic and bounded | Live harness passed invalid/overdraw and concurrent depletion checks; final read-only audit found no out-of-range quantities. | `src/asteroids/mining_state.cpp`; `evidence/database-acceptance.md` | VERIFIED |
| R007c | REQ-014-007 | Versioned durable respawn timing and idempotent retry semantics | Runtime service/live tests | Defined game-time/uptime source; no duplicate nodes | Live harness passed due respawn and idempotent retry; final one-runtime-row-per-node and state invariant checks passed. | Mining contract; `src/asteroids/mining_state.cpp`; `evidence/database-acceptance.md` | VERIFIED |
| R008a | REQ-014-008 | Correct system/barycenter/star reference frames and bounded field/node projection | Loader/simulation tests + live EXPLAIN | No invented celestial-body types; bounded query/projection | No asteroid `celestial_bodies` rows are invented. The bounded one-node/host-orbit projection returns finite positions; EXPLAIN uses unique node, body PK and orbit unique indexes. Loader fixtures cover planetless/no-field and binary/deferred hosts. | `src/asteroids/position_projection.*`; `evidence/rebuild-1-database-metrics.txt`; `evidence/mining-and-simulation.md` | VERIFIED |
| R008b | REQ-014-008 | Position at t=0, 2y+14d+23m and long/edge timestamps; overflow behavior | Propagation tests/CLI | Finite deterministic outputs or explicit safe error | Existing pure test and read-only live check exercised t=0, 2y+14d+23m, and INT64_MAX; all three live positions were finite. | `tests/test_asteroid_generation.cpp`; `evidence/mining-and-simulation.md` | VERIFIED |
| R008c | REQ-014-008 | Zero planets/fields, binary, deferred host and depleted-node loading | Loader + live transaction tests | Every such system remains loadable | Debug/Release server-orbit tests passed explicit planetless/no-asteroid-row, unresolved-binary host, and barycenter-linked binary cases. The live read-only harness temporarily marked a node depleted in a rollback-only transaction and verified finite projection plus exact runtime-state restoration. | `tests/test_server_orbits.cpp`; `evidence/mining-and-simulation.md`; `evidence/database-acceptance-existing-readonly.txt` | VERIFIED |
| R009a | REQ-014-009 | Single-command rebuild stage composition and validated configurable inputs | Script inspection + clean DB run | Observed→V010→V011→asteroid→validation on existing DB only | Guarded full script completed at target 1,101; validated V001–V012 and retained source pins before drop, replayed observed/activation/moon/V010/V011/V012 stages, and verified completed asteroid checkpoint/runtime cardinality. | `tests/rebuild-dev-db.sh`; `evidence/rebuild-1.log` | VERIFIED |
| R009b | REQ-014-009 | Apply asteroid stage to populated V011 DB without wipe | Actual local DB acceptance | Safe additive completion supported | The already populated V011/V2 database received additive V012 and asteroid completion; prior content was retained in the pre-rebuild dump. The asteroid stage itself did not wipe or reinitialize the DB. | DB acceptance and preflight evidence | VERIFIED |
| R009c | REQ-014-009 | Two independent clean rebuilds and canonical/prior-science/position equality | Two real local rebuilds | All scientific outputs byte-identical; runtime state excluded | Two target-1,101 independent clean rebuilds exited 0; normalized 93,263,787-byte dumps and representative positions match byte-for-byte; preflight prior science is preserved. | `evidence/rebuild-comparison.md` | VERIFIED |
| R010a | REQ-014-010 | Field/node boundaries, pocket, host frames, invalid numeric and unstable configs | Permanent C++ tests | Every listed positive/negative family covered | Debug/Release suites and focused asteroid positive/negative fixtures passed; live DB constraint probes are separately captured. | `evidence/pure-generation.md`; `evidence/database-acceptance.md` | VERIFIED |
| R010b | REQ-014-010 | Duplicate keys, missing hosts/FK, wrong policy/seed/approval, altered prior identity | CLI/live DB tests | Exact nonzero exits/diagnostics and zero unsafe writes | Missing-approval CLI exited 2; wrong-seed and wrong-policy production CLI attempts each exited 5 before writes; live apply API refused wrong approval and altered V010/V011 identities. MariaDB probes rejected duplicate natural key, missing host FK, invalid zone and negative runtime quantity, then rolled back. | `evidence/asteroid-cli-negative.txt`; `evidence/asteroid-cli-identity-negatives.txt`; `evidence/database-acceptance.md` | VERIFIED |
| R010c | REQ-014-010 | Idempotence, transaction interruption/resume, concurrent apply/depletion, atomic overdraw and respawn | Live MariaDB tests | Atomicity/race safety demonstrated | Live harness exercised rollback, concurrent apply, interruption/resume, unknown commit, concurrent depletion and due/idempotent respawn; read-only post-checks passed. | `evidence/database-acceptance.md` | VERIFIED |
| R011a | REQ-014-011 | Pure generation at 101/1k/10k/100k and batch sizes 1/7/64/realistic | Bounded scale tests | Exact scales and prefix invariance recorded | 101/1k/10k/100k and prefix/batch invariance pass; no database throughput claim | `evidence/pure-generation.md` | VERIFIED |
| R011b | REQ-014-011 | MariaDB clean baseline 101 and synthetic >101 (aim ~1,000) | Rebuild/apply timing + counts/RSS | Real DB evidence; no million-run claim | Clean target-101 rebuild passed: 101 systems, 933 bodies, 828 orbits, 7,679 observations; 108 fields, 482 pockets, 3,431 nodes/runtime rows in two batches. Clean target-1,101 rebuild passed with 1,000 synthetic systems; 1,698 fields, 7,371 pockets, 51,031 nodes/runtime rows in 18 batches. No million-system DB claim. | `evidence/rebuild-101-database-metrics.txt`; `evidence/rebuild-1-database-metrics.txt`; timing logs | VERIFIED |
| R011c | REQ-014-011 | Measured distributions, reasons, growth/transactions/plans and bounded loading | DB queries/EXPLAIN/resource measurements | Measured data distinguished from design target | Target-1,101 data records field/outcome/resource/node distributions, 18 bounded transactions, table allocation and EXPLAIN plans; indexed node lookup uses `uq_asteroid_node_run_key`, host/orbit lookups use primary/unique keys. Real position projection loads one node and bounded host rows. | `evidence/rebuild-1-database-metrics.txt`; `evidence/database-acceptance.md`; `evidence/mining-and-simulation.md` | VERIFIED |
| R012a | REQ-014-012 | Debug/Release full CTest, DB constraints/fault/concurrency, loader/propagation | Explicit-timeout tests | All required tests pass or blockers recorded | Final full Debug 25/25 passed in 89.15 s; Release 25/25 passed in 13.82 s. Focused server-orbit tests passed in both configurations after adding loader edge cases. Live DB constraints/fault/concurrency, position and runtime acceptance passed. | `evidence/debug-ctest.log`; `evidence/release-ctest.log`; live evidence | VERIFIED |
| R012b | REQ-014-012 | Two rebuilds, canonical comparisons, NASA/V010/V011 preservation, diff and scope audit | Hash/Git/security audit | Protected prior data unchanged; no stage/commit | Two full rebuilds and the 101 baseline passed; 27 prior-science sections plus all prior migration/run/count records were preserved. `git diff --check` passes, staged diff is empty, the credential-pattern scan found no values, and all post-preflight paths are scoped to K1007-014 work. | `evidence/prior-science-preservation.txt`; `evidence/verification.md`; final status | VERIFIED |
| R013a | REQ-014-013 | Add compositional asteroid and immutable/mutable boundary to AGENTS only as needed | Text/diff review | Concise accurate future rule; no unrelated edits | Added the required future-stage compositional completeness rule and immutable-definition/mutable-state boundary, without changing unrelated instructions. | `AGENTS.md` | VERIFIED |
| R013b | REQ-014-013 | All required docs/evidence/final report, accurate status, STOP for owner review | Deliverable audit | Every requirement VERIFIED/FAILED/BLOCKED; no self-waivers | All required contracts, evidence files and owner-facing report are present; every mandatory register row is VERIFIED; no self-waivers. Final report ends with STOP — AWAITING OWNER REVIEW. | `final-report.md`; assignment evidence | VERIFIED |

## Decisions and observations

- 2026-12-17: Loaded `engineering-discipline`, `scope-discipline`, and
  repository HishaFramework consumer instructions before implementation.
- 2026-12-17: Read the complete K1007-014 assignment. It authorizes all six
  phases and use of only the existing local pre-LIVE `kepler1007` database.
- 2026-12-17: The required progress file was absent; this register was created
  before implementation or database mutation.
- 2026-12-17: Existing source and assignment artifacts are extensive
  pre-existing user work. No unrelated path may be overwritten or cleaned.
- 2026-12-17: K1007-014B reports V011 as the latest schema, stable synthetic
  V2 population and moon stages, and a final clean target-1,101 database.
  Current live state and source pins still require read-only confirmation.
- 2026-12-17: Phase 0 preflight independently confirmed the loopback DB target,
  MariaDB 11.8.6, V001–V011 and retained source pins. Actual DB baseline:
  1,101 systems, 13,770 bodies, 12,665 active orbits, 7,679 catalog
  observations; 211 observed active planetary orbits, two deferred drafts
  and 617 observed-parent moons. Baseline normalized hash is
  `da639fcdc1cacb8f4768048be77957b6b2d9d89839dd6effd8879ab34d262cfa`.
- 2026-12-17: Pre-change Debug CTest exit 0 (22/22, 131.94 s), Release
  CTest exit 0 (22/22, 18.04 s), and integration CTest exit 0 (24/24,
  19.37 s). Read-only normalized DB dump before/after integration compares
  byte-for-byte; no baseline failures or state changes observed.
- 2026-12-17: Completed compatibility/policy/schema/mining design artifacts.
  Migration V012 is additive; existing V002 `asteroid_field_properties` is
  empty and unsuitable because it attaches fields to celestial bodies. No
  Migration source and production code have since been added; the live database
  still remains unchanged at V011.
- 2026-12-17: Implemented `src/asteroids/asteroid_generation.*` and permanent
  focused CTest targets. Debug build succeeded; scientific and 100k scale
  tests passed (2/2). Actual pure scale: 101/1k/10k/100k systems, 20/253/
  2,494/24,953 fields and 217/2,783/27,472/274,355 nodes respectively.
  Prefixes match for independently run 101/1,000 targets; batch hashes match
  at sizes 1, 7, 64 and 256. Pure run took 39.35 s, peak RSS 4,596 KiB.
  Evidence is in `evidence/pure-generation.md`. No migration or database
  mutation has occurred.
- 2026-12-17: Focused Debug and Release asteroid targets both build and pass.
  Release scientific test 0.01 s and scale test 5.11 s. Assertions use
  explicit checks, not `assert`; close-binary and binary-mass consistency
  fixtures are included.
- 2026-12-17: Extended implementation through the guarded V012 apply path,
  production CLI, bounded mining-state service, and hierarchical node
  projection. Debug builds of `kepler1007-asteroids`,
  `kepler_validation_orbit_rules`, pure asteroid generation, and mining-state
  test target succeeded. Focused CTest: orbit rules 1/1 and asteroid pure
  generation 1/1 passed; the 100k scale target passed after current generator
  changes (40.69 s); mining-state fake connection tests passed (1/1).
  CLI help passed; `--apply` without an approved hash exited 2 before database
  access. `bash -n tests/rebuild-dev-db.sh` passed.
- 2026-12-17: Read-only MariaDB confirmation immediately before migration:
  connected database `kepler1007`, MariaDB 11.8.6, schema history V001–V011,
  1,101 systems; V012 tables are absent. One combined query returned exit 1
  only because it also queried the not-yet-created
  `asteroid_generation_runs` table; no write statement was issued. V012 SHA-256
  currently `89e461197325a0f36ad3269c502daa9a08bdca723660b218511e750970bffc7f`.
  The local database was then migrated with the real
  `kepler1007-schema-migrate` tool. Exit 0 reported V012 applied and V001–V011
  checksum-verified as skipped. Follow-up read-only query confirmed schema
  history 1–12, V012 checksum
  `89e461197325a0f36ad3269c502daa9a08bdca723660b218511e750970bffc7f`,
  all expected asteroid tables and unchanged 1,101 system count; completion
  count is zero.
- 2026-12-17: First asteroid preview failed before writes with V007 expected
  hash mismatch; reconciled the hardcoded guard with `schema_migrations` and
  installed migration bytes, rebuilt Debug CLI, and reran successfully. That
  preview then found an observed designation containing non-ASCII bytes;
  replaced raw designation with deterministic domain-separated `OBS-<sha256>`
  stable key and reran. Current DB previews both succeeded read-only:
  target=101, batch 1–64, 64 systems/62 fields/266 pockets/2,043 nodes/29
  zero/deferred, hash `55aacff57da9c3dbf0f8b220706b66748773e8e7db4055b93f18b46539561a64`;
  target=1101 produced the same first-batch result and hash.
 - 2026-12-17: Rebuilt all focused asteroid/migration Debug targets; Debug focused
  CTest orbit rules, asteroid generation and mining-state passed 3/3, and the
  100k scale test passed 1/1 in 40.60s. Release configure/build of migration,
  asteroid CLI, and four focused test targets completed; the shell output was
   truncated during chained Release CTest, so no Release test result is claimed
   from that command yet. `bash -n tests/rebuild-dev-db.sh` and `git diff
   --check` exited 0.

- 2026-12-17: The first live apply attempt failed closed before persistence:
  the installed Hisha transaction parser rejected a `WITH` CTE. Replaced that
  transactional source revalidation query with equivalent nested SELECTs.
- 2026-12-17: The opt-in live harness then passed approval/seed/policy
  negatives, altered V010/V011 identity refusals, injected transaction rollback,
  concurrent apply serialization, interruption/resume, uncertain-commit
  reconciliation, concurrent depletion, and due/idempotent respawn. V012
  MariaDB negative constraint probes rejected duplicate natural key, missing
  host FK, invalid zone, and negative runtime quantity; each probe rolled back.
- 2026-12-17: Asteroid completion advanced through all 1,101 systems using
  preview-approved 64-system batches. A read-only post-apply check reported
  1,101 completions, 1,698 fields, 7,371 pockets, 51,031 nodes and 51,031
  runtime rows; 0 missing runtime rows, 0 invalid field counts, and 0 invalid
  runtime rows. The live projection check returned finite positions at game
  times 0, 64,326,180,000,000 microseconds (2y+14d+23m), and INT64_MAX.
- 2026-12-17: `tests/live-db-comparison-dump.sh` now includes normalized
  immutable asteroid run/batch/completion/field/pocket/node content and row
  counts while excluding mutable runtime state. Current pre-rebuild canonical
  dump hash is `e58a5d2022b6e23da941154ff64a90fea185ad8c10918172c0c01c4ea104717c`
  (271,924 lines); the earlier preflight dump is still available at
  `/tmp/opencode/k14-preflight-normalized-dump.txt`.
- 2026-12-17: Captured full CTest reruns: Debug 25/25 passed in 89.25 s and
  Release 25/25 passed in 13.26 s. Added permanent server-loader fixtures for
  planetless/no-asteroid-row loading and resolved/unresolved binary hosts;
  focused Debug and Release server-orbit tests then passed 1/1 each.
- 2026-12-17: Extended the read-only live acceptance mode to temporarily
  deplete a representative node inside a transaction, verify finite bounded
  position projection, roll back, and confirm exact runtime-state restoration.
  The opt-in target rebuilt successfully and the full read-only acceptance
  exited 0 with all count, invariant, projection, rollback, FK and CHECK probes
  passing. Debug CMake was returned to `KEPLER_ENABLE_ASTEROID_DB_TESTS=OFF`.
- 2026-12-17: Before the authorized clean rebuild, retained the full current
  scientific dump as `evidence/pre-rebuild-canonical-dump.txt.gz` (compressed
  file SHA-256 `8f083f9fd4fa090ecb6b651613b425dede1a7c1347107ac4142ebd0f8a4a097d`;
  uncompressed dump SHA-256
  `e58a5d2022b6e23da941154ff64a90fea185ad8c10918172c0c01c4ea104717c`).
  Direct section comparison against the preflight baseline found 27 prior
  scientific sections byte-identical; only expected migration/run/count
  sections differ due V012 and the asteroid generator ledger.
  `pre-rebuild-database-metrics.txt` records observed/synthetic outcomes,
  host modes, field/pocket/node distributions, 18 batches and table storage.
- 2026-12-17: First independent clean target-1,101 rebuild exited 0 and
  completed the full observed→V010/V011→asteroid pipeline in 188 seconds.
  `/usr/bin/time -v` measured 3:07.91 wall time and 88,880 KiB maximum RSS.
  The rebuilt full normalized dump (93,263,787 bytes) is byte-identical to the
  pre-rebuild dump, SHA-256
  `e58a5d2022b6e23da941154ff64a90fea185ad8c10918172c0c01c4ea104717c`.
  Rebuilt asteroid run: 1,101 completions, 1,698 fields, 7,371 pockets,
  51,031 nodes/runtime rows, 18 batches. Read-only existing-data acceptance
  exited 0 after rebuilding. Detailed SQL distributions/resource summaries,
  table allocation and indexed EXPLAIN output are in
  `evidence/rebuild-1-database-metrics.txt`.
- 2026-12-17: The clean target-101 baseline rebuild exited 0 in 23 seconds
  (23.20 seconds measured wall time; maximum RSS 88,992 KiB). It rebuilt only
  the 101 observed systems, with no V010, synthetic-population or synthetic-moon
  rows, and retained the expected 933 bodies, 828 orbits and 7,679 observations.
  Asteroid stage completed 101 systems, 108 fields, 482 pockets and 3,431
  nodes/runtime rows in two batches. Existing-data read-only acceptance exited
  0; exact counts/outcomes are recorded in
  `evidence/rebuild-101-database-metrics.txt`.
- 2026-12-17: Production CLI wrong-seed and wrong-policy apply attempts against
  the completed target-1,101 run each exited 5 before writes. The seed mismatch
  failed the fresh-preview approval-hash check; the changed policy was refused
  as an orphan, non-adoptable asteroid generation run. A subsequent production
  preview still reported complete/idempotent through ordinal 1,101.
- 2026-12-17: Second independent target-1,101 clean rebuild exited 0 in 182
  seconds (3:02.49 measured wall time; max RSS 89,028 KiB). Its 93,263,787-byte
  canonical dump SHA-256 matched rebuild 1, the pre-rebuild dump and retained
  compressed artifacts; representative position output was byte-identical.
  Final state is target 1,101 with the full immutable asteroid ledger.
- 2026-12-17: Final Debug and Release full builds both exited 0. Final full
  CTest results were Debug 25/25 in 89.15 seconds and Release 25/25 in 13.82
  seconds. Script syntax, `git diff --check`, cached diff check and assignment
  credential-pattern scan all passed. Porcelain status, tracked diff list and
  new-path comparison are retained under `evidence/`; no staged changes or
  remaining test/rebuild processes were observed.

## Blockers

- None established. The clean rebuild is destructive to the existing pre-LIVE
  `kepler1007` database but is explicitly authorized by REQ-014-009 after
  validating the script's pinned-input and loopback target guards. Do not
  affect any other database.

## Next checkpoint

No further engineering action is authorized or required. **STOP — AWAITING
OWNER REVIEW.**

## Owner acceptance addendum — 2026-12-18

The owner accepted K1007-014 on 2026-12-18 (acceptance communicated by the
owner in the follow-up instruction). This closes the owner-review gate. The
previous PASS verdict, requirement register, test results, rebuild comparisons,
database acceptance and evidence remain unchanged; this addendum records
acceptance only. No further K1007-014 implementation, Git staging or commit is
authorized by acceptance.
