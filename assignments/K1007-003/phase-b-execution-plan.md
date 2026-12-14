# K1007-003 Phase B — Execution Plan

> **AMENDED 2026-12-14 (owner correction — authoritative):** `kepler1007` IS
> the development database and the single live target. There is no
> `kepler1007_test` database, no separate test account, and no
> `.local/database-test.env` — **D9 and C2 are void**. The production-apply
> approval gates (**D10**, former Checkpoint 5) are obsolete: applying the
> approved V001–V003 to `kepler1007` via `kepler1007-schema-migrate` is an
> authorized step. Destructive migration cases (N19/N20-class: checksum
> tamper, partial failure, table drops) run only through the deterministic
> FakeConnection harness, never against the persistent dev schema; no other
> database may be created without explicit owner approval. Sections marked
> SUPERSEDED below are retained for historical record only. Everything else
> — the approved 13-table schema, runner semantics (§5), locking protocol
> (§6), P15 tolerances (§7), the full P1–P17/N1–N25 matrix (§8), K1007-001/002
> preservation (§9), migration safety, credential protection, and repository
> restrictions — remains in force. See `assignment.md` "Owner correction".

Date: 2026-12-14. Author: OpenCode agent (Phase B planning).
Original planning authorization: preparing the exact Phase B execution plan
only. No NASA import, no generator, no orbital engine, no gameplay systems,
no staging/commits, no K1007-004 work.

Basis: `phase-a-proposal.md` Revision 2 (accepted by the owner 2026-12-14 as
the basis for Phase B planning, including corrections R01–R06),
`assignment.md`, and the installed HishaFramework 0.2.1-mariadb SDK.

---

## 1. Owner decisions D1–D14 — status and resolution

The owner accepted "the revised astronomical database architecture … including
corrections R01–R06" as the basis for Phase B planning. That acceptance covers
the **design**. It does **not** cover provisioning, permissions, or production
DDL, which the current authorization explicitly excludes. No decision is marked
approved unless the owner says so; the statuses below are presented for the
owner to confirm or revise in this review.
*(Historical as of the 2026-12-14 owner correction: CP1–CP2 were subsequently
authorized, and the correction then authorized the dev-DB live testing and
migration apply; D9/D10/C2 are void — see §1.2.)*

### 1.1 Design decisions — proposed as ACCEPTED via the architecture acceptance
*(confirm here; any of these can still be changed before implementation starts)*

| ID | Decision (proposal §16) | Plan treatment |
|---|---|---|
| D1 | 13-table schema (§5) + conventions (§3) | Accepted-basis; implemented exactly as specified in Revision 2 |
| D2 | SI units; conversions at ingest | Accepted-basis |
| D3 | µs BIGINT clock, singleton row, optimistic-concurrency persistence | Accepted-basis |
| D4 | Single global frame `kepler1007-inertial`; per-row column + CHECK; partial/unknown position rules | Accepted-basis |
| D5 | Single star = root (no barycenter); binary = barycenter root; positions computed, not stored; planet–moon barycenter deferred | Accepted-basis |
| D6 | Per-orbit `mu_m3_s2` + `mu_source` + documented derivations (§6.4); G in `game_constants` | Accepted-basis |
| D7 | App-layer validation mandatory, executed inside transactions with deterministic row locking (§6.6); optional same-system DB trigger | Accepted-basis. **Open sub-choice:** whether to also implement the optional same-system trigger in v1. Plan default: **do not implement the trigger in v1** (app validation + locking is tested and sufficient; the trigger adds a second enforcement path to test for no new safety). Owner may opt in |
| D8 | Deletion: app-orchestrated leaf-first; parent RESTRICT; cascade behavior verified empirically in the test DB | Accepted-basis; no deletion API in Phase B, only the documented contract + cascade verification |
| D11 | EAV `catalog_observations` with `value_status`; `catalog_sources` one row per release | Accepted-basis |
| D12 | `membership_status` ENUM on `systems`; manifest table deferred | Accepted-basis |
| D13 | ascii/`ascii_bin` for keys/codes; utf8mb4 default for names | Accepted-basis |
| D14 | File layout: `migrations/` at repo root, `src/db/`, CTest names `kepler_validation_orbit_rules` / `kepler_schema_live_integration`, option `KEPLER_ENABLE_SCHEMA_TESTS` | Accepted-basis; used verbatim in §3 below |

### 1.2 Decisions that remain UNRESOLVED and block specific checkpoints

**SUPERSEDED 2026-12-14 by the owner correction (see header):** D9 and C2 are
void (no isolated test DB exists or is needed; `kepler1007` is the dev
database); D10 is void (no separate production-apply gate — the approved
migration applies to `kepler1007` directly through
`kepler1007-schema-migrate`). The original table is retained below for the
historical record.

| ID | Decision | Why unresolved | Blocks |
|---|---|---|---|
| **D9** *(void)* | Isolated test DB provisioning: `CREATE DATABASE kepler1007_test` + `kepler1007_test_app@127.0.0.1` with rights **only** on that database, `REQUIRE SSL`, disposable; the approval must explicitly pre-authorize table drops in `kepler1007_test` for test cleanup | Provisioning and privilege changes are outside the current authorization ("no database creation or modification", "no database privilege changes"). Default executor: **the owner**, using an admin account; agent execution only if the owner explicitly authorizes it in the D9 approval text | Checkpoint 3 |
| **D10** *(void)* | Production migration account for `kepler1007`. `kepler1007_app` has **no DDL rights** (proposal §2.4). Options: **(a)** owner grants temporary DDL (CREATE, ALTER, INDEX, DROP, REFERENCES) on `kepler1007.*` for the apply, then revokes; **(b)** owner creates a separate one-time migration account. Recommendation: (a) with revoke, plus the pre-apply backup | Same authorization boundary; any grant/revoke is an owner privilege action | Checkpoint 5 |

