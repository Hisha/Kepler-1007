# K1007-003 — Live acceptance suite run evidence (Phase B resume)

Date: 2026-12-14. Target: development database `kepler1007` (owner
correction 2026-12-14; credentials from `.local/database.env` only,
values never displayed or recorded). Authorization: CP3-resume per
`assignment-progress.md` "Decisions and approvals".

## Final result

- Binary: `build/test-db/tests/kepler_schema_live_integration`
  (gated configure `-DKEPLER_ENABLE_SCHEMA_TESTS=ON`).
- Command: env sourced from `.local/database.env`;
  `timeout --kill-after=5s 300s ./build/test-db/tests/kepler_schema_live_integration`.
- **Exit 0 — 190 checks, 0 failures.**
- Full transcript: `evidence/live-run-6-transcript.log` (compact by
  design: named lines print only for failures and diagnostics; any
  failing check prints `FAIL: <case name>` — none occurred).
- Independent post-run residue verification (mariadb client, env-sourced
  credentials): connected as `kepler1007_app@127.0.0.1`; all 10 data
  tables = 0 rows; seeds intact (`game_constants`=12, `body_types`=5);
  `schema_migrations`=3; 0 leftover `K1007-TEST-*` keys in systems,
  catalog_sources, generation_runs, catalog_observations.

## Run progression and root-cause fixes (no assertion weakened)

| Run | Result | Diagnosis → fix |
|---|---|---|
| run-2 | 1 failure (N25 seed 1062) | Catalog INSERT malformed (5 placeholders/6 params) → `VALUES (?,?,?,?,?,?)` |
| run-3 | 1 failure (busy prepare) | Unconsumed lock-query result set left backend busy → fully consume result sets via `next()` loops before next prepare/commit (same pattern `UniverseStore` uses) |
| run-4 | 185 checks, 8 failures | (a) native-code vs SQLSTATE dual-match for CHECK violations (23000 + native 4025); (b) N6 valid estimated-position insert placeholder/param mismatch + int64→double positions; (c) `CHECK_MSG` unsequenced evaluation → do-block; (d) N16: accept native 1364 (`ER_NO_DEFAULT_FOR_FIELD` under `STRICT_TRANS_TABLES`) — owner criterion is only "insert attempt fails on NOT NULL"; (e) unique designations `V-P-*`/`N-P-*`/`T-P-*` for the unique index `uq_bodies_system_designation`; (f) cleanup rewritten children-before-parents, all scoped `K1007-TEST-%`; (g) unscoped clock DELETE → `WHERE clock_id = 1`; (h) N12 fixture self-cleans its planted cyclic orbits after the CycleDetected check so the final integrity sweep stays universal |
| run-5 | 10 failures | Instrumentation decisive: B-threads failed instantly with `transaction begin failed: ... Connection is invalid, busy, or already has a transaction` |
| run-6 | **190 checks, 0 failures** | Thread-affinity fix below |

### Provider thread-affinity finding (root cause of run-5)

A connection is bound to its creating thread: using it from another
thread fails at transaction begin with `ErrorCode::InvalidState` (no
SQLSTATE, native 0). This matches the SDK recipes ("connections are not
concurrent-use objects"; a leased connection must not be shared across
threads). The harness previously created the secondary connection on the
main thread and used it from worker threads (N25 B/B2 threads, P17
writer A).

Fix (harness-only, no production code changed): every worker thread
creates its OWN connection inside the thread via
`factory->connect(options, limits, credentials)`, uses it exclusively,
and closes it before the thread exits. `factory->connect()` calls are
staggered (bounded 15 s wait for writer A's connection before writer B
connects) because factory thread-safety is not a published provider
contract. The stale shared-secondary path was removed entirely.

Run-6 diagnostics confirm the intended semantics:
- N25 phase 1: B blocked behind A's system-row lock, then rejected
  against the committed state — `success=0 rolled_back=1 violations=1
  error='pending hierarchy change violates orbital rules'`; no residue.
- N25 phase 2: B's valid moon insert succeeded after A committed —
  `success=1 rolled_back=0`.
- P17: both dedicated-connection writers committed (`success=1` each);
  final planet count 12; 13th rejected; over-limit state never queryable.

## Per-case acceptance register (all PASS)

Coverage sources: live suite run-6 (190 checks, 0 failures),
deterministic suite `kepler_validation_orbit_rules` (127 checks, 0
failures, Debug + Release), guard-negative runs below, build/provenance
and hygiene checks.

