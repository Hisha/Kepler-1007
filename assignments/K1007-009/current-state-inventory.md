# K1007-009 — Current-state schema and data-flow inventory (REQ-009-002)

Everything in §1 is quoted from the actual migration files read this session
(`migrations/V001__foundation.sql`, `V002__bodies_and_orbits_core.sql`,
`V003__provenance_and_clock.sql`). Everything in §2 is read from actual
source this session. Claims inherited from earlier assignments are marked
**[inherited]**.

## 1. Actual schema (13 tables; exact definitions from migration source)

### 1.1 V001 — foundation

**`game_constants`** — physics constants (seeded; 12 rows per K1007-004
evidence). Keyed constant table; read-only for generation.

**`catalog_sources`** — provenance of catalog releases:

| column | definition |
|---|---|
| `source_id` | BIGINT UNSIGNED PK AUTO_INCREMENT |
| `source_key` | VARCHAR(64) ascii_bin, NOT NULL |
| `display_name` | VARCHAR(128) NOT NULL |
| `catalog_version` | VARCHAR(64) ascii_bin NOT NULL (format `YYYYMMDDTHHMMSSZ`) |
| `description` | VARCHAR(255) NULL |
| `created_at`/`updated_at` | DATETIME(6) defaults |
| keys | `UNIQUE uq_catalog_sources_release (source_key, catalog_version)` |

**`generation_runs`** — deterministic-run identity:

| column | definition |
|---|---|
| `run_id` | BIGINT UNSIGNED PK AUTO_INCREMENT |
| `generator_key` | VARCHAR(64) ascii_bin NOT NULL |
| `generator_version` | VARCHAR(32) ascii_bin NOT NULL |
| `seed` | BIGINT UNSIGNED NOT NULL |
| `parameters` | LONGTEXT NULL, `CHECK parameters IS NULL OR json_valid(parameters)` |
| `status` | ENUM('planned','running','completed','failed','abandoned') DEFAULT 'planned' |
| `created_at`/`completed_at` | DATETIME(6) |
| keys | `UNIQUE uq_generation_run_triple (generator_key, generator_version, seed)` |

### 1.2 V002 — bodies and orbits core

**`body_types`** — type_key keyed seed table (5 rows incl. star/planet;
`asteroid` **not** seeded — K1007-006 schema-review §6.1 proposes it as DML).

**`systems`**:

| column | definition |
|---|---|
| `system_id` | BIGINT UNSIGNED PK AUTO_INCREMENT |
| `internal_designation` | VARCHAR(32) ascii_bin NOT NULL, `UNIQUE uq_systems_designation` |
| `display_name` | VARCHAR(128) NULL |
| `membership_status` | ENUM('candidate','selected','retired') DEFAULT 'candidate' |
| `is_origin` | TINYINT(1) NOT NULL DEFAULT 0, CHECK IN (0,1); `origin_unique` GENERATED STORED column enforces at most one origin system (`uq_systems_origin`) |
| `position_frame` | VARCHAR(32) ascii_bin NOT NULL DEFAULT 'kepler1007-inertial', CHECK ∈ ('kepler1007-inertial') |
| `position_x/y/z_m` | DOUBLE NULL |
| `position_quality` | ENUM('exact','measured','estimated','generated','unknown') DEFAULT 'unknown', with paired NULL CHECKs |

**`system_catalog_ids`** — (system_id, source_id, external designation) link
between internal systems and catalog identities (FKs to systems/catalog_
sources).

**`celestial_bodies`**:

| column | definition |
|---|---|
| `body_id` | BIGINT UNSIGNED PK AUTO_INCREMENT |
| `system_id` | BIGINT UNSIGNED NOT NULL, FK → systems, `ON DELETE CASCADE`, `UNIQUE KEY uq_bodies_system_designation (system_id, local_designation)` |
| `type_key` | VARCHAR(32) ascii_bin NOT NULL, FK → body_types `ON DELETE RESTRICT` |
| `local_designation` | VARCHAR(64) ascii_bin NULL |
| `display_name` | VARCHAR(128) NULL |
| `mass_kg` | DOUBLE NULL, CHECK > 0 when present |
| `mass_quality` / `radius_quality` / `luminosity_quality` / `temperature_quality` | ENUM('measured','estimated','generated','unknown') with paired value/quality CHECKs (quality ≠ 'unknown' ⟺ value present, and vice versa) |
| `radius_m`, `luminosity_w`, `temperature_k` | DOUBLE NULL, CHECK > 0 when present |
| `spectral_class` | VARCHAR(16) ascii_bin NULL |

