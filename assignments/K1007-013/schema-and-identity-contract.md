# K1007-013 — Schema and identity contract (Phase 1/2 design of record)

Assignment: `assignments/K1007-013/assignment.md` (REQ-013-004, REQ-013-005).
Status: **DESIGN OF RECORD** for migration `migrations/V009__moon_population.sql`
and the moon persistence engine.

## 1. Reuse decisions (existing V001–V008 contracts)

| Need | Existing surface | Decision |
|---|---|---|
| Moon body rows | `celestial_bodies` (type_key='moon' seeded in V002; mass/radius + quality enums; UNIQUE(system_id, local_designation)) | **Reuse unchanged.** Moon rows carry `mass_quality='generated'`, `radius_quality='generated'`; NULL luminosity/temperature stay NULL/'unknown'. |
| Moon orbits | `orbits` (V003; `mu_source` enum includes 'generated'; `orbit_provenance` enum includes 'generated'; element CHECK ranges; UNIQUE(body_id); parent FK) | **Reuse unchanged.** Moon orbit rows: `mu_source='generated'`, `orbit_provenance='generated'`, `derived_from_observation_id=NULL`. |
| Body provenance | `body_provenance` (V003; origin='generated' requires (generation_run_id, body_seed); UNIQUE(run, seed)) | **Reuse unchanged.** One row per moon body: origin='generated', run = the moon-populate run, body_seed = the per-moon `moon_seed`. source_id NULL (not catalog-derived). |
| Run identity | `generation_runs` (V001; UNIQUE(generator_key, generator_version, seed); JSON parameters) | **Reuse.** One run row: ('moon-populate', '0.1.0', seed), parameters = canonical config JSON incl. config_identity. |
| Scientific warnings | `orbit_scientific_warnings` (V006) is FK-bound to `orbit_solutions` (NOT NULL solution_id) | **Does not fit** generated moons (no solution layer). New additive table below. |
| Planet-level decisions/skips | `catalog_eligibility` (V007) is hostname-keyed catalog-run scoped | **Does not fit** per-planet moon outcomes. New additive table below. |
| Per-moon stable identity + canonical hash | none (body_provenance has seed but no canonical hash/policy/config identity) | New additive table below. |

No existing table or migration is modified. No NASA source table
(`catalog_observations`, `catalog_sources`, `systems`, `system_catalog_ids`,
`catalog_eligibility`) is ever written by the moon engine. Existing observed
planet rows (`celestial_bodies` planet rows, their `orbits` rows,
`orbit_solutions`) are SELECT-only inputs.

## 2. Additive migration `V009__moon_population.sql`

Three new tables (the smallest set covering moon-specific attributes,
per-moon identity/canonical hash, parent association, planet-level outcomes,
and warnings — REQ-013-004):

### 2.1 `moon_population_entries` — per-moon record

```sql
CREATE TABLE moon_population_entries (
    entry_id          BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    body_id           BIGINT UNSIGNED NOT NULL,
    generation_run_id BIGINT UNSIGNED NOT NULL,
    parent_body_id    BIGINT UNSIGNED NOT NULL,
    moon_seed         BIGINT UNSIGNED NOT NULL,
    policy_version    VARCHAR(32)  ascii NOT NULL,
    config_identity   CHAR(64)     ascii NOT NULL,
    canonical_hash    CHAR(64)     ascii NOT NULL,
    created_at        DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (entry_id),
    UNIQUE KEY uq_moon_entries_body (body_id),
    UNIQUE KEY uq_moon_entries_run_seed (generation_run_id, moon_seed),
    KEY idx_moon_entries_parent (parent_body_id),
    CONSTRAINT fk_moon_entries_body FOREIGN KEY (body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE CASCADE,
    CONSTRAINT fk_moon_entries_run FOREIGN KEY (generation_run_id)
        REFERENCES generation_runs (run_id) ON DELETE RESTRICT,
    CONSTRAINT fk_moon_entries_parent FOREIGN KEY (parent_body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE RESTRICT,
    CONSTRAINT ck_moon_entries_hash CHECK (canonical_hash REGEXP '^[0-9a-f]{64}$'),
    CONSTRAINT ck_moon_entries_config CHECK (config_identity REGEXP '^[0-9a-f]{64}$')
) ENGINE=InnoDB;
```

- `UNIQUE(body_id)` makes duplicate-moon inserts impossible at the schema
  level (rerun collision guard).
- `UNIQUE(run, moon_seed)` mirrors the body_provenance recovery unit:
  entry present + canonical_hash equal ⇒ idempotent skip; entry present +
  different hash ⇒ CONFLICT (refuse, owner review) — a changed policy/seed is
  a NEW run identity, never a silent overwrite (REQ-013-005).

### 2.2 `moon_population_outcomes` — per-planet decision record