Additional confirmation requested with this review (small, listed so nothing is
assumed silently):

- **C1 — seed tables in production.** The approved design seeds
  `game_constants` (12 rows) and `body_types` (5 rows) inside the migrations.
  Production will therefore contain **zero fixture rows but 17 seeded/history
  rows** (`schema_migrations` 3, `game_constants` 12, `body_types` 5). Proposal
  §12(iii) said "zero rows in every table"; this plan sharpens that to: zero
  rows in the 10 data tables (`systems`, `celestial_bodies`, `orbits`,
  `catalog_observations`, `body_provenance`, `generation_runs`,
  `catalog_sources`, `system_catalog_ids`, `asteroid_field_properties`,
  `simulation_clock`), with only the designed seed/history rows elsewhere.
  Confirm this is the intended "absence of synthetic test data" criterion.
  *(Still in force after the correction: after cleanup, the dev database must
  show exactly these seed/history rows and zero fixture rows.)*
- **C2 — test-DB credential file.** *(VOID per the owner correction: there is
  no `.local/database-test.env`. The live suite sources the existing
  `.local/database.env` (`KEPLER_DB_*`) — never read, displayed, or copied by
  the agent.)* Test credentials live in a new
  `.local/database-test.env` (never read/displayed by the agent; sourced into
  the environment only, exactly like the production `.local/database.env`
  pattern). Confirm the location convention with the D9 approval.

---

## 2. The 13 tables and the V001–V003 migration sequence

### 2.1 Tables (proposal §5; exact columns/constraints as specified there)

| # | Table | Defined in | Role |
|---|---|---|---|
| 1 | `schema_migrations` | runner bootstrap (§5.1) | versioned history; runner-managed |
| 2 | `game_constants` | V001 (§5.12) | SI constants lookup, idempotent seeds |
| 3 | `catalog_sources` | V001 (§5.13) | catalog identity per release; UNIQUE(source_key, catalog_version) |
| 4 | `generation_runs` | V001 (§5.10) | generation metadata; UNIQUE(generator_key, generator_version, seed) |
| 5 | `body_types` | V002 (§5.4) | type lookup, idempotent seeds (star/planet/moon/barycenter/asteroid_field) |
| 6 | `systems` | V002 (§5.2) | identity, position, frame, membership; single-origin generated-column UNIQUE |
| 7 | `system_catalog_ids` | V002 (§5.3) | external IDs; UNIQUE(source_id, external_catalog_id) |
| 8 | `celestial_bodies` | V002 (§5.5) | all objects; quality-flagged physical values |
| 9 | `asteroid_field_properties` | V002 (§5.6) | 1:1 extent/density (PK = FK) |
| 10 | `catalog_observations` | V003 (§5.8) | immutable EAV facts; `value_status` + `ck_obs_value_shape` |
| 11 | `orbits` | V003 (§5.7) | complete game-ready Keplerian elements; hierarchy edge |
| 12 | `body_provenance` | V003 (§5.9) | 1:1 origin record; shape CHECKs; UNIQUE(generation_run_id, body_seed) |
| 13 | `simulation_clock` | V003 (§5.11) | singleton clock contract; CHECK(clock_id = 1) |

### 2.2 Migration dependency graph (why this order)

```
V001: game_constants, catalog_sources, generation_runs        (no FK deps)
        │ catalog_sources ─────────────┐ generation_runs ─────┐
V002: body_types, systems,             │                      │
      system_catalog_ids (→systems,    │                      │
        →catalog_sources),             │                      │
      celestial_bodies (→systems,      │                      │
        →body_types),                  │                      │
      asteroid_field_properties (→celestial_bodies)
V003: catalog_observations (→catalog_sources, →systems,       │
        →celestial_bodies),                                    │
      orbits (→celestial_bodies ×2, →catalog_observations),    │
      body_provenance (→celestial_bodies, →catalog_sources, ←──┘
        →generation_runs),
      simulation_clock                                (no FK deps)
```

`schema_migrations` is created by the runner with `CREATE TABLE IF NOT EXISTS`
before any file applies. Within each file, tables are created before the tables
that reference them. No procedural SQL; seeds are plain
`INSERT ... ON DUPLICATE KEY UPDATE`.

### 2.3 Migration files (exact, proposal §10.1)

- `migrations/V001__foundation.sql` — `game_constants` (+12 idempotent seed
  rows), `catalog_sources`, `generation_runs`.
- `migrations/V002__bodies_and_orbits_core.sql` — `body_types` (+5 idempotent
  seed rows), `systems`, `system_catalog_ids`, `celestial_bodies`,
  `asteroid_field_properties`.
- `migrations/V003__provenance_and_clock.sql` — `catalog_observations`,
  `orbits`, `body_provenance`, `simulation_clock`.

All tables: `ENGINE=InnoDB`, table charset utf8mb4 (server default collation
`utf8mb4_uca1400_ai_ci`); key/code VARCHAR columns
`CHARACTER SET ascii COLLATE ascii_bin`; names use the table default; IDs
`BIGINT UNSIGNED AUTO_INCREMENT`; timestamps UTC `DATETIME(6)`; all names
lowercase.

---

## 3. Exact files to create or modify

### 3.1 Create (production code)

