# K1007-003 Phase A — Astronomical Database Foundation: Investigation and Design Proposal

Date: 2026-12-14. Author: OpenCode agent (Phase A execution).
Authorization: **Phase A only** (investigation + proposal). No DDL, DML, migrations,
database changes, or application/build/test code edits were performed. The only
live-database activity was the owner-approved **read-only** metadata inspection
described in §2.4. **This document is a proposal; nothing here is implemented.**

**Revision 2 (2026-12-14)** — corrected per owner review: added the missing
`catalog_sources` table definition (§5.13) and reconciled all FK references and
counts; defined unknown/missing observation semantics via `value_status` (§5.8, §8);
specified transaction/locking requirements for app-validated hierarchy rules under
concurrent writers (§6.6); added the binary-convention multi-epoch verification
requirement (§6.4, §13 P15); clarified that destructive cleanup, drops, and restores
require separate explicit authorization (§1, §10.3, §12); reconciled test cases and
owner decisions accordingly.

---

## 1. Scope and summary

Kepler-1007 is a C++20 persistent space game on the installed HishaFramework 0.2.x SDK
with a local MariaDB. K1007-001 established the Core consumer baseline; K1007-002 added
read-only database connectivity. This assignment designs the complete astronomical
database schema for system generation and Keplerian orbital mechanics, plus the
migration, testing, and minimal C++ integration plan for a future Phase B.

**Proposed schema: 13 tables** (§5), organized as:

- **Foundation:** `schema_migrations` (history, runner-managed), `game_constants`,
  `catalog_sources`, `generation_runs`
- **Identity & hierarchy:** `body_types`, `systems`, `system_catalog_ids`,
  `celestial_bodies`, `asteroid_field_properties`, `orbits`
- **Provenance & time:** `catalog_observations`, `body_provenance`, `simulation_clock`

Key conventions (each an owner decision, §16):

- **Units:** SI — meters, kilograms, seconds, degrees for angles.
- **Frames:** one declared global frame `kepler1007-inertial` (right-handed Cartesian,
  origin at Kepler-1007, meters); declared per-row on `systems`.
- **Time:** game epoch `t = 0`; elapsed game time in **microseconds (BIGINT)**,
  monotonic, restart-persistent via a singleton `simulation_clock` row.
- **Quality model:** every physically significant value carries a
  `measured/estimated/generated/unknown` quality flag; `unknown` ⇒ value NULL
  (never silently zero).
- **Orbits:** complete game-ready Keplerian elements only; observed-incomplete data
  stays in `catalog_observations`; source facts are never overwritten.
- **Binary systems:** relative-orbit convention with documented `mu` derivations (§6.4).
- **Migrations:** ordered, versioned SQL files + checksummed history table; MariaDB DDL
  is non-transactional, so recovery is backup/restore or forward-fix — every recovery
  action (including any destructive cleanup, drop, or restore) requires separate
  explicit owner authorization; no automatic destructive recovery (§10.3).

---

## 2. Baseline investigation findings

### 2.1 Repository baseline (verified 2026-12-14)

- Branch `master`, HEAD `2eb85a5` — "K1007-002: Integrate HishaFramework MariaDB
  connectivity". **K1007-002 work IS committed** (the assignment warned not to assume
  this; it was verified, not assumed).
- Working tree clean except untracked `assignments/K1007-003/` (this assignment).
  `git diff --check` exit 0.
- Existing targets/tests: `kepler1007` (Core app), `kepler1007-db-connect` (read-only
  live acceptance vehicle), T1–T4 always-registered tests, T6 opt-in live test
  (`KEPLER_ENABLE_LIVE_DB_TESTS`, default OFF).
- Baseline re-run (non-destructive): `ctest --test-dir build/debug` → **4/4 exit 0**;
  `ctest --test-dir build/release` → **4/4 exit 0**.

### 2.2 Installed SDK (unchanged from K1007-002 findings)

- Prefix `~/.local/hisha-sdk/0.2.1-mariadb`, package version 0.2.1.
- Components used by current code: `Core`, `DatabaseHost`, `MariaDB`.
- Public contracts inspected in installed headers: `Database.hpp`
  (`IConnection::prepare/begin/ping/close`, `IStatement::execute/query`, `IResult`,
  `Transaction` + `CommitOutcome`, `Parameter`/`Cell` variants, `SecretValue`,
  `ICredentialSource`, `TlsMode`, `ConnectionOptions`, `DatabaseLimits`),
  `host/DatabaseModule.hpp` (lazy `start()`, config validation at `initialize()`),
  `mariadb/MariaDbProvider.hpp` (`create_factory()`, connector version contract).
- Installed recipes reviewed: `host-configured-connection.md`,
  `prepared-statements-and-crud.md`, `transactions-and-failure-handling.md`.