```sql
CREATE TABLE moon_population_outcomes (
    outcome_id        BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    generation_run_id BIGINT UNSIGNED NOT NULL,
    parent_body_id    BIGINT UNSIGNED NOT NULL,
    decision          ENUM('moons_generated','zero_moons','skipped') NOT NULL,
    reason_code       VARCHAR(64) ascii NULL,
    moon_count        SMALLINT UNSIGNED NOT NULL DEFAULT 0,
    inputs_hash       CHAR(64) ascii NOT NULL,
    notes             VARCHAR(255) NULL,
    created_at        DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (outcome_id),
    UNIQUE KEY uq_moon_outcomes_run_parent (generation_run_id, parent_body_id),
    CONSTRAINT fk_moon_outcomes_run FOREIGN KEY (generation_run_id)
        REFERENCES generation_runs (run_id) ON DELETE RESTRICT,
    CONSTRAINT fk_moon_outcomes_parent FOREIGN KEY (parent_body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE RESTRICT,
    CONSTRAINT ck_moon_outcome_shape CHECK (
        (decision = 'skipped' AND reason_code IS NOT NULL AND moon_count = 0)
        OR (decision <> 'skipped' AND reason_code IS NULL)),
    CONSTRAINT ck_moon_outcome_count CHECK (moon_count <= 20),
    CONSTRAINT ck_moon_outcome_inputs_hash CHECK (inputs_hash REGEXP '^[0-9a-f]{64}$')
) ENGINE=InnoDB;
```

- One row per considered planet (every active-orbit planet appears exactly
  once per run; generated, zero, and skipped all recorded — the audit trail
  for "never block the whole generation because some systems lack inputs").
- Decision semantics: `skipped` = structurally ineligible (reason_code from
  the policy set, moon_count = 0); `zero_moons` = eligible planet whose
  deterministic population draw was zero (reason_code NULL);
  `moons_generated` = ≥ 1 moon. `notes` records deterministic adjustments
  such as stability trimming.
- `inputs_hash` = canonical hash of the planet's input state (identity,
  mass, radius-or-assumption, orbit elements, mu, epoch, parent mass):
  rebuild comparison and conflict detection key.

### 2.3 `moon_population_warnings` — per-moon scientific warnings

```sql
CREATE TABLE moon_population_warnings (
    warning_id    BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    entry_id      BIGINT UNSIGNED NOT NULL,
    warning_code  VARCHAR(64) ascii NOT NULL,
    severity      ENUM('info','warn','error') NOT NULL DEFAULT 'warn',
    inputs_summary VARCHAR(512) NULL,
    diagnostics_json LONGTEXT NULL,
    created_at    DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (warning_id),
    UNIQUE KEY uq_moon_warnings_entry_code (entry_id, warning_code),
    CONSTRAINT fk_moon_warnings_entry FOREIGN KEY (entry_id)
        REFERENCES moon_population_entries (entry_id) ON DELETE CASCADE,
    CONSTRAINT ck_moon_warn_diag_json CHECK (diagnostics_json IS NULL
        OR json_valid(diagnostics_json))
) ENGINE=InnoDB;
```

Warning codes emitted by the policy: `parent_radius_assumed`,
`density_assumed`, `synthetic_phase`, `inclination_plane_assumed`,
`large_satellite_exception`.

## 3. Natural keys and identity chain

```
generation_runs (moon-populate, 0.1.0, seed)
   └─ moon_population_entries (body_id, moon_seed, canonical_hash)
        ├─ celestial_bodies  (moon body; UNIQUE(system_id, local_designation))
        ├─ body_provenance   (origin='generated', run, body_seed=moon_seed)
        ├─ orbits            (moon orbit; UNIQUE(body_id))
        └─ moon_population_warnings (entry, code)
   └─ moon_population_outcomes (parent_body_id, decision, inputs_hash)
```

- Moon `local_designation` = `<system internal_designation>-M<k>`;
  uniqueness enforced by `uq_bodies_system_designation`.
- Idempotent reapply unit: (run identity, moon_seed) → entry hash.
- Conflict unit: same body_id with a different canonical_hash, or same run
  with a different batch hash ⇒ refuse (no UPDATE/DELETE path exists in the
  engine at all).

## 4. Write surface and protections

The moon apply engine (K1007-010/012 pattern over `ICatalogConnection`):

- INSERT-only statements against: `celestial_bodies` (moon rows), `orbits`
  (moon rows), `body_provenance`, `moon_population_entries`,
  `moon_population_outcomes`, `moon_population_warnings`; SELECT-only
  against `generation_runs` (resolve/create run row is the single exception,
  same as K1007-010) and all input tables.
- NEVER UPDATE/DELETE anything; NEVER write `catalog_observations`,
  `catalog_sources`, `systems`, `system_catalog_ids`,
  `catalog_eligibility`, `orbit_solutions`, or any existing planet row.
  An internal statement guard fails closed on any other shape; tests audit
  the statement log.
- ONE transaction per apply: resolve/create run → insert bodies → orbits →
  provenance → entries → outcomes → warnings → commit. Any failure ⇒
  ROLLBACK, zero partial state.
- Target guard (CLI layer): refuse unless `SELECT DATABASE()` = `kepler1007`
  and the configured host is `127.0.0.1` (same guard family as
  kepler1007-orbit-apply/activate).

## 5. Migration application

- `V009__moon_population.sql` is applied by the existing checksum-verifying
  migration runner (`kepler1007-schema-migrate`); the rebuild script gains
  the V009 sha256 pin in its MIGRATION_PINS list.
- The additive tables do not touch existing data; applying V009 to the
  current K1007-012 baseline is a no-op on all existing tables.