**`asteroid_field_properties`** — per-belt generated statistics (no
per-asteroid structure; see K1007-006 schema-review §4 row 7).

### 1.3 V003 — provenance and clock

**`catalog_observations`** — the immutable NASA observation layer:

| column | definition |
|---|---|
| `observation_id` | BIGINT UNSIGNED PK AUTO_INCREMENT |
| `source_id` | BIGINT UNSIGNED NOT NULL, FK → catalog_sources `ON DELETE RESTRICT` |
| `external_object_id` | VARCHAR(128) NOT NULL (catalog pl_name/hostname identity) |
| `subject_system_id` | BIGINT UNSIGNED NULL, FK → systems `ON DELETE SET NULL` |
| `subject_body_id` | BIGINT UNSIGNED NULL, FK → celestial_bodies `ON DELETE SET NULL` |
| `property_key` | VARCHAR(64) ascii_bin NOT NULL (e.g. `pl_orbsmax`, `st_mass`) |
| `value_status` | ENUM('reported','unknown','not_reported') DEFAULT 'reported' |
| `value_double` / `value_text` | DOUBLE NULL / VARCHAR(255) NULL — shape CHECK: 'reported' ⇒ exactly one of them; non-'reported' ⇒ both NULL |
| `unit` | VARCHAR(32) ascii_bin NULL |
| `uncertainty_double` | DOUBLE NULL |
| `uncertainty_kind` | ENUM('none','absolute','sigma','fractional','unknown') DEFAULT 'unknown' |
| `observed_at` | DATE NULL |
| `quality` | ENUM('measured','estimated','modeled','reported','unknown') DEFAULT 'unknown' |
| `ingest_batch` | VARCHAR(64) ascii_bin NULL |
| keys | `KEY idx_obs_source_object (source_id, external_object_id)`, `idx_obs_subject_system`, `idx_obs_subject_body` |

**`orbits`** — one row per body (current, unmodified):

| column | definition |
|---|---|
| `orbit_id` | BIGINT UNSIGNED PK AUTO_INCREMENT |
| `body_id` | BIGINT UNSIGNED NOT NULL, FK → celestial_bodies `ON DELETE CASCADE`, `UNIQUE uq_orbits_body (body_id)` |
| `parent_body_id` | BIGINT UNSIGNED NOT NULL, FK → celestial_bodies `ON DELETE RESTRICT`, `KEY idx_orbits_parent` |
| `semi_major_axis_m` | DOUBLE NOT NULL, CHECK > 0 |
| `eccentricity` | DOUBLE NOT NULL, CHECK 0 ≤ e < 1 |
| `inclination_deg` | DOUBLE NOT NULL, CHECK 0 ≤ i ≤ 180 |
| `lon_asc_node_deg` | DOUBLE NOT NULL, CHECK 0 ≤ Ω < 360 |
| `arg_periapsis_deg` | DOUBLE NOT NULL, CHECK 0 ≤ ω < 360 |
| `mean_anomaly_at_epoch_deg` | DOUBLE NOT NULL, CHECK 0 ≤ M0 < 360 |
| `epoch_game_us` | BIGINT NOT NULL, CHECK ≥ 0 |
| `mu_m3_s2` | DOUBLE NOT NULL, CHECK > 0 |
| `mu_source` | ENUM('catalog_gm','derived_from_parent_mass','derived_from_relative_orbit','generated','estimated') NOT NULL |
| `orbit_provenance` | ENUM('catalog_derived','generated','adjusted','manual') NOT NULL — **single coarse per-row flag** |
| `derived_from_observation_id` | BIGINT UNSIGNED NULL, FK → catalog_observations `ON DELETE SET NULL`, `KEY idx_orbits_derived_obs` — **single dominant-observation FK** |
| `created_at`/`updated_at` | DATETIME(6) defaults |
| other | `CHECK body_id <> parent_body_id` |