| File | Content |
|---|---|
| `migrations/V001__foundation.sql` | §2.3 |
| `migrations/V002__bodies_and_orbits_core.sql` | §2.3 |
| `migrations/V003__provenance_and_clock.sql` | §2.3 |
| `src/db/db_config.hpp` | `KEPLER_DB_*` / `KEPLER_TEST_DB_*` environment config parsing (names only; secrets via `ICredentialSource`/`SecretValue`; K1007-002 pattern; error reporting names variables, never values) |
| `src/db/migration_runner.hpp/.cpp` | Runner per §5 of this plan: bootstrap, ordering, SHA-256 checksums, history, fail-closed tamper detection, failure reporting; contains **no** DROP/DELETE/TRUNCATE statements |
| `src/db/orbit_rules.hpp/.cpp` | Pure, DB-independent validation: element ranges + canonicalization, type matrix (§6.2), root rule, cycle detection on an in-memory graph, same-system check given system IDs, per-system count limits (0–12 planets / 0–20 moons / 0–15 fields) with the limits as explicit parameters |
| `src/db/universe_store.hpp/.cpp` | Minimal DAO over `IConnection`: `save_system()` (transactional, §6.6 locking protocol), `load_system_graph()`, `record_observation()`, `load_observations()`, `clock_load()/clock_advance_and_persist()` (optimistic concurrency); prepared statements with typed parameters; every SDK result checked |
| `src/db/schema_migrate_tool.cpp` | Executable `kepler1007-schema-migrate`: applies migrations to the env-named database; refuses to run without complete env; used for the owner-gated production apply and by integration tests against the test DB |

### 3.2 Create (tests)

| File | Content |
|---|---|
| `tests/test_orbit_rules.cpp` | Deterministic unit tests of `orbit_rules` — no database, no env; always registered; CTest name `kepler_validation_orbit_rules` |
| `tests/test_schema_live.cpp` | Opt-in isolated-DB integration tests (migrations, fixtures §6.7, hierarchy reconstruction, binary verification §7, negative cases §8, concurrency §6.6, cleanup + residue proof); CTest name `kepler_schema_live_integration`; registered only with `KEPLER_ENABLE_SCHEMA_TESTS=ON`; LABELS `"schema-live"`; refuses to run unless `KEPLER_TEST_DB_*` is complete **and** `KEPLER_TEST_DB_NAME` ≠ `kepler1007` (hard guard, before any I/O) |

### 3.3 Modify (build wiring only)

| File | Change |
|---|---|
| `CMakeLists.txt` (root) | Add `option(KEPLER_ENABLE_SCHEMA_TESTS ... OFF)`; nothing else changes |
| `src/CMakeLists.txt` | Add `kepler1007-schema-migrate` target (links `HishaFramework::DatabaseHost` + `HishaFramework::MariaDB`) |
| `tests/CMakeLists.txt` | Add `kepler_validation_orbit_rules` (always) and, under the option, `kepler_schema_live_integration` with explicit `TIMEOUT` |

### 3.4 Explicitly NOT modified

`src/main.cpp`, `src/db_connect.cpp`, all existing test sources and their CTest
registrations (T1–T4, T6), `.gitignore` (verify only; `build/`, `.local/`,
`sessions/` already ignored), prior assignment directories, SDK installations,
`.local/database.env`. No CMake prefix path is hardcoded anywhere.

### 3.5 Evidence directory (later, during Checkpoints 3–6)

`assignments/K1007-003/evidence/` — transcripts, query outcomes, row counts,
hygiene scans. Created only when there is evidence to record.

---

## 4. Isolated test database: provisioning and permissions (D9)

> **OBSOLETE per the owner correction 2026-12-14.** There is no isolated test
> database. The live suite targets the development database `kepler1007` using
> `.local/database.env` (`KEPLER_DB_*`); the test binary refuses any
> configured or connected database name other than `kepler1007`. No database
> creation, no new accounts, and no privilege changes are authorized or
> needed. Destructive migration cases run through the deterministic
> FakeConnection harness instead. The provisioning text below is retained for
> the historical record only.

**All of the following requires explicit owner approval first; nothing is
executed by the agent under the current authorization.** Default executor for
every statement below: **the owner** with an admin account. Agent execution of
any of them requires explicit authorization in the approval text.

### 4.1 Provisioning SQL (owner-executed, after approval)

```sql
CREATE DATABASE kepler1007_test CHARACTER SET utf8mb4;
CREATE USER 'kepler1007_test_app'@'127.0.0.1' IDENTIFIED BY '<owner-chosen-secret>' REQUIRE SSL;
GRANT ALL PRIVILEGES ON kepler1007_test.* TO 'kepler1007_test_app'@'127.0.0.1';
FLUSH PRIVILEGES;
```

Scope guarantees: no global privileges, no `GRANT OPTION`, no access to
`kepler1007` or any other schema; TLS mandatory (matches server
`require_secure_transport=ON`).

### 4.2 What the D9 approval must state explicitly

1. Creation of database `kepler1007_test` and user `kepler1007_test_app@127.0.0.1`.
2. Rights **only** on `kepler1007_test` (the list above), `REQUIRE SSL`.
3. **Pre-authorized destructive actions, scoped to `kepler1007_test` only:**
   table drops during test cleanup, and any re-provisioning the owner chooses.
   These never extend to `kepler1007` or any other schema; the test binary
   re-verifies the connected database name against the guard before every
   destructive statement.
4. Executor: owner (default) or named agent.
5. Test credential storage location: `.local/database-test.env` (confirmation
   item C2, §1.2) — never read or displayed by the agent; sourced into the
   environment only.

### 4.3 Actions requiring separate owner execution/authorization

| Action | Executor | Authorization |
|---|---|---|
| Create `kepler1007_test` + user + grants | owner | D9 approval |
| Drop game tables in `kepler1007_test` (test cleanup) | test binary | D9 approval (pre-authorized there, scoped) |
| Drop/restore the whole `kepler1007_test` database | owner | separate explicit authorization |
| Any DDL/DML on `kepler1007` | — | D10 + Checkpoint 5 approval only |
| Any privilege change of any kind | owner | separate explicit approval |

---

## 5. Migration runner behavior

Implementation of `src/db/migration_runner.cpp` + `kepler1007-schema-migrate`,
per proposal §10:

1. **Bootstrap:** `CREATE TABLE IF NOT EXISTS schema_migrations (...)` —
   idempotent, runner-managed, never described by a V-file.
2. **Version tracking:** parse `V(\d{3})__name.sql` → integer version; file
   name and SHA-256 checksum recorded in `schema_migrations` with
   `applied_at` (UTC) and `applied_by` = `kepler1007-schema-migrate/<tool
   version>`.
3. **Ordering/repeatability:** files applied strictly in version order; for
   each file — not applied → apply, then insert history row; applied with the
   same checksum → skip; applied with a different checksum → **hard fail**
   (tampered/edited migration; editing an applied file is forbidden).
   After a successful apply, re-running is a verified no-op (case P2).
4. **Execution mechanics:** statements executed one at a time; the runner
   splits on `;` boundaries; no procedural SQL in migration files.
5. **Partial-failure handling:** on any statement failure — stop immediately,
   report version + statement number + SQLSTATE + message (no credentials),
   leave the database in its partial state, exit non-zero. **No automatic
   rollback** (MariaDB DDL implicitly commits and is non-transactional;
   `log_bin=OFF` means no point-in-time recovery).
6. **Non-destructive by construction:** the runner source contains no
   `DROP`, `DELETE`, or `TRUNCATE` statements — verified by code review and
   asserted by a unit test that scans the migration files and runner source
   for those keywords (fails closed if ever introduced).
7. **Recovery (runbook; never automatic):**
   a. **Forward-fix** (default): ship V00n+1 completing/repairing the schema.
   b. **Backup + restore:** restore overwrites post-backup state — destructive,
      requires separate explicit owner authorization for that specific restore.
   c. **Drop partial tables + re-run from V001:** destructive even on a
      verifiably empty database — requires separate explicit owner
      authorization. A general "proceed" approval covers neither (b) nor (c).

---

## 6. Transaction and locking behavior for hierarchy modifications

### 6.1 Protocol (proposal §6.6 — implemented in `universe_store`)

Every hierarchy-mutating write (orbit insert/update/delete; body insert whose
type affects root/count rules; deletion per the §5.14 contract) runs inside
one explicit transaction and acquires locks in a fixed order **before**
validating:

1. `SELECT system_id FROM systems WHERE system_id IN (:affected_systems)
   ORDER BY system_id FOR UPDATE` — serializes all hierarchy writes within
   each affected system (cycles, same-system checks, count invariants).
2. Lock the involved `celestial_bodies` rows (body, proposed parent, and
   ancestors walked for cycle checks) in ascending `body_id` order
   `FOR UPDATE` — fixed order prevents lock-order deadlocks.
3. Run the pure `orbit_rules` validator against the locked view; on success
   write; `COMMIT`.
4. Deadlock/lock-wait (SQLSTATE 40001 / ER 1213): bounded retry — max 3
   attempts with small backoff — then fail with a diagnostic (bounded and
   deterministic per AGENTS.md test-safety rules).

REPEATABLE-READ is the server default; `FOR UPDATE` reads see the latest
committed state, so validation never runs on a stale snapshot once locks are
held. SERIALIZABLE-wide transactions and `LOCK IN SHARE MODE` were considered
and rejected (proposal §6.6).

### 6.2 Concurrent-writer tests (in `test_schema_live.cpp`, two `IConnection`s)

Controlled interleaving, deterministic and bounded:

- **N25 — valid concurrent hierarchy modification** *(AMENDED per owner
  decision N25, 2026-12-14: the original "concurrent cycle attempt" literal is
  unreachable through the store API — cycle-forming links are rejected by
  app-layer validation before any lock is taken, so an invalid pending fixture
  can never reach the serialized critical section; cycles are structurally
  impossible via `universe_store` and are documented as such rather than
  manufactured with invalid fixtures. Direct-SQL cycle creation remains covered
  by N12's validator-level unit test.)*
  Two-phase scenario on two independent connections:
  - **Phase 1 (post-lock revalidation):** Session A takes the system-row lock
    in a raw transaction and inserts the 12th planet WITHOUT committing
    (uncommitted rows are invisible to Session B). Session B starts a valid
    planet insert via `universe_store::apply`; it blocks on the system-row lock
    (bounded ≤ 300 ms assertion, no hang). Session A commits. Session B
    proceeds, revalidates against the now-committed state, and is rejected
    with `PlanetCountExceeded` (13th planet). Assert: B's rejection is the
    validation diagnostic, not a lock timeout; planet count == 12; A's 12th
    planet committed; B left no residue.
  - **Phase 2 (serialization with success):** Session A holds the system-row
    lock in a raw transaction while inserting a valid moon; Session B's valid
    moon insert blocks; Session A commits; Session B then succeeds (moon count
    == 1 — the lock serializes rather than rejects valid writers).
  - Final SQL integrity sweep over all `K1007-TEST-%` systems: no cycle in any
    persisted orbit graph (ancestor-walk query), depth ≤ fixture depth.
- **P17 — concurrent valid writers + serialization.** Session 1 and Session 2
  each insert an orbit for a distinct new body in the same system with
  controlled overlap; both commit; final counts consistent. Then a third
  writer attempts the 13th planet while two others each add planets within the
  remaining budget, such that the system would exceed 12 if both passed; the
  count invariant holds after serialization (12 committed max, later insert
  rejected). Assert: no over-limit state ever queryable.
- Lock-wait timeout is set per session so a stuck interleave fails the test
  rather than hanging it; CTest carries an explicit `TIMEOUT`.

---

## 7. Binary-star verification with explicit numerical tolerances (P15)

### 7.1 Fixture and solver

- Fixture: proposal §14.2 `K1007-SAMPLE-B` binary (M_A = 2.18732e30 kg,
  M_B = 1.78962e30 kg, a_rel = 4.48794e11 m, e = 0.3, i = 0°, Ω = 0°,
  ω = 0°, M0_A = 0°, M0_B = 180°), read **from stored `orbits` rows only**.
  *(AMENDED per owner decision P15, 2026-12-14 — "Exact derivation + corrected
  geometry": the proposal-literal fixture is internally inconsistent — with
  M0_B = 180°, ω_A = 0°, ω_B = 0° the barycentric consistency (check 1) and
  period agreement (check 4) fail numerically. The stored fixture instead uses
  corrected geometry: ω_A = 180°, ω_B = 0°, M0_A = 0°, M0_B = 0°, e = 0.3, and
  stores FULL-PRECISION derived values computed in-test from the stored
  `game_constants` (M_A, M_B, G): a_rel = 448793612100.0 m, a_A ≈
  201956786898.068 m, a_B ≈ 246836825201.932 m, μ_A = G·M_B²/(M_A+M_B) ≈
  2.41874519586089e19, μ_B = G·M_A²/(M_A+M_B) ≈ 4.416158151369422e19. The
  corrected fixture was numerically verified in Python before writing the C++
  (checks 1/2/4/5 pass; antipodality passes; the proposal-literal fixture
  fails checks 4/5).)*
- Test-side Kepler solver (test code, not an orbital engine): solve
  `E − e·sin E = M` by Newton–Raphson, seed `E0 = M`, iterate until
  `|ΔE| < 1e-14 rad`, hard cap 50 iterations (non-convergence fails the test);
  then the standard ellipse→frame rotation using the stored elements. e = 0.3
  is well-conditioned; no special casing.
- Epochs (game-time offsets): **epoch, +P/8, +P/4, +P/2, +P, +2.37·P, +1000·P**,
  where `P = 2π·√(a_rel³/(G·M))` computed from the stored relative elements
  and the `game_constants` G.

### 7.2 Checks and tolerances

Characteristic scales for the fixture: a_A = 2.01957e11 m,
a_B = 2.46837e11 m, a_rel = 4.48794e11 m; moment scale
M_A·a_A ≈ 4.417e41 kg·m. DOUBLE has ~15–16 significant digits (ulp at
4.5e11 m ≈ 1e-4 m); tolerances below carry ≥1 order of margin over the
predicted round-off.

| # | Check | Tolerance |
|---|---|---|
| 1 | Barycentric consistency: ‖M_A·r_A + M_B·r_B‖ | ≤ 1e-9 × max(M_A·‖r_A‖, M_B·‖r_B‖) (relative) |
| 2 | Relative separation: \|‖r_A − r_B‖ − a_rel·(1 − e·cos E(t))\| | ≤ 1.0e-3 m (absolute) |
| 3 | Position antipodality: angle between unit vectors r̂_A(t) and r̂_B(t) | ≤ 1e-9 rad *(AMENDED per owner decision P15: replaces the original phase-opposition check on mean anomalies, which the corrected fixture does not satisfy — see §7.1 amendment)* |
| 4 | Period agreement: \|T_A − T_B\|/T and \|T_A − T_rel\|/T, with T = 2π·√(a_rel³/(G·M)) | ≤ 1e-12 (relative) |
| 5 | Periodicity: ‖r(t + k·P) − r(t)‖ per component, for every sampled k | ≤ 1e-10 × a_rel (≈ 44.9 m; ulp analysis at +1000·P predicts ≤ ~5 m) |

Every check runs at **all seven epochs**; any violation fails the test with
the epoch, check, measured value, and tolerance reported. These tolerances
validate the stored conventions and the mu derivations; they are not the
future game orbital engine.

---

## 8. Complete acceptance matrix (P1–P17, N1–N25)

Verification methods: **unit** = `kepler_validation_orbit_rules` (no DB, always
in Debug/Release CTest); **live** = `kepler_schema_live_integration` sections
(gated, Checkpoint 3); **build** = configure/build/ctest evidence;
**hygiene** = evidence scans. SQL-level cases are *actually rejected* against
real MariaDB — never assumed. Cases marked "unit + live" are exercised in both
wherever a DB round trip is meaningful.

### 8.1 Positive

| # | Case | Enforcement layer | Expected outcome | Verification method |
|---|---|---|---|---|
| P1 | V001–V003 apply cleanly to empty test DB; 3 history rows | SQL/runner | success; `schema_migrations` = 3 rows with correct names/checksums | live: migration section + history query |
| P2 | Migration re-run is a no-op | runner | second run: 0 statements executed, checksums match, exit 0 | live: run tool twice, compare |
| P3 | Single-star fixture stored/retrieved without loss | DAO | all elements, mu, epoch, qualities, provenance round-trip exactly | live: fixture section |
| P4 | Binary fixture hierarchy reconstructed | DAO | `BC(root) ← {A, B, c, Field-1}`, `c ← c-I`; types + 1:1 field props correct | live: fixture section |
| P5 | Orbit DOUBLE round-trip fidelity | DAO | bit-identical or documented tolerance; angles canonical | live: fixture section |
| P6 | Clock init → advance → persist → reload | DAO | monotonic elapsed; epoch unchanged | live: clock section |
| P7 | Clock optimistic-concurrency conflict | DAO | stale expected_old → 0 affected rows → reload path taken | live: clock section |
| P8 | Observation with unit/uncertainty/quality stored+retrieved | DAO | exact round trip | live: observation section |
| P9 | Generation run + body seeds; provenance shapes distinguishable | DAO | catalog/generated/manual rows queryably distinct | live: provenance section |
| P10 | Idempotent generation: same (generator, version, seed) | SQL UNIQUE | duplicate rejected; no duplicate bodies | live: provenance section |
| P11 | Seed rows idempotent across re-applies | SQL | constants/body_types counts unchanged after re-run | live: migration section |
| P12 | Second `is_origin=1` system rejected | SQL generated-column UNIQUE | rejected | live: systems section |
| P13 | Debug + Release full default suite passes; SDK/Connector resolve to installed prefixes | build | T1–T4 + rules test pass in both configs; `link.txt`/`ldd` show installed prefixes only | build evidence |
| P14 | No credentials in any log/output/artifact | hygiene | secret scan of captured output clean | hygiene scan over evidence |
| P15 | Binary convention verification, 7 epochs, §7 tolerances | test design | all 5 checks pass at all epochs *(AMENDED per owner decision P15: exact-derivation fixture + corrected geometry, check 3 = unit-vector antipodality ≤ 1e-9 — see §7 amendments)* | live: binary section |
| P16 | `unknown`/`not_reported` observations preserved as NULL, distinguishable from `reported` | DAO/SQL | NULL ≠ 0; three states round-trip distinctly | live: observation section |
| P17 | Concurrent hierarchy writers serialize; no cycle/cross-system/over-limit persisted | app validation + §6.6 locking | deterministic resolution; invariants hold | live: concurrency section (§6.2) |

### 8.2 Negative

| # | Case | Enforcement layer | Expected outcome | Verification method |
|---|---|---|---|---|
| N1 | Duplicate `internal_designation` | SQL UNIQUE | rejected | live |
| N2 | Duplicate (source_id, external_catalog_id) | SQL UNIQUE | rejected | live |
| N3 | Self-parenting orbit | SQL CHECK `ck_orbit_no_self` | rejected | live |
| N4 | Element range violations (e < 0 / ≥ 1; a ≤ 0; mu ≤ 0; epoch < 0; angle out of range) | SQL CHECKs | each rejected | live (one insert per violation) |
| N5 | Quality mismatch (measured+NULL / unknown+value) | SQL CHECK pairs | rejected | live |
| N6 | Position quality violations (§3.2) | SQL CHECKs | rejected | live |
| N7 | `value_status='reported'` with both or neither value | SQL CHECK `ck_obs_value_shape` | rejected | live |
| N8 | Provenance shape violations | SQL CHECKs | rejected | live |
| N9 | Orbit for nonexistent body/parent; orphan body | SQL FK | rejected | live |
| N10 | Delete parent with orbiting children | SQL FK RESTRICT | rejected | live |
| N11 | Cross-system parent | app validation | rejected with diagnostic | unit + live |
| N12 | Cycle via ancestor re-entry | app validation | rejected | unit + live |
| N13 | Type-matrix violations (moon→star, planet→moon, star→planet, barycenter with orbit, field→planet) | app validation | each rejected | unit + live |
| N14 | Root rule: planet with no orbit row | app validation | rejected | unit + live |
| N15 | Count limits: 13th planet / 21st moon / 16th field | app validation | rejected; boundary 12/20/15 accepted | unit + live |
| N16 | Partial (incomplete) orbit row | SQL NOT NULL | rejected | live |
| N17 | Second clock row (clock_id ≠ 1) | SQL CHECK/PK | rejected | live |
| N18 | Negative `elapsed_game_us` | SQL CHECK | rejected | live |
| N19 | Checksum tamper (applied file modified in a scratch copy) | runner | hard fail, fail-closed | live (scratch DB copy of history state) |
| N20 | Partial migration failure (deliberately broken variant file, bounded/deterministic) | runner | stop + report version/statement/SQLSTATE; DB inspectable; **no automatic recovery**; recovery only under §10.3 authorizations | live |
| N21 | Live test with `KEPLER_TEST_DB_NAME=kepler1007` | app guard | refuses before any I/O, exit non-zero | gated build run |
| N22 | Live test with missing env | app guard | refuses, names variables only | gated build run |
| N23 | No test residue: 0 game tables after cleanup; production still 0 tables until approved apply | verification | proven via information_schema | live + Checkpoint 6 evidence |
| N24 | `value_status='unknown'/'not_reported'` with a value populated | SQL CHECK | rejected | live |
| N25 | Valid concurrent hierarchy modification, two independent connections *(AMENDED per owner decision N25: replaces the unreachable concurrent-cycle literal — cycles are structurally impossible via the store API and are documented, not manufactured; direct-SQL cycles remain covered by N12)* | app validation + §6.6 locking | serialization exercised; post-lock revalidation rejects the over-limit writer with `PlanetCountExceeded`; valid serialized writer succeeds; no cycle persisted | live: concurrency section (§6.2, amended) |

Coverage check: P1–P17 (17) and N1–N25 (25) — complete, no case dropped.

---

## 9. Preservation of K1007-001/002 behavior and integration guarantees

- Existing targets/tests untouched: `kepler1007` (T1), `kepler_negative_host_failure`
  (T2), `kepler_negative_package_discovery` (T3, WILL_FAIL),
  `kepler_negative_database_configuration` (T4), opt-in `kepler_live_db_acceptance`
  (T6, `KEPLER_ENABLE_LIVE_DB_TESTS=ON`, `build/live-db` only). Definitions and
  registrations unchanged; default suites must still pass 4/4 + the new rules
  test in both Debug and Release.
- SDK consumed only via `find_package(HishaFramework 0.2 CONFIG REQUIRED
  COMPONENTS Core DatabaseHost MariaDB)` and `HishaFramework::` targets, with
  prefixes supplied on the command line only (`-DCMAKE_PREFIX_PATH=...`,
  `-DMariaDBConnectorC_ROOT=...`); no hardcoded paths; no `add_subdirectory`;
  Connector/C ≥ 3.4.11 from the installed prefix.
- TLS: all new connections use `TlsMode::VerifyIdentity` with the CA file,
  exactly as `db_connect.cpp` established.
- Credentials: environment → `ICredentialSource` → `SecretValue` only; never
  printed, logged, or written to artifacts; error messages use safe message +
  operation only; `.local/` never read/displayed.
- No framework auto-migration claims; migrations are application policy.
- Release-active checks only (no `assert`); explicit timeouts on all tests;
  bounded retries; no orphaned processes.

---

## 10. Checkpoints (implementation and verification, strictly separated)

### Checkpoint 1 — Implement migrations and database access code
**Inputs:** this plan approved; D1–D8/D11–D14 confirmed (§1.1); D7 trigger
sub-choice resolved.
**Work:** create the files of §3.1–§3.3 exactly. No database contact of any
kind.
**Exit evidence:** code complete; `git diff --check` clean; migration files
reviewed line-by-line against proposal §5; runner-source no-destructive-keyword
check passes.

### Checkpoint 2 — Build and run deterministic tests
**Work:** configure + build Debug and Release with the externally supplied
prefixes (same commands as K1007-002); run default CTest in both.
**Exit evidence:** builds exit 0; CTest **5/5 in Debug and 5/5 in Release**
(T1–T4 unchanged + `kepler_validation_orbit_rules`); `ctest -N` shows the
schema-live test is NOT registered by default; SDK/Connector origin verified
(link.txt/ldd); no DB touched (guard: no `KEPLER_*_DB_*` env in these runs).

### Checkpoint 3 — Live acceptance testing against the development database
**(Redefined 2026-12-14 per the owner correction; the original isolated-DB
gates — D9 provisioning, `.local/database-test.env` — are void.)**
**Inputs (hard gates):** owner correction received; `.local/database.env`
present and sourced into the environment only (values never displayed);
pre-flight verification passed: `SELECT DATABASE()` = `kepler1007`, TLS
verification enabled, app account holds the DDL privileges required for
migration, existing state understood (expected: 0 tables — unexpected
content means STOP and report, never overwrite).
**Work:** dedicated build dir `build/test-db` with
`-DKEPLER_ENABLE_SCHEMA_TESTS=ON`; apply V001–V003 via
`kepler1007-schema-migrate` (authoritative first application); run
`kepler_schema_live_integration` (§8 live cases incl. P15 §7 tolerances and
§6.2 concurrency; the harness re-runs migrations idempotently); N19/N20-class
destructive cases covered by the deterministic harness only; cleanup removes
only `K1007-TEST-*` fixture rows; residue proof.
**Exit evidence:** full transcript with actual SQL outcomes and row counts;
guard cases demonstrated (missing env → refuse; database name other than
`kepler1007` → refuse before any I/O); information_schema residue check: 13
tables, 3 history rows, seeds 12/5, all 10 data tables 0.

### Checkpoint 4 — Present actual test evidence for owner review
**Work:** record evidence under `assignments/K1007-003/evidence/`; update the
register (every P/N case with actual outcome); present.
**Gate:** **STOP** for owner review at the end of the assignment (the former
separate production-apply approval is obsolete; the migration already
applied to the dev database as part of Checkpoint 3's corrected flow).

### Checkpoint 5 — *(obsolete — merged into Checkpoint 3)*
The former "apply migrations to production `kepler1007`" checkpoint is
superseded: `kepler1007` is the development database, and applying the
approved V001–V003 through `kepler1007-schema-migrate` is authorized by the
owner correction. No separate approval gate exists; the §11 precondition,
apply, and post-apply verification steps run as part of the corrected flow.

### Checkpoint 6 — Verify the applied schema and report
**Work:** run the §11.4 verification queries; re-run the tool for idempotency;
hygiene pass (`git diff --check`, full tracked/untracked/ignored review, no
secrets in artifacts, `.local/`/`sessions/`/prior assignments preserved);
update register; **STOP** (do not start K1007-004).
**Exit evidence:** verification transcript; register updated with VERIFIED/
FAILED/BLOCKED per case; outstanding items listed exactly.

---

## 11. Dev-database migration apply: prerequisites, SQL actions, verification, recovery

**(Retitled 2026-12-14 per the owner correction: this is the development
database, not a separate production target. The former "production approval
gate" is obsolete; the apply is an authorized Checkpoint-3 step.)**

### 11.1 Precondition check (read-only; must pass before anything else)

```sql
SELECT COUNT(*) FROM information_schema.tables WHERE table_schema = 'kepler1007';
-- must be 0 (otherwise STOP and report; never overwrite unexpected content)
SELECT VERSION();  -- record
```

### 11.2 Backup

With the §11.1 verified-empty precondition (0 tables, no user data) a dump
holds no recoverable content, so it is not a hard gate; the corrected flow
relies on the empty precondition plus non-destructive recovery (§11.5). If a
backup is nonetheless desired, the owner/admin can execute
`mysqldump --databases kepler1007 > build/dev-migration/kepler1007-pre-V001.sql`
(Git-ignored; never committed). With `log_bin=OFF` such a dump would be the
**only** restore point (stated limitation).

### 11.3 SQL actions performed by the apply

Exactly the statements of `migrations/V001__foundation.sql`,
`V002__bodies_and_orbits_core.sql`, `V003__provenance_and_clock.sql` plus the
runner's `CREATE TABLE IF NOT EXISTS schema_migrations` and the three history
row inserts — executed by `kepler1007-schema-migrate` with the existing app
account (DDL privileges verified in the §11.1 pre-flight; no privilege
changes) against `kepler1007` only. Nothing else: no INSERT of fixtures or
catalog data, no DROP/DELETE/TRUNCATE anywhere (§5.6).

### 11.4 Post-apply verification queries (read-only)

```sql
-- 1. History: exactly 3 rows, checksums match file SHA-256
SELECT version, name, checksum, applied_at FROM schema_migrations ORDER BY version;
-- 2. Exactly 13 tables
SELECT COUNT(*) FROM information_schema.tables WHERE table_schema='kepler1007';
-- 3. Expected columns/indexes/constraints per table
SELECT table_name, column_name, data_type FROM information_schema.columns
 WHERE table_schema='kepler1007' ORDER BY table_name, ordinal_position;
SELECT table_name, constraint_name FROM information_schema.table_constraints
 WHERE table_schema='kepler1007' ORDER BY table_name;
SELECT table_name, index_name FROM information_schema.statistics
 WHERE table_schema='kepler1007' GROUP BY table_name, index_name;
-- 4. Absence of synthetic data (per confirmation item C1):
SELECT COUNT(*) FROM systems;                -- 0
SELECT COUNT(*) FROM celestial_bodies;       -- 0
SELECT COUNT(*) FROM orbits;                 -- 0
SELECT COUNT(*) FROM catalog_observations;   -- 0
SELECT COUNT(*) FROM body_provenance;        -- 0
SELECT COUNT(*) FROM generation_runs;        -- 0
SELECT COUNT(*) FROM catalog_sources;        -- 0
SELECT COUNT(*) FROM system_catalog_ids;     -- 0
SELECT COUNT(*) FROM asteroid_field_properties; -- 0
SELECT COUNT(*) FROM simulation_clock;       -- 0
SELECT COUNT(*) FROM game_constants;         -- 12 (designed seeds)
SELECT COUNT(*) FROM body_types;             -- 5  (designed seeds)
-- 5. Idempotency: re-run the tool; expect exit 0 and no changes
```

All queries and outcomes recorded in `assignments/K1007-003/evidence/`.

### 11.5 Recovery procedure (runbook — never automatic)

1. On failure: the tool stops, reports version/statement/SQLSTATE; the DB is
   left inspectable. No destructive action is attempted (§5.7). There is **no
   automatic drop/recreate recovery**.
2. Default: **forward-fix** — a new migration version completes/repairs the
   schema. Editing an applied file is forbidden (checksum fail-closed).
3. **Restore from a §11.2 backup** (if one was taken) or **drop partial
   tables + re-run**: both destructive; each requires a separate explicit
   owner authorization naming that specific action. The corrected
   Checkpoint-3 authorization covers neither.

---

## 12. Unresolved decisions, risks, and prerequisites

### Blocking prerequisites

**(Updated 2026-12-14 per the owner correction.)**

| Item | Blocks | Status |
|---|---|---|
| Owner confirmation of this plan | Checkpoint 1 start | **DONE** (owner accepted the revised architecture; plan approved for CP1–CP2 2026-12-14) |
| §1.1 confirmations (D1–D8, D11–D14; D7 trigger sub-choice; C1 seed-row criterion) | Checkpoint 1 | DONE (D7: no DB trigger; C1 confirmed) |
| ~~D9 test-DB provisioning + drop pre-authorization~~ | ~~Checkpoint 3~~ | **VOID** — owner correction: no isolated test DB; `kepler1007` is the dev target |
| ~~D10 production DDL account path~~ | ~~Checkpoint 5~~ | **VOID** — owner correction: no separate production gate; app-account DDL rights verified in the pre-flight instead |
| Checkpoint-3 pre-flight (identity, TLS, DDL privileges, existing state) | migration apply + live suite | required; see corrected Checkpoint 3 |
| ~~Checkpoint 5 production approval (distinct, after Checkpoint 4)~~ | ~~Checkpoint 5~~ | **OBSOLETE** — merged into corrected Checkpoint 3 |

### Risks and mitigations

1. **MariaDB behaviors are documented-but-not-yet-executed-here** (CHECK
   enforcement, generated-column UNIQUE origin guarantee, cascade ordering with
   RESTRICT parents, recursive CTEs). Mitigation: all are exercised in the
   corrected Checkpoint 3 (dev database, uniquely identified fixtures, residue
   proof); a failure is reported and forward-fixed — never silently worked
   around. Destructive runner cases (N19/N20-class) are exercised only by the
   deterministic harness.
2. **Cascade vs RESTRICT delete ordering** may not behave as the §5.14
   summary assumes; the app-orchestrated leaf-first policy is already the
   fallback and needs no schema change.
3. **DOUBLE tolerance predictions (§7.2) are analytical**, to be confirmed by
   measured values in Checkpoint 3; measured margins are recorded.
4. **Concurrency tests are environment-sensitive** (lock waits, two
   connections). Mitigation: per-session lock-wait timeouts, bounded retries,
   CTest timeouts, no orphaned processes.
5. **No point-in-time recovery** (`log_bin=OFF`): the pre-apply backup is the
   only restore point; stated as a limitation, backup is a hard prerequisite.
6. **Migration files are immutable once applied** (checksum fail-closed):
   any post-apply correction is a new version only.
7. **The dev database starts empty** (0 tables per the owner; the pre-flight
   must confirm — unexpected content means STOP and report, never overwrite);
   the pre-flight also confirms TLS verification and the app account's DDL
   privileges before any statement runs.
8. **Fixture values are fabricated test data** (proposal §14): they must not
   persist; enforced by uniquely identified `K1007-TEST-*` keys, by
   test-generated-rows-only cleanup, and by the Checkpoint 6 zero-fixture
   residue verification.

---

## 13. Boundaries honored while producing this plan

- No application/build/test code changes; no SQL migration written to any
  executable location or executed; no database creation/modification; no
  privilege changes; no destructive recovery; no NASA import, generator, or
  orbital engine; no K1007-004 work; no staging or commits.
- Only two files touched: this plan (new) and `assignment-progress.md`.
- No credential values read, printed, or copied; `.local/database.env` not
  opened.

**STOP — this plan is presented for owner review. Phase B implementation does
not begin without explicit approval, and Checkpoints 3 and 5 each require
their own distinct approvals.**
*(Superseded 2026-12-14 by the owner correction: Checkpoints 1–2 were
authorized; the correction then authorized the dev-DB Checkpoint-3 flow, and
the separate Checkpoint-5 approval is obsolete.)*