| Case | Coverage | Result |
|---|---|---|
| P1 | live: migrations apply cleanly; 3 history rows | PASS |
| P2 | live: re-run is a no-op (all skipped, nothing applied) | PASS |
| P3 | live: single-star round trip without loss | PASS |
| P4 | live: binary hierarchy shape BC(root) ← {A,B,c,Field-1}; c ← c-I | PASS |
| P5 | live: planet b elements round-trip exactly (DOUBLE exactness) | PASS |
| P6 | live: clock advance → persist → reload; monotonic; epoch unchanged | PASS |
| P7 | live: optimistic-concurrency conflict → 0 affected rows | PASS |
| P8 | live: reported observation unit/uncertainty/quality round trip | PASS |
| P9 | live: three provenance shapes queryably distinct | PASS |
| P10 | live: duplicate (generator, version, seed) rejected | PASS |
| P11 | live: seed counts 12 game_constants / 5 body_types | PASS |
| P12 | live: second is_origin system rejected (generated-column UNIQUE) | PASS |
| P13 | Debug + Release default suites 5/5 each; provenance: SDK libs from `~/.local/hisha-sdk/0.2.1-mariadb`, `libmariadb.so` from `~/.local/mariadb-connector-c/3.4.11`; deterministic test links SDK abstraction libs only (no MariaDB provider/connector) | PASS |
| P14 | credential scan of all sources/evidence/transcripts: 0 hits | PASS |
| P15 | live: corrected binary fixture, 7 epochs, 5 checks incl. antipodality ≤ 1e-9 (owner decision) | PASS |
| P16 | live: unknown/not_reported preserved as NULL, distinct from reported | PASS |
| P17 | live: two concurrent valid writers (per-thread connections) serialize; 12 planets committed; 13th rejected | PASS |
| N1 | live: duplicate internal_designation rejected (23000/1062) | PASS |
| N2 | live: duplicate (source_key, catalog_version) rejected | PASS |
| N3 | live: self-parenting orbit rejected | PASS |
| N4 | live: element range violations, one insert per violation | PASS |
| N5 | live: quality mismatches rejected | PASS |
| N6 | live: position-quality violations rejected; valid estimated-position insert accepted | PASS |
| N7 | live: reported with both or neither value rejected | PASS |
| N8 | live: provenance shape violations rejected | PASS |
| N9 | live: orbit for nonexistent body/parent; orphan body rejected | PASS |
| N10 | live: deleting a parent with orbiting children RESTRICTED | PASS |
| N11 | live: cross-system parent rejected with diagnostic | PASS |
| N12 | live: cycle via ancestor re-entry detected (fixture self-cleans planted orbits) | PASS |
| N13 | live: type-matrix violations, each rejected | PASS |
| N14 | live: planet with no orbit row rejected by locked-view validation | PASS |
| N15 | live: 12 planets committed; 13th rejected (count limit) | PASS |
| N16 | live: incomplete orbit row (NOT NULL omitted) fails — native 1364 under STRICT_TRANS_TABLES accepted per owner criterion "insert attempt fails on NOT NULL" | PASS |
| N17 | live: second clock row rejected (PK/singleton CHECK) | PASS |
| N18 | live: negative elapsed rejected | PASS |
| N19 | deterministic FakeConnection harness only (tampered file → hard fail, fail closed; never against the persistent dev schema) | PASS |
| N20 | deterministic FakeConnection harness only (partial-migration failure/recovery; never against the persistent dev schema) | PASS |
| N21 | guard: any configured name other than `kepler1007` refused before any I/O (inverted per owner correction) | PASS (see below) |
| N22 | guard: missing env → refuse, name variables only, no I/O | PASS (see below) |
| N23 | residue: in-suite cleanup verification + independent post-run queries (0 data rows; seeds/history intact; 0 `K1007-TEST-*` keys) | PASS |
| N24 | live: unknown/not_reported with a value populated rejected | PASS |
| N25 | live: owner-adjudicated two-phase valid-writer scenario (see diagnostics above) | PASS |

## Guard negatives (re-demonstrated on the final binary, no I/O)

- Missing env: exit 1, `missing required environment variable(s):
  KEPLER_DB_HOST KEPLER_DB_PORT KEPLER_DB_NAME KEPLER_DB_USER
  KEPLER_DB_PASSWORD KEPLER_DB_CA_FILE` + `refusing to run (no I/O
  performed)`.
- `KEPLER_DB_NAME=some_other_db` (dummy other vars): exit 1,
  `refusing to run against database 'some_other_db'; the only permitted
  target is 'kepler1007'` — before any I/O.

## Regressions after final source state

- Debug: build clean; ctest **5/5** (incl. `kepler_negative_package_discovery`,
  `kepler_validation_orbit_rules` 127 checks).
- Release: build clean; ctest **5/5**.
- Default test lists contain exactly 5 tests; `schema-live` NOT registered.
- No `KEPLER_*` env vars set during default runs (DB-free).
- T6 `kepler_live_db_acceptance` in `build/live-db`: **PASS**
  (expects `database=kepler1007`).
- `git diff --check` clean; no trailing whitespace; all new/modified
  source files end with a single newline (one defect found and fixed:
  `src/db/db_cell.hpp` missing final newline; all configs rebuilt and
  re-verified afterwards); credential-value scan: 0 hits.