**`body_provenance`** — per-body origin record:

| column | definition |
|---|---|
| `body_id` | BIGINT UNSIGNED PK, FK → celestial_bodies `ON DELETE CASCADE` |
| `origin` | ENUM('catalog','generated','manual') NOT NULL |
| `source_id` | BIGINT UNSIGNED NULL, FK → catalog_sources `ON DELETE RESTRICT`, `KEY idx_prov_source` |
| `external_object_id` | VARCHAR(128) NULL |
| `generation_run_id` | BIGINT UNSIGNED NULL, FK → generation_runs `ON DELETE RESTRICT` |
| `body_seed` | BIGINT UNSIGNED NULL |
| `ingested_at` | DATETIME(6) NULL |
| `notes` | VARCHAR(255) NULL |
| keys | `UNIQUE uq_prov_run_seed (generation_run_id, body_seed)` |

**`simulation_clock`** — singleton (CHECK clock_id = 1): `contract_version`,
`epoch_game_us`, `elapsed_game_us` (CHECK ≥ 0), `time_scale` (CHECK > 0),
`scale_version`, `last_wall_persist_utc`.

**`schema_migrations`** — bootstrapped by `src/db/migration_runner.cpp`:
version, checksum (SHA-256), applied state; checksum mismatch on an applied
version is a hard fail; no automatic rollback (MariaDB DDL implicitly
commits) — per `src/db/migration_runner.hpp` header contract.

## 2. Data flow, traced end to end (actual source)

### 2.1 Acquisition and snapshot (K1007-004)

NASA Exoplanet Archive TAP sync query (exact pinned query in
`assignments/K1007-004/catalog-mapping-and-selection.md` §3) → CSV snapshot
→ **pinned artifact** `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz`
(sha256 + byte pin in sidecar; re-verified this session —
`evidence/preflight.md` §4). One row per confirmed planet (6,477 rows);
`*_err1`/`*_err2` 1σ bounds (D-ERRSIGN), `*_reflink` reference provenance
columns, `hostname`/`pl_name` identity. **[inherited: K1007-004
final-report §2–§5]**

### 2.2 Parse and normalize (`src/catalog/`)

`csv_parser.cpp` (RFC 4180, exact header match, fail-closed) →
`normalize.cpp` (strict parsing with per-column sanity bounds, D-ERRSIGN
uncertainty encoding, unit literals; empty cell = `value_status
'not_reported'`, never zero; malformed/out-of-bounds non-empty =
property-level rejection with reason). Output: `ObservationRecord`s with
`ObservedValue` states Missing/Malformed/Observed
(`src/catalog/normalize.hpp` header contract, read this session).

### 2.3 Selection and import (`src/catalog/selection.cpp`, `importer.cpp`)

Deterministic 101-system selection (slot 0 = Kepler-1007 reserved; rejection
rules R1–R7 with recorded reason strings; 218 rejections / 99 eligible / 2
excluded for the current snapshot — K1007-008 re-confirmed). Importer
(`src/catalog/importer.hpp` header, read this session): **initialization
only**; INSERT statements only (no UPDATE/DELETE — asserted by
`test_importer_write_policy`); refuses when any catalog table is non-empty
(second-init refusal); ONE all-or-nothing transaction; writes
`catalog_sources`, `systems`, `system_catalog_ids`, `celestial_bodies`,
`body_provenance`, `catalog_observations` (grep-verified: the only INSERT
targets are those six tables + source); **D-ORBITS: no `orbits` rows are
written, ever**; positions stay NULL/'unknown' (D-POSITION). **[live row
counts inherited: K1007-004 final-report §6 — 8,514 rows; not re-verified,
no DB access]**

### 2.4 Eligibility (`src/generation/eligibility.hpp/.cpp`, K1007-007)