- The SDK provides **no automatic schema migration** (recipe: "Application owns SQL,
  schema policy, migrations (if any)"); migrations are application policy.

### 2.3 MariaDB server/client versions

- Server: **MariaDB 11.8.6-MariaDB-5ubuntu0.1** (Ubuntu package), active, listening on
  127.0.0.1:3306, `require_secure_transport=ON` (per K1007-002 D3 inspection).
- Client: `mariadb` 11.8.6 (same package family).
- Connector/C: the project consumes shared Connector/C 3.4.11 from
  `~/.local/mariadb-connector-c/3.4.11` (K1007-002 D4); system 3.4.9 is below the
  SDK minimum and is not used.

### 2.4 Owner-approved read-only live inspection (Phase A, 2026-12-14)

The assignment requires asking rather than assuming for live-DB inspection beyond the
K1007-002 D5 scope. The owner approved read-only metadata/capability queries
(`SELECT VERSION()`, information_schema listing for `kepler1007`, `SHOW VARIABLES`
for relevant settings, `SHOW GRANTS`); no DDL/DML/writes. Results, recorded without
any credential material:

| Fact | Value | Phase B relevance |
|---|---|---|
| `SELECT VERSION()` | 11.8.6-MariaDB-5ubuntu0.1 | Confirms feature baseline below |
| `kepler1007` tables | **0 tables** (information_schema) | Production DB confirmed empty; safe migration target once approved |
| `default_storage_engine` | InnoDB | FK/CASCADE/transactions available |
| `sql_mode` | `STRICT_TRANS_TABLES,ERROR_FOR_DIVISION_BY_ZERO,NO_AUTO_CREATE_USER,NO_ENGINE_SUBSTITUTION` | Strict mode: bad data rejected, no silent truncation |
| `check_constraint_checks` | **ON** | CHECK constraints enforced on INSERT/UPDATE (MariaDB 11.x name of the enforcing-checks switch) |
| `foreign_key_checks` | ON | FK enforcement active |
| `transaction_isolation` | REPEATABLE-READ | Default isolation for fixture transactions |
| `autocommit` | ON | Policies must not assume open transactions across DDL (DDL implicitly commits) |
| `log_bin` | **OFF** | No binlog → **no point-in-time recovery**; recovery = backup/restore or forward-fix |
| `max_allowed_packet` | 16777216 | 16 MiB — ample for migration SQL |
| `lower_case_table_names` | 0 | Table names case-sensitive on disk; keep all names lowercase |
| `character_set_server/database` | utf8mb4 | Default charset |
| `collation_server/database` | `utf8mb4_uca1400_ai_ci` | UCA 14.00.00 collation (MariaDB 11.4+); see §16 D13 |
| `explicit_defaults_for_timestamp` | ON | `DATETIME(6)` columns with explicit defaults behave predictably |
| `innodb_file_per_table` | ON | Per-table files; backup granularity |
| `global_read_only` | 0 | Server writable (DDL possible with rights) |
| App DB user grants | `kepler1007_app@127.0.0.1`: `USAGE *.* REQUIRE SSL` + `SELECT, INSERT, UPDATE, DELETE` on `kepler1007.*` | **No DDL rights, no access to any other schema.** Phase B migration and test-DB work need separate owner-approved provisioning (§12, §16 D9/D10) |

Credential note: the `SHOW GRANTS` output incidentally included the account's password
hash string. It is treated as credential material: it was **not** copied into any
file, evidence, or this proposal, and future inspections will avoid `SHOW GRANTS`.
No plaintext credential was read, printed, or stored at any point.

### 2.5 Current database integration (K1007-002 state)

- `src/db_connect.cpp`: Host-configured `DatabaseModule` + zero-arg `connect()`,
  `KEPLER_DB_*` environment config, `TlsMode::VerifyIdentity` with CA file,
  password via `ICredentialSource`/`SecretValue`, read-only readiness
  (`SELECT DATABASE()`, `SHOW SESSION STATUS LIKE 'Ssl_cipher'`), connection released
  before `host.shutdown()`.
- Tests: T1 (app run), T2 (host failure), T3 (WILL_FAIL discovery), T4 (deterministic
  DB-config negative, no DB), T6 (opt-in live read-only acceptance,
  `build/live-db` only).
- All preserved by this proposal; Phase B adds to, never modifies, this behavior.

### 2.6 MariaDB capability summary for the proposed DDL

Verified live above: InnoDB, FK enforcement, CHECK enforcement switch ON, strict SQL
mode, utf8mb4/`utf8mb4_uca1400_ai_ci`, DATETIME(6) defaults, no binlog.

Documented MariaDB 11.8 behaviors the design relies on (to be **executed and confirmed
in the isolated Phase B test database**, not assumed here):

- CHECK constraints enforced on INSERT/UPDATE (since 10.2.1; switch observed ON).
- `GENERATED ALWAYS AS (...) STORED` columns, including UNIQUE on generated columns
  (since 10.2) — used for the single-origin guarantee.
- Foreign keys with `ON DELETE CASCADE/SET NULL/RESTRICT` (InnoDB).
- Recursive CTEs (since 10.2) — optional hierarchy traversal tool.
- DDL is non-transactional and implicitly commits → migration runner policy (§10).
- Triggers available (BEFORE INSERT/UPDATE can read other tables) — optional
  defense-in-depth for the same-system parent rule (§16 D7).
- ENUM/JSON (JSON = LONGTEXT + `json_valid` CHECK alias), `INSERT ... ON DUPLICATE
  KEY UPDATE` for idempotent seed rows.

---

## 3. Governing conventions

### 3.1 Units

All stored physical quantities use SI units; conversions are applied at ingest and the
source unit is preserved per observation (`catalog_observations.unit`):

| Quantity | Unit | Storage type | Notes |
|---|---|---|---|
| Distance / radius / orbit size | meter (m) | DOUBLE | 1 AU = 1.495978707e11 m (exact, IAU) |
| Mass | kilogram (kg) | DOUBLE | ~15–16 significant digits; stellar masses need ≤ 7 |
| Time (derived: period, mean motion) | second (s) | computed, not stored | `n = sqrt(mu/a³)`, `T = 2π/n` |
| Angles | degree (°) | DOUBLE | Normalized ranges per §6.3 |
| Luminosity | watt (W) | DOUBLE | 1 L☉ = 3.828e26 W (IAU) |
| Temperature | kelvin (K) | DOUBLE | — |
| Gravitational parameter mu | m³/s² | DOUBLE | Stored per orbit (§6.4) |
| Game time | microsecond (µs) | BIGINT | Exact integer clock arithmetic (§7) |
| Density | derivable | not stored | `mass / (4/3·π·radius³)` computed in code; avoiding a stored copy prevents inconsistency |

DOUBLE precision assessment: system positions up to ~1e20 m (~10,000 ly ≈ 9.46e19 m)
retain ~1e4 m absolute precision — far beyond any gameplay need. Orbital elements are
order 1e8–1e13 m; DOUBLE is exact to many orders of magnitude more than needed. Angles
and elements are normalized on write so stored values are canonical.

### 3.2 Coordinate frame

- One declared global frame: **`kepler1007-inertial`** — right-handed Cartesian,
  origin at Kepler-1007 (the universe origin), axes in meters.
- `systems.position_frame` stores the frame code per row (NOT NULL, default
  `kepler1007-inertial`); a CHECK constrains it to the documented set so a future
  frame requires a versioned migration.
- Kepler-1007 is the origin system: `is_origin=1`, position (0,0,0), quality `exact`.
  A STORED generated column + UNIQUE enforces **at most one** origin system (§5.2).
- **Unknown/partial coordinates:** each axis independently NULL-able.
  - `position_quality='unknown'` ⇒ all three axes NULL (CHECK-enforced).
  - `position_quality<>'unknown'` ⇒ at least one axis known; an individual NULL axis
    means "this component unknown" (partial knowledge allowed, never fabricated).
  - The application must not interpolate or fabricate unknown components; gameplay
    treatment of partial positions is a future decision.

### 3.3 Quality model (measured / estimated / generated / unknown)

Every physically significant nullable value is paired with a quality ENUM:
`measured`, `estimated`, `generated`, `unknown` (default `unknown`).

- CHECK: `quality='unknown'` ⇒ value IS NULL.
- CHECK: `quality<>'unknown'` ⇒ value IS NOT NULL.
- NULL never means zero; code must branch on quality, and catalog facts remain
  separately queryable in `catalog_observations` regardless of the game-side value.

### 3.4 Epoch and time conventions

- Game epoch `t = 0` is defined by `simulation_clock.epoch_game_us` (set once at
  first initialization; immutable thereafter — app policy).
- All orbital epochs (`orbits.epoch_game_us`) are offsets in the same game-time
  microseconds; `mean_anomaly_at_epoch_deg` is the mean anomaly at that instant.
- Position evaluation at game time `t`: `M(t) = M0 + n·(t − epoch)` (computed in
  code; Kepler's equation solved on demand — nothing positional is persisted).
- Wall-clock columns (`created_at`, `updated_at`, `*_at`) are UTC `DATETIME(6)` and
  are metadata only — never inputs to orbital mechanics.

---

## 4. Entity/relationship overview

```
catalog_sources 1───N system_catalog_ids N───1 systems
catalog_sources 1───N catalog_observations N───?1 systems (SET NULL)
                                   N───?1 celestial_bodies (SET NULL)
generation_runs 1───N body_provenance
systems         1───N celestial_bodies
body_types      1───N celestial_bodies
celestial_bodies 1───0..1 asteroid_field_properties   (PK = FK, 1:1)
celestial_bodies 1───0..1 orbits                      (body_id UNIQUE)
celestial_bodies 1───0..1 body_provenance             (PK = FK, 1:1)
celestial_bodies (self) parent via orbits.parent_body_id   ← orbital hierarchy
orbits N───0..1 catalog_observations (derived_from_observation_id, SET NULL)
simulation_clock   (singleton row, clock_id = 1)
game_constants     (lookup; no FKs)
schema_migrations  (runner-managed history; no FKs)
```

Orbital hierarchy is a forest: every body has at most one orbit row (one parent);
roots (no orbit row) are stars or barycenters only (§6).

---

## 5. Table-by-table design

Conventions for all tables: `ENGINE=InnoDB`, table charset `utf8mb4` (server default
collation `utf8mb4_uca1400_ai_ci`); key/code VARCHAR columns use
`CHARACTER SET ascii COLLATE ascii_bin` (case-sensitive, exact-match identifiers —
owner decision D13); display names use the table default. IDs are
`BIGINT UNSIGNED AUTO_INCREMENT` primary keys. Timestamps are UTC `DATETIME(6)`.
All table/column names lowercase (`lower_case_table_names=0`).

### 5.1 `schema_migrations` — migration history (runner-managed)

Created by the migration runner's idempotent bootstrap DDL (not by a versioned
migration file), before any V-file applies.

| Column | Type | Null | Default | Notes |
|---|---|---|---|---|
| version | INT UNSIGNED | NO | — | PK; explicit number from filename (V001 → 1) |
| name | VARCHAR(128) ascii | NO | — | Migration file base name |
| checksum | CHAR(64) ascii | NO | — | SHA-256 hex of the migration file |
| applied_at | DATETIME(6) | NO | — | UTC, when applied |
| applied_by | VARCHAR(64) ascii | NO | — | Tool identifier + version |

Keys: PK(version). No FKs. Semantics in §10.

### 5.2 `systems` — star systems

| Column | Type | Null | Default | Constraints / notes |
|---|---|---|---|---|
| system_id | BIGINT UNSIGNED AI | NO | — | PK |
| internal_designation | VARCHAR(32) ascii_bin | NO | — | UNIQUE; e.g. `K1007-000001` |
| display_name | VARCHAR(128) utf8mb4 | YES | NULL | Optional display name |
| membership_status | ENUM('candidate','selected','retired') | NO | 'candidate' | Finite-universe membership metadata; no hardcoded system count |
| is_origin | TINYINT(1) | NO | 0 | CHECK (is_origin IN (0,1)) |
| origin_unique | TINYINT(1) GENERATED ALWAYS AS (IF(is_origin=1,1,NULL)) STORED | YES | — | UNIQUE KEY → at most one origin system |
| position_frame | VARCHAR(32) ascii_bin | NO | 'kepler1007-inertial' | CHECK (position_frame IN ('kepler1007-inertial')) — extend only via migration |
| position_x_m | DOUBLE | YES | NULL | meters; NULL = component unknown |
| position_y_m | DOUBLE | YES | NULL | meters |
| position_z_m | DOUBLE | YES | NULL | meters |
| position_quality | ENUM('exact','measured','estimated','generated','unknown') | NO | 'unknown' | See §3.2 rules |
| created_at | DATETIME(6) | NO | CURRENT_TIMESTAMP(6) | UTC metadata |
| updated_at | DATETIME(6) | NO | CURRENT_TIMESTAMP(6) ON UPDATE CURRENT_TIMESTAMP(6) | UTC metadata |

CHECKs:
- `ck_sys_pos_unknown`: `position_quality='unknown'` ⇒ x,y,z all NULL.
- `ck_sys_pos_known`: `position_quality<>'unknown'` ⇒ at least one axis NOT NULL.

Keys/indexes: PK(system_id); UNIQUE(internal_designation); UNIQUE(origin_unique);
FK indexes auto-created where applicable. No extra index on membership_status
(small table; add only if evidence shows need).

Design note (owner decision D12): membership is a column here rather than a separate
`universe_manifest` table. A manifest table (build versions listing selected systems)
is the alternative if universe builds need first-class identities; it can be added by
a later migration without changing this table.

### 5.3 `system_catalog_ids` — external catalog identifiers per system

| Column | Type | Null | Default | Notes |
|---|---|---|---|---|
| system_catalog_id | BIGINT UNSIGNED AI | NO | — | PK |
| system_id | BIGINT UNSIGNED | NO | — | FK → systems(system_id) ON DELETE CASCADE |
| source_id | BIGINT UNSIGNED | NO | — | FK → catalog_sources(source_id) ON DELETE RESTRICT |
| external_catalog_id | VARCHAR(128) | NO | — | Catalog's own ID, e.g. `TOI-700`, `KIC 8462852` |
| alias | VARCHAR(128) | YES | NULL | Optional alternate name from the source |
| created_at | DATETIME(6) | NO | CURRENT_TIMESTAMP(6) | |

Keys: PK; **UNIQUE(source_id, external_catalog_id)** — the defined uniqueness scope:
one external ID maps to at most one system per source; the same string may appear in
different sources. FK index on system_id (auto). App policy (not SQL): normally one
primary match per source per system.

### 5.4 `body_types` — extensible object-type lookup

| Column | Type | Null | Default | Notes |
|---|---|---|---|---|
| type_key | VARCHAR(32) ascii_bin | NO | — | PK; seeded: `star`, `planet`, `moon`, `barycenter`, `asteroid_field` |
| display_name | VARCHAR(64) | NO | — | |
| description | VARCHAR(255) | YES | NULL | |
| seeded_in_version | INT UNSIGNED | NO | — | Migration version that introduced the type |

Future types (`station`, `structure`, …) are added by later migrations — extensibility
without implementing them now. Seeded idempotently
(`INSERT ... ON DUPLICATE KEY UPDATE`).

### 5.5 `celestial_bodies` — all objects (stars, planets, moons, barycenters, fields)

| Column | Type | Null | Default | Constraints / notes |
|---|---|---|---|---|
| body_id | BIGINT UNSIGNED AI | NO | — | PK |
| system_id | BIGINT UNSIGNED | NO | — | FK → systems ON DELETE CASCADE; **every body belongs to exactly one system** (cross-system parenting impossible at the row level) |
| type_key | VARCHAR(32) ascii_bin | NO | — | FK → body_types ON DELETE RESTRICT |
| local_designation | VARCHAR(64) ascii_bin | YES | NULL | e.g. `K1007-000001 b`; UNIQUE(system_id, local_designation); multiple NULLs allowed |
| display_name | VARCHAR(128) | YES | NULL | |
| mass_kg | DOUBLE | YES | NULL | CHECK (mass_kg IS NULL OR mass_kg > 0) |
| mass_quality | ENUM('measured','estimated','generated','unknown') | NO | 'unknown' | CHECK pair per §3.3 |
| radius_m | DOUBLE | YES | NULL | CHECK (radius_m IS NULL OR radius_m > 0) |
| radius_quality | ENUM(...) | NO | 'unknown' | CHECK pair |
| luminosity_w | DOUBLE | YES | NULL | CHECK (> 0 when not NULL); stellar-relevant, NULL for others |
| luminosity_quality | ENUM(...) | NO | 'unknown' | CHECK pair |
| temperature_k | DOUBLE | YES | NULL | CHECK (> 0 when not NULL) |
| temperature_quality | ENUM(...) | NO | 'unknown' | CHECK pair |
| spectral_class | VARCHAR(16) ascii_bin | YES | NULL | Morgan–Keenan, e.g. `G2V`; game-side convenience copied from catalog facts (provenance stays in observations) |
| created_at / updated_at | DATETIME(6) | NO | CURRENT_TIMESTAMP(6) [+ON UPDATE] | |

CHECK pairs (x4): `quality='unknown'` ⇒ value IS NULL; `quality<>'unknown'` ⇒
value IS NOT NULL.

Keys/indexes: PK(body_id); UNIQUE(system_id, local_designation); FK indexes on
system_id, type_key (auto).

Barycenter rows: type `barycenter`; mass/radius/luminosity/temperature NULL with
quality `unknown` (a barycenter is a geometric reference point; member masses live on
the member bodies). Asteroid-field rows carry no field-specific columns here — those
live 1:1 in `asteroid_field_properties` (§5.6).

### 5.6 `asteroid_field_properties` — 1:1 extent/density for asteroid fields

| Column | Type | Null | Default | Notes |
|---|---|---|---|---|
| body_id | BIGINT UNSIGNED | NO | — | PK **and** FK → celestial_bodies ON DELETE CASCADE |
| inner_radius_m | DOUBLE | NO | — | CHECK (> 0); from the orbiting parent |
| outer_radius_m | DOUBLE | NO | — | CHECK (> inner_radius_m) |
| particle_density_per_m3 | DOUBLE | YES | NULL | CHECK (IS NULL OR >= 0); mean field density; NULL = unknown |
| created_at / updated_at | DATETIME(6) | NO | CURRENT_TIMESTAMP(6) [+ON UPDATE] | |

App rule (tested): a row exists **iff** the body type is `asteroid_field` (SQL cannot
join in a CHECK). Future additions (inclination dispersion, size distribution) are
later migrations.

### 5.7 `orbits` — one row per orbiting relationship (the hierarchy edge)

All element columns are NOT NULL: **an `orbits` row is by definition a complete
game-ready orbit.** Incomplete observed data never lands here (§8).

| Column | Type | Null | Default | Constraints / notes |
|---|---|---|---|---|
| orbit_id | BIGINT UNSIGNED AI | NO | — | PK |
| body_id | BIGINT UNSIGNED | NO | — | FK → celestial_bodies ON DELETE CASCADE; **UNIQUE** → each body orbits at most one parent (unambiguous ownership) |
| parent_body_id | BIGINT UNSIGNED | NO | — | FK → celestial_bodies ON DELETE RESTRICT (see §5.14 deletion policy) |
| semi_major_axis_m | DOUBLE | NO | — | CHECK (> 0) |
| eccentricity | DOUBLE | NO | — | CHECK (>= 0 AND < 1); circular e=0 allowed; no hyperbolic orbits |
| inclination_deg | DOUBLE | NO | — | CHECK (>= 0 AND <= 180) |
| lon_asc_node_deg | DOUBLE | NO | — | CHECK (>= 0 AND < 360) |
| arg_periapsis_deg | DOUBLE | NO | — | CHECK (>= 0 AND < 360) |
| mean_anomaly_at_epoch_deg | DOUBLE | NO | — | CHECK (>= 0 AND < 360) |
| epoch_game_us | BIGINT | NO | — | Game microseconds (§7); CHECK (>= 0) |
| mu_m3_s2 | DOUBLE | NO | — | CHECK (> 0); gravitational parameter governing this orbit (§6.4) |
| mu_source | ENUM('catalog_gm','derived_from_parent_mass','derived_from_relative_orbit','generated','estimated') | NO | — | Provenance of mu |
| orbit_provenance | ENUM('catalog_derived','generated','adjusted','manual') | NO | — | How this game-ready orbit came to be |
| derived_from_observation_id | BIGINT UNSIGNED | YES | NULL | FK → catalog_observations ON DELETE SET NULL; traceability to source fact(s) |
| created_at / updated_at | DATETIME(6) | NO | CURRENT_TIMESTAMP(6) [+ON UPDATE] | |

CHECK: `ck_orbit_no_self`: `body_id <> parent_body_id`.

Keys/indexes: PK(orbit_id); UNIQUE(body_id) (also serves body→orbit lookup);
FK indexes on parent_body_id, derived_from_observation_id (auto).

**SQL-enforceable vs app-enforced (§6.5):** SQL enforces existence (FKs), single
ownership (UNIQUE body_id), no self-parenting (CHECK), element ranges (CHECKs), and
completeness (NOT NULL). Cross-system parenting, cycles, and type-pair rules require
joins/recursion and are enforced by tested application validation (owner decision D7
covers an optional DB trigger as defense-in-depth).

### 5.8 `catalog_observations` — immutable source facts (EAV model)

| Column | Type | Null | Default | Notes |
|---|---|---|---|---|
| observation_id | BIGINT UNSIGNED AI | NO | — | PK |
| source_id | BIGINT UNSIGNED | NO | — | FK → catalog_sources ON DELETE RESTRICT |
| external_object_id | VARCHAR(128) | NO | — | Object ID within the source catalog |
| subject_system_id | BIGINT UNSIGNED | YES | NULL | FK → systems ON DELETE SET NULL (facts survive body/system removal) |
| subject_body_id | BIGINT UNSIGNED | YES | NULL | FK → celestial_bodies ON DELETE SET NULL |
| property_key | VARCHAR(64) ascii_bin | NO | — | Canonical key: `mass_earth`, `semi_major_axis_au`, `orbital_period_days`, `radius_earth`, `discovery_year`, `spectral_type`, … |
| value_status | ENUM('reported','unknown','not_reported') | NO | 'reported' | Whether the source actually carries a value (semantics below) |
| value_double | DOUBLE | YES | NULL | Non-NULL iff `value_status='reported'` and the fact is numeric |
| value_text | VARCHAR(255) | YES | NULL | Non-NULL iff `value_status='reported'` and the fact is textual |
| unit | VARCHAR(32) ascii_bin | YES | NULL | Source unit as published (AU, solar masses, days, …) |
| uncertainty_double | DOUBLE | YES | NULL | |
| uncertainty_kind | ENUM('none','absolute','sigma','fractional','unknown') | YES | 'unknown' | |
| observed_at | DATE | YES | NULL | Observation/discovery date when known |
| quality | ENUM('measured','estimated','modeled','reported','unknown') | NO | 'unknown' | |
| ingest_batch | VARCHAR(64) ascii_bin | YES | NULL | Ingest run identifier within the source |
| created_at | DATETIME(6) | NO | CURRENT_TIMESTAMP(6) | |

CHECK: `ck_obs_value_shape`:
- `value_status='reported'` ⇒ exactly one of value_double/value_text is NOT NULL;
- `value_status<>'reported'` ⇒ both value columns are NULL.

Keys/indexes: PK; KEY(source_id, external_object_id) for ingest lookups; FK indexes
auto.

**Unknown/missing value semantics (owner review correction).** The exactly-one-value
rule applies only to facts the source actually reports. Three explicit states:

| `value_status` | Meaning | Storage |
|---|---|---|
| `reported` | The source publishes a value for this property | exactly one of value_double/value_text NOT NULL |
| `unknown` | The property is acknowledged by the source, but its value is unknown/ambiguous | both value columns NULL |
| `not_reported` | The property is absent from the source release | both value columns NULL |

Unknown/missing values are preserved as explicit NULL states — **never substituted
with zero** — and remain queryable and distinguishable from reported facts. Keeping
`unknown` distinct from `not_reported` preserves the difference between "the catalog
says it does not know" and "the catalog never mentions it", which matters for ingest
accounting and re-ingest decisions. Downstream synthesis (§8) treats both
non-reported states as "no usable fact": they block a game-ready derivation unless
the synthesizer records a flagged estimate. The `quality` column is orthogonal: it
describes the epistemic nature (measured/estimated/modeled/reported/unknown) of a
*reported* fact. Tested by P8/P16 (positive) and N7/N24 (negative, §13).

No DB UNIQUE on (source, external id, subject, property): ingest idempotency is app
policy (dedupe on that tuple + ingest_batch); documented because MariaDB UNIQUE with
nullable subject columns would not enforce the intended scope anyway.

Model choice (owner decision D11): EAV keeps heterogeneous catalog facts in one
table with per-fact units/uncertainty/quality and never overwrites source facts. The
alternative (wide typed tables per catalog) was rejected for Phase B scale.

Conflict/override policy: source rows are never updated or deleted by the game.
A corrected/updated catalog fact is a **new** observation row (new `ingest_batch`);
game-ready rows derived from it are regenerated (new `orbits`/body values with
`orbit_provenance='adjusted'` or re-derived), always traceable via
`derived_from_observation_id` / `body_provenance`.

### 5.9 `body_provenance` — 1:1 origin record per body

| Column | Type | Null | Default | Notes |
|---|---|---|---|---|
| body_id | BIGINT UNSIGNED | NO | — | PK **and** FK → celestial_bodies ON DELETE CASCADE |
| origin | ENUM('catalog','generated','manual') | NO | — | |
| source_id | BIGINT UNSIGNED | YES | NULL | FK → catalog_sources ON DELETE RESTRICT |
| external_object_id | VARCHAR(128) | YES | NULL | |
| generation_run_id | BIGINT UNSIGNED | YES | NULL | FK → generation_runs ON DELETE RESTRICT |
| body_seed | BIGINT UNSIGNED | YES | NULL | Per-body deterministic seed derived from the run seed |
| ingested_at | DATETIME(6) | YES | NULL | |
| notes | VARCHAR(255) | YES | NULL | |

CHECKs (mutually exclusive origin shapes):
- `origin='catalog'` ⇒ source_id NOT NULL, generation_run_id NULL, body_seed NULL.
- `origin='generated'` ⇒ generation_run_id NOT NULL, body_seed NOT NULL, source_id NULL.
- `origin='manual'` ⇒ source_id, generation_run_id, body_seed all NULL.

Keys: PK(body_id); UNIQUE(generation_run_id, body_seed) — **idempotent generation
anchor**: within one run, a given body seed occurs at most once, so re-running the
same generation conflicts instead of duplicating (NULLs in catalog/manual rows do not
collide). FK indexes on source_id, generation_run_id (auto).

### 5.10 `generation_runs` — procedural generation metadata

| Column | Type | Null | Default | Notes |
|---|---|---|---|---|
| run_id | BIGINT UNSIGNED AI | NO | — | PK |
| generator_key | VARCHAR(64) ascii_bin | NO | — | e.g. `kepler-system-generator` |
| generator_version | VARCHAR(32) ascii_bin | NO | — | Semantic version of the generator |
| seed | BIGINT UNSIGNED | NO | — | Stable run seed |
| parameters | JSON | YES | NULL | Run parameters (snapshot; JSON = LONGTEXT + json_valid in MariaDB) |
| status | ENUM('planned','running','completed','failed','abandoned') | NO | 'planned' | |
| created_at | DATETIME(6) | NO | CURRENT_TIMESTAMP(6) | |
| completed_at | DATETIME(6) | YES | NULL | |

Keys: PK; **UNIQUE(generator_key, generator_version, seed)** — the same generator
version + seed identifies the same run (idempotent re-entry); app policy requires
matching parameters for a repeated triple.

Reproducibility policy: a completed run is immutable; re-running the same triple
reuses the run row and its bodies (via the `body_provenance` UNIQUE). Later catalog
updates create new observations and re-derived game rows (§5.8 policy), never edits
to a completed run. Player-modified state is a **future overlay** (not designed or
built here): catalog/generated rows are immutable baselines; player changes will live
in separate overlay tables so baselines stay reproducible.

### 5.11 `simulation_clock` — persistent game-time data contract (singleton)

| Column | Type | Null | Default | Notes |
|---|---|---|---|---|
| clock_id | TINYINT UNSIGNED | NO | — | PK; CHECK (clock_id = 1) → exactly one row |
| contract_version | INT UNSIGNED | NO | 1 | Clock data-contract version for future format changes |
| epoch_game_us | BIGINT | NO | — | Game epoch origin (t = 0); set once at first init; immutable (app policy) |
| elapsed_game_us | BIGINT | NO | 0 | Accumulated elapsed game time; CHECK (>= 0); monotonic (app policy) |
| time_scale | DOUBLE | NO | 1 | Game seconds per wall-clock second; CHECK (> 0) |
| scale_version | INT UNSIGNED | NO | 1 | Version of the applied scale |
| last_wall_persist_utc | DATETIME(6) | YES | NULL | Diagnostic: last persistence wall time |
| updated_at | DATETIME(6) | NO | CURRENT_TIMESTAMP(6) ON UPDATE CURRENT_TIMESTAMP(6) | |

Contract (§7): exact representation, monotonicity, restart semantics, and the
optimistic-concurrency update pattern are defined there.

### 5.12 `game_constants` — physical/constants lookup

| Column | Type | Null | Default | Notes |
|---|---|---|---|---|
| constant_key | VARCHAR(64) ascii_bin | NO | — | PK |
| value | DOUBLE | NO | — | |
| unit | VARCHAR(32) ascii_bin | NO | — | |
| description | VARCHAR(255) | YES | NULL | |
| introduced_in_version | INT UNSIGNED | NO | — | Migration version |

Seeded idempotently in V001: `gravitational_constant` (6.67430e-11 m³·kg⁻¹·s⁻²),
`astronomical_unit_m` (1.495978707e11), `solar_mass_kg` (1.98847e30),
`earth_mass_kg` (5.9722e24), `jupiter_mass_kg` (1.8982e27),
`earth_radius_m` (6.371e6), `solar_radius_m` (6.957e8),
`solar_luminosity_w` (3.828e26), `light_year_m` (9.4607304725808e15),
`day_seconds` (86400), `year_seconds` (3.15576e7). Values are the documented
conventions used by the game; changing one is a versioned migration + code change.

### 5.13 `catalog_sources` — external catalog identification

*(Owner review correction: this table was referenced as an FK target by §5.3, §5.8
and §5.9 but lacked a definition until this revision; it completes the 13-table
schema.)*

| Column | Type | Null | Default | Notes |
|---|---|---|---|---|
| source_id | BIGINT UNSIGNED AI | NO | — | PK; referenced by `system_catalog_ids.source_id`, `catalog_observations.source_id`, `body_provenance.source_id` |
| source_key | VARCHAR(64) ascii_bin | NO | — | Stable catalog identifier, e.g. `nasa-exoplanet-archive`, `hipparcos`, `tycho-2` |
| display_name | VARCHAR(128) | NO | — | Human-readable name |
| catalog_version | VARCHAR(64) ascii_bin | NO | — | Release/version of the catalog as ingested, e.g. `DR13`, `EDR3` |
| description | VARCHAR(255) | YES | NULL | |
| created_at | DATETIME(6) | NO | CURRENT_TIMESTAMP(6) | |
| updated_at | DATETIME(6) | NO | CURRENT_TIMESTAMP(6) ON UPDATE CURRENT_TIMESTAMP(6) | |

Keys: PK(source_id); **UNIQUE(source_key, catalog_version)** — one row per catalog
release. A `source_id` therefore identifies a *specific release*, which keeps the
uniqueness scope of `system_catalog_ids.UNIQUE(source_id, external_catalog_id)` and
per-observation provenance unambiguous across catalog updates: a newer release is a
new `source_id`, and rows attributed to older releases keep their original source
attribution (consistent with the immutability policy, §5.8).

Delete semantics: all three referencing FKs are `ON DELETE RESTRICT` — a source with
observations, system matches, or body provenance can never be deleted, so provenance
always resolves. No cascade path reaches `catalog_sources`.

App policy: ingest configuration selects the active `source_id` per catalog; earlier
releases remain queryable for history.

### 5.14 Deletion semantics and object lifecycle (summary)

- `systems` delete → `celestial_bodies` CASCADE → their `orbits` (body_id CASCADE),
  `asteroid_field_properties`, `body_provenance` CASCADE; `system_catalog_ids`
  CASCADE; `catalog_observations.subject_*` SET NULL (facts survive).
- `orbits.parent_body_id` is RESTRICT: a parent with orbiting children cannot be
  deleted first. **Policy: deletion is app-orchestrated** — delete orbit rows
  leaf-first (or all orbits of the affected bodies) inside one transaction, then the
  bodies/system. Individual ad-hoc body deletion is not offered. Whole-system cascade
  behavior with RESTRICT parents will be **verified in the isolated Phase B test
  DB**; if InnoDB ordering makes it fail, the fallback (app-ordered deletion) is
  already the policy, and no schema change is needed.
- No gameplay deletion API exists in Phase B; this documents the contract for the
  future.

---

## 6. Orbital hierarchy design

### 6.1 Roles and roots

- A **root** is a body with no `orbits` row. Roots must be `star` or `barycenter`
  (app rule, tested). The root sits at the system position (§3.2).
- **Single-star system:** the star is the root. No barycenter row is required
  (owner decision D5; the alternative — always creating a system barycenter — was
  rejected as noise for the common case, and can be added later without schema
  change since barycenters are ordinary bodies).
- **Binary (or multiple-star) system:** a `barycenter` body is the root, fixed at
  the system position (inertial reference); each star has an `orbits` row parented
  to the barycenter (§6.4).
- **Circumbinary planet:** `orbits` row with parent = system barycenter.
- **Circumstellar planet:** parent = one star.
- **Moon:** parent = planet (v1). A planet–moon barycenter is a documented future
  refinement; the type matrix below already admits `moon → barycenter` so no schema
  change is needed when it is introduced.
- **Asteroid field:** parent = star or barycenter; 1:1
  `asteroid_field_properties` row.

### 6.2 Allowed parent/child type matrix (v1, app-enforced + tested)

| Child type | Allowed parent types |
|---|---|
| star | barycenter |
| planet | star, barycenter |
| moon | planet, barycenter |
| asteroid_field | star, barycenter |
| barycenter | *(root only — no orbit row in v1)* |

Root rule: a body with no orbit row must be `star` or `barycenter`.

### 6.3 Element conventions

- Angles in degrees, canonicalized on write: inclination [0, 180]; Ω, ω, M0 in
  [0, 360). CHECK constraints enforce the ranges; the application normalizes before
  insert (e.g., −30° → 330°).
- `epoch_game_us` ≥ 0: epochs are game-time offsets from the epoch origin; a negative
  offset would mean "before the universe began" and is rejected.
- Periapsis direction: ω measured in the orbital plane from the ascending node to
  periapsis (standard convention); the orbital-plane orientation uses the
  equatorial-style convention of the declared frame (documented in code).
- Position evaluation (future orbital engine, not this assignment): solve Kepler's
  equation for E from M(t), then the standard ellipse→frame rotation; all inputs are
  the stored columns above — no positional data is persisted.

### 6.4 Gravitational parameter (mu) conventions — documented derivations

`mu_m3_s2` on an orbit row is the parameter that governs that body's motion about its
parent: `n = sqrt(mu / a³)` rad/s, `T = 2π/n` s.

1. **Planet/moon/field around a single dominant parent** (test-particle
   approximation): `mu = G·(M_parent + M_body)` when both masses are known with
   non-unknown quality, else `mu = G·M_parent` (documented approximation).
   `mu_source='derived_from_parent_mass'` or `'estimated'`.
2. **Catalog GM**: where a catalog publishes GM directly (e.g., solar-system GM
   values), convert to m³/s² and store with `mu_source='catalog_gm'`.
3. **Binary stars about the shared barycenter** (exact two-body result): from the
   relative orbit (a_rel, e, i, Ω, ω, M0, total mass M = M_A + M_B):
   - shared mean motion `n² = G·M / a_rel³` (same period for both stars);
   - `a_A = a_rel·M_B/M`, `a_B = a_rel·M_A/M`;
   - `mu_A = n²·a_A³ = G·M_B³/M²`, `mu_B = n²·a_B³ = G·M_A³/M²`;
   - shared e, i, Ω, ω; the two mean anomalies differ by 180° (opposite sides of the
     barycenter). `mu_source='derived_from_relative_orbit'`.
   This guarantees both stars share the relative-orbit period exactly (verified
   algebraically; example numbers in §14).
4. **Generated systems**: mu derived by the (future) generator from masses via G,
   `mu_source='generated'`.

Masses themselves live on `celestial_bodies` with quality flags; mu is the dynamics
input and is never back-derived silently — `mu_source` records where it came from.

**Binary convention verification requirement (Phase B test design — owner review
correction; no orbital engine is implemented in Phase A).** Phase B tests must
reconstruct both stars' positions **from the stored `orbits` rows alone** using a
test-side Kepler solver, at multiple game-time epochs (at minimum: the stored epoch,
epoch + P/8, + P/4, + P/2, + P, + 2.37·P, and a large multiple such as +1000·P), and
verify for the §14.2-style binary fixture:

1. **Barycentric consistency:** `M_A·r_A + M_B·r_B = 0` (barycenter at the origin)
   at every sampled epoch, within a documented tolerance.
2. **Relative separation:** `|r_A − r_B|` equals the relative-orbit separation
   `a_rel·(1 − e·cos E(t))` computed from the shared relative elements.
3. **Phase relationship:** `M_B(t) ≡ M_A(t) + 180° (mod 360°)` at every epoch
   (opposite sides of the barycenter).
4. **Period agreement:** `2π·√(a_A³/mu_A) = 2π·√(a_B³/mu_B) = 2π·√(a_rel³/(G·M))`
   within documented tolerance — both stellar orbits reproduce the shared
   relative-orbit period.
5. **Periodicity:** positions at epoch + P coincide with positions at the epoch.

Acceptance case P15 (§13). These checks validate the stored data conventions and the
rule-3 derivation; they are test-side verification, not the future game orbital
engine.

### 6.5 Deterministic hierarchy resolution; SQL vs application rules

| Rule | Enforcement |
|---|---|
| Parent exists; no orphans | SQL FK (`parent_body_id`) |
| Each body has ≤ 1 parent (unambiguous ownership) | SQL UNIQUE(body_id) |
| No self-parenting | SQL CHECK (`body_id <> parent_body_id`) |
| Element ranges/completeness | SQL CHECK + NOT NULL |
| **Same-system parent** (`parent.system_id = body.system_id`) | **App validation** on every orbit insert/update (walk parent row); optional DB trigger (D7) |
| **No cycles** in the parent chain | **App validation**: on insert/update, walk ancestors from the proposed parent; reject if the body is re-encountered |
| **Type matrix (§6.2)** and root-type rule | **App validation** (requires type joins; SQL CHECK cannot) |
| Asteroid-field 1:1 properties | App validation + FK/PK structure |
| Count limits (0–12 planets, 0–20 moons, 0–15 fields per system) | **App validation** with explicit limit parameters (generator plausibility rules stay outside SQL, per assignment); boundary-tested |
| Orbit completeness for game-ready rows | SQL NOT NULL makes partial rows impossible; app refuses to synthesize orbits from incomplete observations without documented estimates |

The app validator is a pure, DB-independent component (§11) so all negative hierarchy
cases are unit-testable without a database, and integration-tested against real
MariaDB in the isolated environment. Under concurrent writers the pure validator must
run inside a transaction with deterministic row locking — §6.6.

### 6.6 Concurrency control for application-validated rules (owner review correction)

Single-row SQL guarantees (FKs, UNIQUE(body_id), CHECKs) hold regardless of how many
writers exist. The multi-row invariants — same-system parenting, acyclicity, the type
matrix across joined rows, and per-system count limits — are validated in the
application, so a naive read-validate-write sequence could interleave: two concurrent
writers could each pass validation on a stale snapshot and together commit a cycle, a
cross-system link, or an over-limit count.

**Required strategy (Phase B):** every hierarchy-mutating write (orbit insert/update/
delete; body insert whose type affects root/count rules; body/system deletion per
§5.14) runs inside one explicit transaction and acquires locks in a fixed order
*before* validating:

1. `SELECT system_id FROM systems WHERE system_id IN (:affected_systems)
   ORDER BY system_id FOR UPDATE` — a system-row lock serializes **all** hierarchy
   writes within that system. This is the simplest correct serialization point for
   cycles, same-system checks and counts: count invariants must see every committed
   sibling write, and the lock guarantees no other writer can commit changes to the
   system until this transaction ends.
2. Then lock the involved `celestial_bodies` rows (the body, its proposed parent, and
   the ancestors walked for cycle checks) in ascending `body_id` order `FOR UPDATE` —
   a fixed lock order prevents lock-order deadlocks between concurrent writers.
3. Run the pure validator (`orbit_rules`, §11) against this locked view; on success
   write; `COMMIT`.
4. Deadlock/lock-wait (SQLSTATE 40001 / ER 1213): bounded retry (max 3 attempts with
   small backoff), then fail with a diagnostic — bounded and deterministic per the
   AGENTS.md test-safety rules.

Notes:

- The server default isolation is REPEATABLE-READ (§2.4); `FOR UPDATE` reads always
  see the latest committed state, so validation cannot run on a stale snapshot once
  the locks are held.
- Alternative considered: running the whole transaction at `SERIALIZABLE` (broader
  range locks, same correctness, higher abort rate) — rejected as heavier than needed
  once the system-row lock exists. `LOCK IN SHARE MODE` is insufficient: count
  invariants require writers to be serialized, not merely readers.
- Residual risk: none for the invariants above — any writer mutating a system's
  hierarchy must hold that system's row lock for its whole transaction.
- Test requirements: P17 and N25 (§13) exercise two concurrent connections against
  the isolated test DB with controlled interleaving.

---

## 7. Persistent game-time (clock) contract

- **Representation:** `elapsed_game_us` BIGINT — exact integer microseconds since the
  game epoch. Range ±292,471 years; monotonic non-negative. DOUBLE is rejected for
  the accumulator (quantization/drift over long sessions); µs granularity is far
  beyond gameplay needs (orbital phases use `n·Δt` in code with DOUBLE math on
  integer-derived Δt).
- **Epoch:** `epoch_game_us` defines t = 0; written once at first initialization and
  immutable thereafter (app policy; a schema change would be a versioned migration).
- **Monotonicity:** DB CHECK (`>= 0`) plus app policy: the accumulator only ever
  increases. Persistence writes use an optimistic-concurrency single-row update:
  `UPDATE simulation_clock SET elapsed_game_us = :new, ... WHERE clock_id = 1 AND
  elapsed_game_us = :expected_old` — exactly one affected row is required; zero means
  a conflicting writer and forces reload. This makes double-advance and regressions
  detectable rather than silent.
- **Restart semantics:** on startup the app loads the singleton row and continues
  from `elapsed_game_us`; the clock is never reset by restart. Elapsed accumulated
  since the last persistence is lost on a crash — acceptable for this phase; the
  persistence cadence is runtime policy for a future assignment (the schema supports
  any cadence). `last_wall_persist_utc` is diagnostic only.
- **Scale:** `time_scale` (game seconds per wall second) with `scale_version`; a
  future rescale is a versioned migration that converts `elapsed_game_us`
  consistently. `contract_version` guards format evolution.
- **Data contract scope:** this assignment stores/persists the contract (load,
  advance-and-persist round trip); it does **not** implement the ticking runtime.

---

## 8. Catalog data vs game-ready orbits

Pipeline (documented here; the importer/generator themselves are future assignments):

1. **Ingest:** raw catalog facts → `catalog_observations` (source units, uncertainty,
   quality, `value_status`; unknown/missing values are stored as explicit NULL
   states — never 0, §5.8; never overwritten).
2. **Link:** matched system/body rows get `system_catalog_ids` /
   `body_provenance(origin='catalog')` references.
3. **Synthesize:** derive a **complete** game-ready orbit (all §5.7 columns) from the
   observations — e.g., period + mass estimates → a, e, M0; GM → mu. Where source
   facts are insufficient, the synthesizer fills gaps with deterministic, flagged
   estimates (`mu_source='estimated'/'generated'`, quality flags on values). The row
   is written with `orbit_provenance='catalog_derived'` and
   `derived_from_observation_id` where a direct source fact applies.
4. **Result:** `orbits` contains only complete, valid, game-ready rows. An observed
   but incomplete orbit (e.g., only a period is known) **has no `orbits` row** — it
   exists as observations until synthesis can produce a complete row or the system is
   marked not-game-ready. No partial-orbit state exists in `orbits`; this is the
   "incomplete observed vs complete game-ready" separation the assignment requires.

Non-orbiting roots (single-star roots, barycenters) simply have no orbit row (§6.1).

---

## 9. Provenance and generation summary

- **Source facts:** `catalog_sources` (catalog identity/version) +
  `catalog_observations` (per-fact value, unit, uncertainty, quality, ingest batch).
  Immutable; overrides are new rows (§5.8).
- **Object origin:** `body_provenance` (catalog/generated/manual + external IDs +
  run/seed), 1:1 per body, shape CHECK-enforced.
- **Generation:** `generation_runs` (generator key/version, seed, parameters JSON,
  status) + `body_provenance.body_seed` + UNIQUE(generation_run_id, body_seed) →
  idempotent re-runs, reproducible output, observed/generated coexistence (a system
  may mix catalog bodies and generated bodies; each carries its own provenance).
- **System-level catalog identity:** `system_catalog_ids` with per-source uniqueness.
- **Player-modified state:** future overlay tables; baselines stay immutable (policy
  documented in §5.10; nothing built now).

---

## 10. Migration design and recovery

### 10.1 Structure

- Directory `migrations/` (repo root; Phase B) with ordered files:
  - `V001__foundation.sql` — `game_constants` (+ idempotent seeds),
    `catalog_sources`, `generation_runs`.
  - `V002__bodies_and_orbits_core.sql` — `body_types` (+ seeds), `systems`,
    `system_catalog_ids`, `celestial_bodies`, `asteroid_field_properties`.
  - `V003__provenance_and_clock.sql` — `catalog_observations`, `orbits`,
    `body_provenance`, `simulation_clock`.
  (Order respects FK dependencies: `catalog_sources` is created in V001 before its
  referents (`system_catalog_ids` in V002; `catalog_observations`/`body_provenance`
  in V003); `orbits` follows `catalog_observations` and `celestial_bodies`;
  `body_provenance` follows `generation_runs`/`catalog_sources`/`celestial_bodies`;
  within each file, tables are created before the tables that reference them.)
- `schema_migrations` is bootstrapped by the runner with
  `CREATE TABLE IF NOT EXISTS` before applying files.

### 10.2 Runner semantics (application policy; no framework auto-migration)

1. Load applied versions + checksums from `schema_migrations`.
2. For each file in version order: if not applied → execute, then insert the history
   row (version, name, SHA-256 checksum, timestamp, tool ID) in the same connection
   session; if applied with the same checksum → skip (idempotent re-run); if applied
   with a **different** checksum → hard fail (tampered/edited migration).
3. Statements execute one at a time via prepared/regular execution; the runner splits
   on `;` boundaries carefully (no procedural SQL in migration files; seeds are
   plain `INSERT ... ON DUPLICATE KEY UPDATE`).
4. On failure: stop immediately, report version + statement + SQLSTATE, leave the
   database in its partial state, and require the documented recovery procedure —
   **no automatic rollback**, because MariaDB DDL implicitly commits and is not
   transactional.

### 10.3 Failure / partial-application behavior and recovery

- Because DDL auto-commits, a mid-file failure can leave some tables created.
  **No automatic destructive recovery:** the runner contains no DROP/DELETE/TRUNCATE
  statements and never attempts recovery on its own — it stops and reports (version,
  statement, SQLSTATE), leaving the database inspectable.
- Recovery options (runbook; each destructive option requires **separate explicit
  owner authorization**, distinct from the approval to apply migrations):
  a. **Forward-fix** (non-destructive, default): ship a new version (V00n+1) that
     completes/repairs the schema. Editing an already-applied file is forbidden
     (checksum mismatch fails closed).
  b. **Pre-apply backup + restore**: `mysqldump` the target database before applying
     (required prerequisite for the production apply, §10.4). Restoring overwrites
     all post-backup state — destructive — and may only be executed after explicit
     owner authorization for that specific restore.
  c. **Drop partially created tables and re-run from V001** (failed first apply on a
     verifiably empty database — the Phase B production case, currently 0 tables):
     destructive; requires separate explicit owner authorization **even though** the
     database is empty and the partial state is proven by the precondition check.
     Never performed automatically.
- A general "proceed with Phase B" approval does not authorize (b) or (c); each is a
  distinct decision (see also the test-DB cleanup authorization in §12(ii)).
- `log_bin=OFF` means no point-in-time recovery — backups are the only restore
  point; this is stated explicitly as a limitation.
- Repeatability: after a successful apply, re-running the runner is a no-op
  (all versions applied, checksums match) — verified as an acceptance case.

### 10.4 Production apply gate

Applying to `kepler1007` requires: (1) owner approval of this design; (2) owner
approval of the exact migration plan and account/provisioning (the current app user
has **no DDL rights** — §2.4); (3) a verified-empty precondition check; (4) a backup
taken first; (5) post-apply verification (schema version rows, expected
tables/columns/indexes/constraints present, **zero fixture rows**). No catalog or
game objects are inserted into production without separate approval.

---

## 11. Minimal C++ integration through HishaFramework

No ORM, no generator, no runtime. Smallest sufficient surface on the installed
public APIs (`IConnection`, prepared statements, `Parameter`/`Cell`, `Transaction`,
Host-configured `DatabaseModule` exactly as K1007-002 established):

### 11.1 Proposed files (Phase B)

| File | Purpose |
|---|---|
| `migrations/V001__foundation.sql`, `V002__bodies_and_orbits_core.sql`, `V003__provenance_and_clock.sql` | Versioned schema + idempotent seeds |
| `src/db/db_config.hpp` | `KEPLER_DB_*` / `KEPLER_TEST_DB_*` environment config parsing (names only; secrets via `ICredentialSource`/`SecretValue`; reuse K1007-002 pattern) |
| `src/db/migration_runner.hpp/.cpp` | Runner per §10 (bootstrap, ordering, checksums, history, failure reporting) |
| `src/db/orbit_rules.hpp/.cpp` | **Pure, DB-independent validation**: element ranges/normalization, type matrix, root rule, cycle detection (in-memory graph), same-system check given (body, parent) system IDs, count-limit checks |
| `src/db/universe_store.hpp/.cpp` | Minimal DAO over `IConnection`: `migrate()`, `save_system()` (transactional insert of system/bodies/orbits/field props/provenance, validated under the §6.6 locking protocol: system-row then body-row `FOR UPDATE` before validation), `load_system_graph()` (bodies + orbits + provenance reconstruction), `record_observation()`, `load_observations()`, `clock_load()/clock_advance_and_persist()` (optimistic-concurrency update), all prepared statements with typed parameters |
| `src/db/schema_migrate_tool.cpp` | Executable `kepler1007-schema-migrate`: applies migrations to the configured database; refuses to run without complete env; used for the owner-approved production apply and (against the test DB) in integration tests |
| `tests/test_orbit_rules.cpp` | Deterministic unit tests of `orbit_rules` — **no database, no env**; always registered |
| `tests/test_schema_live.cpp` | Opt-in isolated-DB integration tests (migration, fixtures, hierarchy reconstruction, negative cases, cleanup) — registered only with `KEPLER_ENABLE_SCHEMA_TESTS=ON` |
| `CMakeLists.txt`, `src/CMakeLists.txt`, `tests/CMakeLists.txt` | New option `KEPLER_ENABLE_SCHEMA_TESTS` (default OFF); new targets linking `HishaFramework::DatabaseHost` + `HishaFramework::MariaDB`; **T1–T4 and T6 definitions unchanged** |

### 11.2 Behavior guarantees

- Every SDK `Result` checked explicitly; no `assert` (Release-active checks), per
  AGENTS.md.
- Statements/results released before connection close; connection released before
  `host.shutdown()` (K1007-002 recipe ordering).
- Credentials only via environment → `ICredentialSource` → `SecretValue`; never
  printed/logged; error reporting uses `safe_message`/`operation` only.
- The live test binary **refuses to run** (non-zero exit, before any I/O) unless
  `KEPLER_TEST_DB_NAME` is set **and differs from `kepler1007`** (hard guard:
  integration tests can never target the production database), and all
  `KEPLER_TEST_DB_*` variables are present.
- Migration tool targets whatever database the env names; the production apply is
  gated by owner approval, not by code.

---

## 12. Test and verification environments (three, strictly separated)

### (i) Default deterministic tests — no database

`test_orbit_rules` runs in every Debug/Release CTest: range validation, normalization,
type matrix, root rule, cycle/self/cross-system rejection on in-memory graphs,
count-limit boundaries (12 planets OK / 13th rejected; 20 moons / 21st; 15 fields /
16th). No env, no network, no DB. Existing T1–T4 unchanged.

### (ii) Opt-in isolated live integration tests

- Dedicated build directory (e.g., `build/test-db`) configured with
  `-DKEPLER_ENABLE_SCHEMA_TESTS=ON` (default OFF everywhere else).
- Requires owner-provisioned **isolated test database** (proposed name
  `kepler1007_test`) and a dedicated account with rights **only on that database**
  (proposed `kepler1007_test_app@127.0.0.1`; provisioning details in §16 D9 — executed
  only after explicit owner approval).
- Env: `KEPLER_TEST_DB_HOST/PORT/NAME/USER/PASSWORD/CA_FILE` (same convention as
  K1007-002, distinct names so production config can never be picked up by
  accident). Hard guard rejects `KEPLER_TEST_DB_NAME=kepler1007`.
- Test flow: run migrations V001–V003 → insert fixtures (§14) → assert storage/
  retrieval fidelity and hierarchy reconstruction → exercise negative cases (§13),
  including the concurrency cases P17/N25 (two connections, controlled
  interleaving) → **cleanup**: drop all game tables (or the whole test database if
  provisioned disposable) → prove no residue via `information_schema` count = 0.
- Cleanup is a destructive operation. It is scoped to the isolated test database
  only and is authorized solely through the D9 provisioning approval (which must
  state explicitly that table drops in `kepler1007_test` are pre-authorized) or by
  separate explicit owner authorization; it never touches `kepler1007` or any other
  schema. Before any destructive statement, the test binary re-verifies the
  connected database name against the guard (§11.2).
- CTest `LABELS "schema-live"`; never registered in default Debug/Release suites;
  run separately with explicit target confirmation, per AGENTS.md test-safety rules
  (timeouts, no orphans).

### (iii) Production migration apply (one-time, owner-gated)

After separate explicit approval: precondition check (0 tables), backup
(`mysqldump kepler1007`), apply V001–V003 via the migration tool, verify
`schema_migrations` rows, expected tables/columns/indexes/constraints via
information_schema, **zero rows in every table**, re-run for idempotency. No
fixtures, no catalog data in production without separate approval.

---

## 13. Acceptance cases (positive and negative)

SQL-enforced cases are tested against real MariaDB in the isolated environment;
app-enforced cases are unit-tested (no DB) **and** integration-tested where a DB
round trip is involved. Every negative case must be *actually rejected* with the
expected error class — never assumed.

### Positive

| # | Case | Layer |
|---|---|---|
| P1 | Migrations V001–V003 apply cleanly to empty test DB; history rows recorded | SQL/runner |
| P2 | Migration re-run is a no-op (checksums match) | runner |
| P3 | Single-star system fixture stored and retrieved without loss (all elements, mu, epoch, qualities) | DAO |
| P4 | Binary system fixture: barycenter root, two stellar orbits, circumbinary planet, moon, asteroid field; hierarchy reconstructed unambiguously (parent chains, types, 1:1 field props) | DAO |
| P5 | Full orbit persistence/retrieval fidelity: DOUBLE values round-trip exactly (bit-identical or documented tolerance), angles canonical | DAO |
| P6 | Clock: init → advance → persist → reload round trip; elapsed monotonic; epoch immutable in practice | DAO |
| P7 | Clock optimistic-concurrency conflict detected (stale expected_old → 0 affected rows → reload) | DAO |
| P8 | Catalog observation with source unit/uncertainty/quality stored and retrieved | DAO |
| P9 | Generation run + body seeds stored; provenance shapes distinguishable (catalog vs generated vs manual) | DAO |
| P10 | Idempotent generation: re-run same (generator, version, seed) conflicts on UNIQUE, no duplicate bodies | SQL |
| P11 | Seed rows (constants, body types) idempotent across re-applies | SQL |
| P12 | Origin guarantee: second `is_origin=1` system rejected | SQL |
| P13 | Debug and Release: full default suite (T1–T4 + new rules test) passes; SDK/Connector resolve to installed prefixes (link.txt/ldd) | build |
| P14 | No credentials in any log/output/artifact (scan of captured output) | hygiene |
| P15 | Binary convention verification at multiple epochs (§6.4): barycentric consistency, relative separation, 180° phase opposition, equal periods, periodicity — computed test-side from stored rows only | test design |
| P16 | Unknown/missing facts preserved: `value_status='unknown'` and `'not_reported'` rows round-trip as NULL (never 0) and are distinguishable from `reported` facts | DAO/SQL |
| P17 | Concurrent hierarchy writers (§6.6): two connections serialize on the system-row lock; a valid concurrent insert and a conflicting insert resolve deterministically — no cycle, cross-system link, or over-limit count is ever persisted | DAO/SQL |

### Negative

| # | Case | Layer | Expected |
|---|---|---|---|
| N1 | Duplicate `internal_designation` | SQL UNIQUE | rejected |
| N2 | Duplicate (source_id, external_catalog_id) | SQL UNIQUE | rejected |
| N3 | Self-parenting orbit (`body_id = parent_body_id`) | SQL CHECK | rejected |
| N4 | `eccentricity` < 0, ≥ 1; `semi_major_axis_m` ≤ 0; `mu_m3_s2` ≤ 0; `epoch_game_us` < 0; angle out of range | SQL CHECK | rejected |
| N5 | Quality mismatch: `mass_quality='measured'` with NULL mass (and symmetric unknown-with-value) | SQL CHECK | rejected |
| N6 | Position: `unknown` quality with a non-NULL axis; non-unknown quality with all axes NULL | SQL CHECK | rejected |
| N7 | Observation with `value_status='reported'` but both or neither of value_double/value_text populated | SQL CHECK | rejected |
| N8 | Provenance shape violations (catalog without source; generated without run/seed; manual with links) | SQL CHECK | rejected |
| N9 | Orbit insert for nonexistent body/parent; orphan body (no system) | SQL FK | rejected |
| N10 | Deleting a parent body that still has orbiting children | SQL FK RESTRICT | rejected |
| N11 | Cross-system parent (`parent.system_id ≠ body.system_id`) | **app validation** | rejected with diagnostic |
| N12 | Cycle: orbit insert whose ancestor chain re-enters the body | **app validation** | rejected |
| N13 | Type-matrix violations: moon→star, planet→moon, star→planet, barycenter with an orbit row, field→planet | **app validation** | rejected |
| N14 | Root rule: a `planet` with no orbit row | **app validation** | rejected |
| N15 | Count limits: 13th planet / 21st moon / 16th field in one system | **app validation** | rejected |
| N16 | Incomplete game-ready orbit cannot be expressed (partial element set) — insert attempt fails on NOT NULL | SQL | rejected |
| N17 | `clock_id ≠ 1` second clock row | SQL CHECK/PK | rejected |
| N18 | Negative `elapsed_game_us` | SQL CHECK | rejected |
| N19 | Migration checksum tamper (applied file modified) → runner hard-fails | runner | rejected |
| N20 | Partial migration failure in test DB (deliberately broken variant file, bounded and deterministic) → runner stops, reports version/statement/SQLSTATE, database state inspectable; **no automatic recovery attempted**; any recovery (including drops in the test DB) only under the separate authorization of §10.3 | runner | controlled failure, no destructive action |
| N21 | Live test with `KEPLER_TEST_DB_NAME=kepler1007` | app guard | refuses before any I/O |
| N22 | Live test with missing env | app guard | refuses, names only |
| N23 | No test residue: after cleanup, `information_schema` shows 0 game tables in the test DB (and production DB verified untouched: still 0 tables until the approved production apply) | verification | proven |
| N24 | Observation with `value_status='unknown'` or `'not_reported'` but a value populated | SQL CHECK | rejected |
| N25 | Concurrent cycle attempt: two sessions insert complementary parent links that would close a cycle | app validation + §6.6 locking | one insert rejected; cycle never persisted |

---

## 14. Sample records (documentation only — fabricated test values, never production data)

Illustrative fixture for the isolated test DB. Constants: G = 6.67430e-11 m³/kg/s²;
1 AU = 1.495978707e11 m; M☉ = 1.98847e30 kg. All angles canonicalized. Epoch = 0.

### 14.1 Single-star system (`K1007-SAMPLE-A`)

Hierarchy: star (root) → planet b → moon b-I; asteroid field orbiting the star.

| Body | Type | Key facts | Orbit (parent) |
|---|---|---|---|
| S | star | mass 1.98847e30 kg (estimated), radius 6.957e8 m, luminosity 3.828e26 W, temp 5772 K, spectral `G2V` | — (root, at system position) |
| b | planet | mass 5.9722e24 kg (estimated), radius 6.371e6 m | a = 1.495978707e11 m, e = 0.0167, i = 0.1°, Ω = 10°, ω = 80°, M0 = 270°, mu = 1.32712e20 m³/s² (`catalog_gm`, solar GM), provenance `generated` |
| b-I | moon | mass 7.342e22 kg (estimated) | a = 3.844e8 m, e = 0.0549, i = 5.1°, Ω = 125°, ω = 334°, M0 = 12°, mu = 3.98600e14 m³/s² (`derived_from_parent_mass`), provenance `generated` |
| Field-1 | asteroid_field | inner 3.3e11 m, outer 4.1e11 m, density 1e-14 /m³ | a = 5.2e11 m, e = 0.09, i = 1.8°, Ω = 44°, ω = 160°, M0 = 200°, mu = 1.32712e20 (`derived_from_parent_mass`), provenance `generated` |

System position example: x = 1.0e17, y = −5.0e16, z = 2.5e16 m, quality `estimated`,
frame `kepler1007-inertial`.

### 14.2 Binary system (`K1007-SAMPLE-B`)

Masses: star A = 1.1 M☉ = 2.18732e30 kg; star B = 0.9 M☉ = 1.78962e30 kg;
M = 2.0 M☉ = 3.97694e30 kg. Relative orbit: a_rel = 3 AU = 4.48794e11 m, e = 0.3,
i = 0°, Ω = 0°, ω = 0°, M0_A = 0° (M0_B = 180°).

Derived (exact two-body, §6.4 rule 3):
- n² = G·M/a_rel³ = 2.65432e20 / 9.03943e34 = 2.93638e-15 s⁻² → P = 2π/n
  ≈ 1.15953e8 s ≈ 3.675 yr (checks against P² = a³/M in AU/M☉/yr: √(27/2) = 3.674 yr ✓).
- a_A = a_rel·M_B/M = 2.01957e11 m; a_B = a_rel·M_A/M = 2.46837e11 m.
- mu_A = G·M_B³/M² = 2.41875e19 m³/s²; mu_B = G·M_A³/M² = 4.41617e19 m³/s².
  (Both give P = 2π√(a_i³/mu_i) ≈ 1.15953e8 s — equal periods, as required.)

| Body | Type | Orbit (parent) |
|---|---|---|
| BC | barycenter | — (root; all qualities unknown, masses NULL) |
| A | star | parent BC; a = 2.01957e11, e = 0.3, i = 0, Ω = 0, ω = 0, M0 = 0, mu = 2.41875e19 (`derived_from_relative_orbit`) |
| B | star | parent BC; a = 2.46837e11, e = 0.3, i = 0, Ω = 0, ω = 0, M0 = 180, mu = 4.41617e19 (`derived_from_relative_orbit`) |
| c | planet (circumbinary) | parent BC; a = 8.97587e11 m (6 AU), e = 0.05, i = 2°, Ω = 90°, ω = 45°, M0 = 310°, mu = 2.65432e20 (`derived_from_parent_mass` ≈ G·(M_A+M_B)) |
| c-I | moon | parent c; a = 4.2e8 m, e = 0.02, i = 0.5°, Ω = 200°, ω = 15°, M0 = 95°, planet mass 1.8982e27 kg → mu = G·M = 1.26692e17 (`derived_from_parent_mass`) |
| Field-1 | asteroid_field | parent BC; inner 5.2359e11 m (3.5 AU), outer 6.2831e11 m (4.2 AU); a = 8.0e11 m, e = 0.04, i = 1°, Ω = 300°, ω = 70°, M0 = 45°, mu = 2.65432e20 (`derived_from_parent_mass`) |

Expected reconstructed hierarchy for `K1007-SAMPLE-B`:
`BC(root) ← {A, B, c, Field-1}`, `c ← c-I`. Single-star: `S(root) ← {b, Field-1}`,
`b ← b-I`.

Phase B verification (P15, §6.4) reconstructs A and B positions from these stored
rows at multiple epochs and checks barycentric consistency, relative separation,
180° phase opposition, and period agreement.

These are illustrative values for test fixtures only; they are not real catalog
facts and must never be inserted into the production database.

---

## 15. Phase B implementation plan (exact steps — NOT started)

Prerequisites: owner approval of §16 decisions; isolated test DB + account
provisioned (§12 ii); production migration approval (§10.4).

1. Create `migrations/V001..V003` SQL files per §10.1 (reviewed before execution).
2. Implement `src/db/db_config.hpp`, `migration_runner`, `orbit_rules`,
   `universe_store`, `schema_migrate_tool` per §11.
3. Implement `tests/test_orbit_rules.cpp` (deterministic) and
   `tests/test_schema_live.cpp` (gated) per §12/§13.
4. Update the three CMakeLists (new option/targets; T1–T4/T6 untouched).
5. Configure/build Debug and Release with the externally supplied prefixes
   (same commands as K1007-002, `-DCMAKE_PREFIX_PATH=...` and
   `-DMariaDBConnectorC_ROOT=...` on the command line only).
6. Run default CTest in Debug and Release (existing 4/4 + new rules test; no DB).
7. In the isolated test DB build: run migration + fixture + negative + cleanup +
   residue-proof cases (§13), recording actual SQL outcomes and row counts.
8. Verify SDK/Connector origin (link.txt/ldd), no hardcoded prefixes/secrets,
   `git diff --check`, hygiene; preserve `.local/`, `sessions/`, prior assignments.
9. **Stop.** Production apply to `kepler1007` only after the distinct owner
   approval in §10.4; then verify schema + zero fixture rows and record evidence.
10. Record evidence under `assignments/K1007-003/evidence/`; update the register.

Commands will mirror K1007-002's (ctest with `timeout --kill-after=5s`, dedicated
build dirs under `build/`, no staging/commits).