R-ELIG-01: eligible iff `st_mass` Observed, finite, > 0, in config plausibility
window [0.008, 300] M☉. Reason codes: `host_mass_observed`,
`host_mass_unavailable`, `host_mass_malformed`, `host_mass_out_of_range`,
`host_mass_invalid`, `duplicate_hostname`, `missing_hostname`
(`assignments/K1007-007/contracts.md` §3.3, implemented and tested by
`kepler_validation_generation`). No 1 M☉ substitution; no Teff-derived mass
promotion. Exclusion never deletes records. Output shape-compatible with the
proposed `catalog_eligibility` table (K1007-006 schema-review §6.4) but
**in-memory only** — no table exists.

### 2.5 Completion (`src/generation/completion.hpp/.cpp`, read this session)

Per eligible planet → `OrbitDraft` (state Completed/Uncompleted/Blocked):

- element values `semi_major_axis_m, eccentricity, inclination_deg,
  lon_asc_node_deg, arg_periapsis_deg, mean_anomaly_at_epoch_deg,
  epoch_game_us (int64), mu_m3_s2` + `mu_source` string
  (`derived_from_relative_orbit` | `derived_from_parent_mass`);
- `dominant_observation_key` (R-CMP-REC fixed order [pl_orbsmax, pl_orbper,
  pl_orbtper, pl_orbeccen, pl_orbincl]) — the future
  `derived_from_observation_id` binding point;
- `elements[8]`: `ElementProvenance { element_key, provenance_class ∈
  {Observed,Derived,Estimated,Generated}, source_observation_key?,
  formula_id?, reference_frame ∈ {NotApplicable, Sky, SystemPlane,
  UnspecifiedCompletion}, assumption_note?, uncertainty?,
  uncertainty_kind? }` with constructor-enforced shape CHECKs mirroring the
  proposed DDL (`completion.hpp:54-79`);
- `flags` (e.g. `mu_crosscheck_mismatch`, `low_quality_tperi`,
  `normalization_guard:<element>`) — values are **never changed by a flag**;
- `derived_value_notes` (e.g. P derived under R-CMP-P1);
- `run_context` (algorithm version + `config_identity()` sha256 + seed +
  subseeds).

Current snapshot results (K1007-008, re-confirmed by the observed CTest
acceptance runs): 101 selected, 218 rejections, 99 eligible, 2 excluded
hosts (`2MASS J11011926-7732383`, `2MASS J16262785-2625152`;
`host_mass_unavailable`), 213 Completed drafts, 21 `mu_crosscheck_mismatch`
flags, 1 `low_quality_tperi` (BD+15 2375 b).

### 2.6 Preview CLI (`src/preview/`, K1007-008)

`kepler1007-orbit-preview` links **only the pure core** (no SDK/DB/CURL/
network — K1007-008 final-report §4 ldd evidence). Read-only rendering of
eligibility + completion results; JSON schema `k1007-orbit-preview/1`; exit
codes 0/2/3/4/5. It is the only consumer surface of the drafts today; there
is **no write path of any kind** from drafts to a database.

### 2.7 Validation (`src/db/orbit_rules.hpp/.cpp`)

Pure hierarchy + element validator: R1 type matrix (star→barycenter;
planet→star/barycenter; moon→planet/barycenter; asteroid_field→star/barycenter;
barycenter root-only), R2 root rule, R3 same-system, R4 acyclic depth-bounded,
R5 count limits (0–12 planets, 0–20 moons, 0–15 asteroid fields per system),
R6 element ranges (mirrors the `orbits` CHECKs). Every Completed draft is
re-validated with R6 before emission (`completion.cpp:570-595` per
K1007-008 audit). **No asteroid type in the R1 matrix yet** (K1007-006
schema-review §4.2 item 2 pairs the `asteroid` body_types seed with an R1
extension).

### 2.8 Store layer (K1007-003, existing)

`src/db/universe_store.hpp`: transactional hierarchy writer with locking
protocol (SELECT … FOR UPDATE ordered by system_id then body_id, validate
with orbit_rules, INSERT, COMMIT; SQLSTATE 40001 bounded retry ≤ 3). It
writes bodies + orbits for the **game hierarchy**, not catalog drafts; it is
the closest existing write-path pattern for any future persistence slice.

## 3. Gap analysis: representable vs missing vs conflicting

| # | Item | Current schema | Verdict |
|---|---|---|---|
| G1 | Per-element provenance (8 classes per row) | `orbits.orbit_provenance` single ENUM + single `derived_from_observation_id` | **Missing** — structurally cannot express mixed-source honesty (K1007-006 R10). Proposed table: `orbit_element_provenance` (K1007-006 §6.3); refined proposal here: `persistence-contracts.md` §4 |
| G2 | Durable eligibility decisions | none (run reports / in-memory only) | **Missing** — proposed `catalog_eligibility` (K1007-006 §6.4); PK revision issue analyzed in `persistence-contracts.md` §7 |
| G3 | Orbit solution identity (which source solution a and P came from) | none — reflinks are per-observation columns, not modeled | **Missing** — required by hybrid policy C; proposed `orbit_solutions` + observation-level solution keys (`persistence-contracts.md` §5) |
| G4 | Scientific warnings with severity + reproducible diagnostics | none (flags are draft-only strings) | **Missing** — proposed `orbit_scientific_warnings` (`persistence-contracts.md` §8) |
| G5 | Orbit lifecycle (draft/reviewed/applied/superseded) | `orbits` has no status column; `body_provenance.origin` is coarse | **Missing/conflicting** — `orbits` as-is is an applied-state table; draft lifecycle needs a separate layer, not a mutation of `orbits` semantics (`persistence-contracts.md` §9) |
| G6 | Frame per element | `orbits` has no frame columns; sky vs system_plane distinction unrepresentable in a single row | **Missing** — carried per-element in provenance table only; `orbits` row must never be read as single-frame (K1007-008 ref-frame §1.3) |
| G7 | Belt membership / individual asteroids | `asteroid_field_properties` has no per-asteroid structure; no `belt_members` | **Missing by design** (Approach B deferred); design-only support in `persistence-contracts.md` §11 |
| G8 | `mu_source` value-set mismatch | DDL ENUM has 5 values incl. `catalog_gm`/`generated`/`estimated`; the completion core emits only the two `derived_from_*` values | **Conflict (minor)** — surplus ENUM values are legal-but-unused; flagged in `frame-epoch-compatibility.md` §8 M2 |
| G9 | Draft epoch vs clock | all drafts `epoch_game_us = 0`; `simulation_clock` tracks game time separately | Compatible; no change proposed (K1007-006 §6.5) |
| G10 | Run identity for eligibility/provenance rows | `generation_runs` exists (uq triple + json params) | **Representable** — reuse; config identity + snapshot pin added via `parameters` JSON (no DDL change to generation_runs) |

## 4. Identity, hierarchy, clock, and versioning facts (observed)

- **Observed-vs-generated identity**: `celestial_bodies.local_designation`
  + `uq_bodies_system_designation`; catalog identity via
  `system_catalog_ids`/`catalog_observations.external_object_id`; generated
  bodies carry `body_provenance(origin='generated', generation_run_id,
  body_seed)` with `uq_prov_run_seed`. Internal names for generated
  companions (K1007-006 OQ decision) are designation-level, not schema-level.
- **Parent hierarchy**: `orbits.parent_body_id` self-FK with RESTRICT;
  R1/R2/R4 validator rules; barycenters are root-only; one orbit row per body
  (`uq_orbits_body`).
- **Stellar/barycenter handling**: stars orbit barycenters; planets orbit
  stars or barycenters; multi-star systems currently map all planets to the
  (single) stellar body — hierarchical multi-star support is phased
  (K1007-006 OQ-3), not schema-blocked.
- **Game clock**: `simulation_clock` singleton, `epoch_game_us` +
  `elapsed_game_us` + `time_scale`; the BJD anchor E0 = 2450000.0 is a
  **config** constant (`config.hpp:63-65`), not stored in the clock table
  (K1007-006 §6.5: no clock change proposed).
- **Deterministic generation metadata**: `generation_runs(generator_key,
  generator_version, seed)` unique triple + `parameters` JSON; subseed
  derivation and canonical-text serialization are the determinism contract
  (`src/generation/canonical.hpp`, `contracts.md` §4.5).
- **Schema versioning**: `schema_migrations` with SHA-256 checksum hard-fail
  semantics; migrations are append-only versioned files; DDL applies with
  implicit commit (no transactional DDL rollback in MariaDB).