---

## 16. Owner decisions requiring approval

| ID | Decision | Proposal | Alternative considered |
|---|---|---|---|
| D1 | Overall schema design (13 tables, §5) and conventions (§3) | Approve as designed | Reduce/extend tables |
| D2 | Unit system | SI (m, kg, s, degrees); conversions at ingest | AU/Earth/solar-day units (rejected: mixed-unit mechanics errors) |
| D3 | Clock representation | µs BIGINT accumulator, singleton row, optimistic-concurrency persistence | DOUBLE seconds (drift/quantization); ms (less headroom) |
| D4 | Frame declaration | Single global `kepler1007-inertial`, per-row column + CHECK; partial/unknown position rules §3.2 | Per-system frame lookup table (overkill now) |
| D5 | Hierarchy roots | Single star = root (no barycenter); binary = barycenter root; barycenter positions computed, not stored; planet–moon barycenter deferred | Always create system barycenter |
| D6 | mu storage | Per-orbit `mu_m3_s2` + `mu_source` + documented derivations (§6.4); G in `game_constants` | Store masses only and derive in code (slower, less explicit) |
| D7 | Same-system/cycle/type enforcement | App-layer validation (tested) mandatory, executed inside transactions with deterministic row locking (§6.6); **optional** DB trigger for same-system as defense-in-depth | Triggers only (harder to test/maintain); SERIALIZABLE-wide transactions (heavier); app validation without locking (race-prone) |
| D8 | Deletion policy | App-orchestrated leaf-first; parent RESTRICT; cascade behavior verified in Phase B test DB | All-CASCADE (silent hierarchy breakage) |
| D9 | Isolated test DB provisioning | Create `kepler1007_test` + `kepler1007_test_app@127.0.0.1` with rights **only** on that database; owner (or explicitly authorized agent) executes; disposable | Reuse `kepler1007` (forbidden for fixtures) |
| D10 | Production migration account | `kepler1007_app` has no DDL rights. Options: (a) owner grants temporary DDL (CREATE/ALTER/INDEX/DROP/REFERENCES) on `kepler1007.*` for the apply, then revokes; (b) separate one-time migration account. Recommend (a) with revoke, plus pre-apply backup | Keep DML-only user and have owner run SQL manually |
| D11 | Catalog observation model | EAV (`property_key`/value/unit/uncertainty/quality) with `value_status` ('reported'/'unknown'/'not_reported') preserving unknown/missing facts as NULL (§5.8); `catalog_sources` one row per catalog release, UNIQUE(source_key, catalog_version) (§5.13) | Wide typed tables per catalog; single-version source rows |
| D12 | Universe membership | `membership_status` ENUM column on `systems`; manifest table deferred | Separate `universe_manifest` table now |
| D13 | Collations | ascii/`ascii_bin` for keys/codes; utf8mb4 default for names | All-default collation (case-insensitive keys risk) |
| D14 | Phase B file layout | `migrations/` at repo root; `src/db/`; test names `kepler_validation_orbit_rules`, `kepler_schema_live_integration`; option `KEPLER_ENABLE_SCHEMA_TESTS` | Different names/locations |

---

## 17. Boundaries honored during Phase A

- No DDL, DML, migrations, database/user/server changes: **none performed**. The only
  live activity was the owner-approved read-only inspection (§2.4).
- No application/build/test code edits; no NASA import; no generator/orbital engine;
  no staging/commits; no destructive cleanup.
- `.local/`, `sessions/`, prior assignments, SDK installations untouched;
  `.local/database.env` never opened (credentials sourced into the environment only,
  never displayed).
- Revision 2 (owner review corrections) changed only this proposal and the progress
  register: no application/build/test code edits, no DDL/DML, no database objects,
  no migrations, no test-database provisioning of any kind.
- Repository state at end of Phase A: only untracked `assignments/K1007-003/`
  (this proposal + progress register).

## 18. Next action

**STOP.** Owner review requested for: the revised schema design (§5–§9, revision 2),
decisions D1–D14 (§16), the test-database strategy (§12), and the production
migration gate (§10.4). No Phase B work begins without explicit approval.
