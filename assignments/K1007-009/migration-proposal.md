# K1007-009 — Migration proposal (REQ-009-007) — NON-EXECUTED TEXT

**Status: PROPOSAL ONLY.** Nothing in this document is an approved migration;
no file here exists in `migrations/`; no SQL in this document was executed by
this assignment; the DDL below is documentation text (fenced blocks), never
`.sql` migration files. All statements follow the repository's migration
conventions observed in V001–V003 (numbered `V(\d{3})__name.sql`, CHECK-based
shape discipline, `ascii_bin` identity columns, `DATETIME(6)`,
`ENGINE=InnoDB`, json_valid CHECK pattern from `generation_runs`).

## 1. Numbering and order (confirmed against existing migrations)

Observed baseline: `migrations/` contains exactly V001, V002, V003
(`evidence/preflight.md` §2). Proposals therefore start at **V004**:

| Version | Name (proposed) | Content | Dependency |
|---|---|---|---|
| V004 | `orbit_solutions` | Draft/solution layer (§3 below) | generation_runs, systems, catalog_sources, catalog_observations, celestial_bodies (all existing) |
| V005 | `orbit_element_provenance` | Per-element provenance (refined K1007-006 §6.3) | V004, catalog_observations |
| V006 | `orbit_scientific_warnings` | Warning records | V004 |
| V007 | `catalog_eligibility` | Durable eligibility decisions (revised K1007-006 §6.4) | generation_runs, systems |
| V008 | `orbit_apply_batches` + `orbit_apply_entries` | Apply ledger / partial-batch recovery | V004 |
| V009 (DEFERRED) | `asteroid` seed + `belt_members` | Restated K1007-006 §6.1/§6.2 — **only** when the asteroid phase is owner-approved; not part of the observed-orbit slice | V004 not required; body_types seed first (FK RESTRICT) |

Ordering rationale: V004 before V005/V006/V008 (FK targets); V007 is
independent but grouped with the slice; V009 deferred because asteroid
generation is out of scope (K1007-009 designs support, does not implement).

**Deviation note:** K1007-006 schema-review §6 proposed V004 = asteroid
seed, V005 = belt_members, V006 = orbit_element_provenance, V007 =
catalog_eligibility. This proposal renumbers because the observed-orbit
persistence slice is the authorized next step and the asteroid phase is not;
the §6.2/§6.3/§6.4 *content* is preserved (refined where conflicts were
found — `persistence-contracts.md` §10). Renumbering is a proposal-level
change requiring owner approval together with the DDL itself.

## 2. Draft DDL — V004 `orbit_solutions` (non-executed)

```sql
-- PROPOSED V004__orbit_solutions.sql — NOT EXECUTED, NOT APPROVED
CREATE TABLE orbit_solutions (
    solution_id               BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    generation_run_id         BIGINT UNSIGNED NOT NULL,
    system_id                 BIGINT UNSIGNED NULL,
    source_id                 BIGINT UNSIGNED NOT NULL,
    subject_key               VARCHAR(128) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    solution_key              VARCHAR(255) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    coherence_status          ENUM('coherent','mixed_source','incomplete') NOT NULL,
    selected_rung             ENUM('P0_observed','P1_derived','P2_fallback','P3_deferred') NOT NULL,
    semi_major_axis_m         DOUBLE NULL,
    eccentricity              DOUBLE NULL,
    inclination_deg           DOUBLE NULL,
    lon_asc_node_deg          DOUBLE NULL,
    arg_periapsis_deg         DOUBLE NULL,
    mean_anomaly_at_epoch_deg DOUBLE NULL,
    epoch_game_us             BIGINT NULL,
    mu_m3_s2                  DOUBLE NULL,
    mu_source                 ENUM('catalog_gm','derived_from_parent_mass',
                                   'derived_from_relative_orbit','generated','estimated') NULL,
    dominant_observation_id   BIGINT UNSIGNED NULL,
    canonical_hash            CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    supersedes_solution_id    BIGINT UNSIGNED NULL,
    lifecycle_status          ENUM('draft','reviewed','approved','applied',
                                   'superseded','rejected') NOT NULL DEFAULT 'draft',
    applied_body_id           BIGINT UNSIGNED NULL,
    created_at                DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (solution_id),
    UNIQUE KEY uq_sol_run_subject (generation_run_id, subject_key),
    KEY idx_sol_system (system_id),
    KEY idx_sol_lifecycle (lifecycle_status),
    KEY idx_sol_supersedes (supersedes_solution_id),
    KEY idx_sol_observation (dominant_observation_id),
    CONSTRAINT fk_sol_run FOREIGN KEY (generation_run_id)
        REFERENCES generation_runs (run_id) ON DELETE RESTRICT,
    CONSTRAINT fk_sol_system FOREIGN KEY (system_id)
        REFERENCES systems (system_id) ON DELETE CASCADE,
    CONSTRAINT fk_sol_source FOREIGN KEY (source_id)
        REFERENCES catalog_sources (source_id) ON DELETE RESTRICT,
    CONSTRAINT fk_sol_observation FOREIGN KEY (dominant_observation_id)
        REFERENCES catalog_observations (observation_id) ON DELETE SET NULL,
    CONSTRAINT fk_sol_supersedes FOREIGN KEY (supersedes_solution_id)
        REFERENCES orbit_solutions (solution_id) ON DELETE SET NULL,
    CONSTRAINT fk_sol_body FOREIGN KEY (applied_body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE SET NULL,
    CONSTRAINT ck_sol_a CHECK (semi_major_axis_m IS NULL OR semi_major_axis_m > 0),
    CONSTRAINT ck_sol_e CHECK (eccentricity IS NULL
        OR (eccentricity >= 0 AND eccentricity < 1)),
    CONSTRAINT ck_sol_i CHECK (inclination_deg IS NULL
        OR (inclination_deg >= 0 AND inclination_deg <= 180)),
    CONSTRAINT ck_sol_lon CHECK (lon_asc_node_deg IS NULL
        OR (lon_asc_node_deg >= 0 AND lon_asc_node_deg < 360)),
    CONSTRAINT ck_sol_argp CHECK (arg_periapsis_deg IS NULL
        OR (arg_periapsis_deg >= 0 AND arg_periapsis_deg < 360)),
    CONSTRAINT ck_sol_m0 CHECK (mean_anomaly_at_epoch_deg IS NULL
        OR (mean_anomaly_at_epoch_deg >= 0 AND mean_anomaly_at_epoch_deg < 360)),
    CONSTRAINT ck_sol_epoch CHECK (epoch_game_us IS NULL OR epoch_game_us >= 0),
    CONSTRAINT ck_sol_mu CHECK (mu_m3_s2 IS NULL OR mu_m3_s2 > 0),
    CONSTRAINT ck_sol_mu_shape CHECK ((mu_m3_s2 IS NULL) = (mu_source IS NULL)),
    -- P3-deferred rows carry NO element values (no fabricated data):
    CONSTRAINT ck_sol_p3_null CHECK (selected_rung <> 'P3_deferred' OR (
        semi_major_axis_m IS NULL AND eccentricity IS NULL
        AND inclination_deg IS NULL AND lon_asc_node_deg IS NULL
        AND arg_periapsis_deg IS NULL AND mean_anomaly_at_epoch_deg IS NULL
        AND epoch_game_us IS NULL AND mu_m3_s2 IS NULL)),
    -- non-deferred rows must carry at least the scale element and mu:
    CONSTRAINT ck_sol_complete CHECK (selected_rung = 'P3_deferred'
        OR (semi_major_axis_m IS NOT NULL AND mu_m3_s2 IS NOT NULL))
) ENGINE=InnoDB;
```

## 3. Draft DDL — V005 `orbit_element_provenance` (non-executed)

```sql
-- PROPOSED V005__orbit_element_provenance.sql — NOT EXECUTED, NOT APPROVED
-- Refines K1007-006 schema-review §6.3: keyed by solution_id (drafts
-- predate orbits rows); reference_frame extended with 'n/a' (DTO parity,
-- mismatch M1); string source key + reproducible inputs added.
CREATE TABLE orbit_element_provenance (
    solution_id            BIGINT UNSIGNED NOT NULL,
    element_key            ENUM('semi_major_axis_m','eccentricity',
                                'inclination_deg','lon_asc_node_deg',
                                'arg_periapsis_deg','mean_anomaly_at_epoch_deg',
                                'epoch_game_us','mu_m3_s2') NOT NULL,
    provenance_class       ENUM('observed','derived','estimated','generated') NOT NULL,
    source_observation_id  BIGINT UNSIGNED NULL,
    source_observation_key VARCHAR(255) CHARACTER SET ascii COLLATE ascii_bin NULL,
    formula_id             VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NULL,
    reference_frame        ENUM('n/a','sky','system_plane','unspecified-completion') NOT NULL,
    assumption_note        VARCHAR(255) NULL,
    uncertainty_double     DOUBLE NULL,
    uncertainty_kind       VARCHAR(32) NULL,
    inputs_json            LONGTEXT NULL,
    created_at             DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (solution_id, element_key),
    CONSTRAINT fk_oep_solution FOREIGN KEY (solution_id)
        REFERENCES orbit_solutions (solution_id) ON DELETE CASCADE,
    CONSTRAINT fk_oep_obs FOREIGN KEY (source_observation_id)
        REFERENCES catalog_observations (observation_id) ON DELETE SET NULL,
    -- observed ⇒ source reference required (id once bound, key pre-binding):
    CONSTRAINT ck_oep_observed CHECK (provenance_class <> 'observed'
        OR source_observation_id IS NOT NULL
        OR source_observation_key IS NOT NULL),
    CONSTRAINT ck_oep_derived CHECK (provenance_class <> 'derived'
        OR formula_id IS NOT NULL),
    -- generated/estimated carry neither source nor formula:
    CONSTRAINT ck_oep_generated CHECK (provenance_class IN ('observed','derived')
        OR (source_observation_id IS NULL AND source_observation_key IS NULL)),
    CONSTRAINT ck_oep_inputs_json CHECK (inputs_json IS NULL OR json_valid(inputs_json)),
    -- OPTIONAL strictness (owner decision OD-5): only the inclination is a
    -- sky-frame observable in the current data model; remove this CHECK by
    -- future migration only if measured node data ever becomes legitimate:
    CONSTRAINT ck_oep_sky_i CHECK (reference_frame <> 'sky'
        OR element_key = 'inclination_deg')
) ENGINE=InnoDB;
```

## 4. Draft DDL — V006 `orbit_scientific_warnings` (non-executed)

```sql
-- PROPOSED V006__orbit_scientific_warnings.sql — NOT EXECUTED, NOT APPROVED
CREATE TABLE orbit_scientific_warnings (
    warning_id       BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    solution_id      BIGINT UNSIGNED NOT NULL,
    warning_code     VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    severity         ENUM('info','warn','error') NOT NULL,
    inputs_summary   VARCHAR(512) NULL,
    diagnostics_json LONGTEXT NULL,
    created_at       DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (warning_id),
    UNIQUE KEY uq_warn_solution_code (solution_id, warning_code),
    KEY idx_warn_code (warning_code),
    CONSTRAINT fk_warn_solution FOREIGN KEY (solution_id)
        REFERENCES orbit_solutions (solution_id) ON DELETE CASCADE,
    CONSTRAINT ck_warn_diag_json CHECK (diagnostics_json IS NULL
        OR json_valid(diagnostics_json))
) ENGINE=InnoDB;
```

## 5. Draft DDL — V007 `catalog_eligibility` (non-executed)

```sql
-- PROPOSED V007__catalog_eligibility.sql — NOT EXECUTED, NOT APPROVED
-- Revised K1007-006 §6.4: hostname-keyed per-run decisions (eligibility is
-- evaluated before internal systems exist; history retained per run).
CREATE TABLE catalog_eligibility (
    eligibility_id    BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    generation_run_id BIGINT UNSIGNED NOT NULL,
    hostname          VARCHAR(128) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    system_id         BIGINT UNSIGNED NULL,
    decision          ENUM('eligible','excluded') NOT NULL,
    reason_code       VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NULL,
    reason_detail     VARCHAR(255) NULL,
    basis_hash        CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    policy_version    VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    created_at        DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (eligibility_id),
    UNIQUE KEY uq_elig_run_hostname (generation_run_id, hostname),
    KEY idx_elig_system (system_id),
    KEY idx_elig_hostname (hostname),
    CONSTRAINT fk_elig_run FOREIGN KEY (generation_run_id)
        REFERENCES generation_runs (run_id) ON DELETE RESTRICT,
    CONSTRAINT fk_elig_system FOREIGN KEY (system_id)
        REFERENCES systems (system_id) ON DELETE SET NULL,
    CONSTRAINT ck_elig_excluded_shape CHECK (decision <> 'excluded'
        OR reason_code IS NOT NULL)
) ENGINE=InnoDB;
```

## 6. Draft DDL — V008 apply ledger (non-executed)

```sql
-- PROPOSED V008__orbit_apply_ledger.sql — NOT EXECUTED, NOT APPROVED
CREATE TABLE orbit_apply_batches (
    batch_id          BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    batch_hash        CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    generation_run_id BIGINT UNSIGNED NOT NULL,
    manifest_hash     CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    state             ENUM('planned','writing','committed','verified','failed')
                      NOT NULL DEFAULT 'planned',
    created_at        DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    completed_at      DATETIME(6) NULL,
    PRIMARY KEY (batch_id),
    UNIQUE KEY uq_batch_hash (batch_hash),
    KEY idx_batch_run (generation_run_id),
    CONSTRAINT fk_batch_run FOREIGN KEY (generation_run_id)
        REFERENCES generation_runs (run_id) ON DELETE RESTRICT
) ENGINE=InnoDB;

CREATE TABLE orbit_apply_entries (
    entry_id     BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    batch_id     BIGINT UNSIGNED NOT NULL,
    target_kind  ENUM('solution','provenance','warning','eligibility',
                      'body','orbit') NOT NULL,
    target_key   VARCHAR(255) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    entry_hash   CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    state        ENUM('pending','written','verified','failed')
                 NOT NULL DEFAULT 'pending',
    error_text   VARCHAR(255) NULL,
    created_at   DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    updated_at   DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6)
                 ON UPDATE CURRENT_TIMESTAMP(6),
    PRIMARY KEY (entry_id),
    UNIQUE KEY uq_entry_batch_target (batch_id, target_kind, target_key),
    KEY idx_entry_state (state),
    CONSTRAINT fk_entry_batch FOREIGN KEY (batch_id)
        REFERENCES orbit_apply_batches (batch_id) ON DELETE CASCADE
) ENGINE=InnoDB;
```

## 7. Deferred V009 (asteroid phase) — restated, NOT part of this slice

The K1007-006 schema-review §6.1 `asteroid` body_types seed (DML) and §6.2
`belt_members` DDL are restated unchanged in `persistence-contracts.md` §10.3
/ §11 as candidates for the future asteroid phase. They are deliberately
**not** reprinted here as executable-shaped text beyond that analysis; when
that phase is authorized, its own assignment authors the migration with its
own review. The R1 matrix extension in `orbit_rules` is a paired code change
then, not now.

## 8. Compatibility with existing data; keys/indexes; query patterns

- **Existing data**: all five proposed migrations are pure CREATE TABLE
  additions. No ALTER of any existing table; no change to `orbits`,
  `catalog_observations`, or any V001–V003 object. Existing 13 tables and
  the live imported catalog (inherited counts: K1007-004 final-report §6)
  are untouched by applying them.
- **Key choices**: unique business keys are run-scoped
  (`uq_sol_run_subject`, `uq_elig_run_hostname`, `uq_warn_solution_code`,
  `uq_entry_batch_target`) so deterministic re-runs collide into
  idempotence checks instead of duplicating rows; surrogate PKs keep FK
  payloads small (InnoDB convention used throughout V001–V003).
- **Index choices**: every FK has an index (InnoDB requirement); lifecycle
  and warning-code indexes serve the review/audit dashboards; the
  supersession index serves "what replaced what" queries.
- **Expected query patterns**:
  1. current solution for a planet: `orbit_solutions WHERE subject_key=?`
     ordered by lifecycle/solution_id (idx_sol_*);
  2. provenance for a solution: PK range scan on `(solution_id, element_key)`;
  3. exclusions report: `catalog_eligibility WHERE decision='excluded'`
     (latest run per hostname);
  4. warning dashboard: `GROUP BY warning_code` (idx_warn_code);
  5. recovery audit: batch ↔ entries join on `batch_id` (FK index);
  6. supersession chain walk: `supersedes_solution_id` (idx_sol_supersedes).

## 9. Backfill policy and storage growth estimate

- **Backfill: none.** The new tables start empty; there is nothing to
  backfill — `orbits` has never been written by any catalog pipeline
  (D-ORBITS; K1007-004 import wrote no orbit rows), and eligibility/warning
  history predates the tables by construction (run reports were the interim
  record). If the owner ever wants provenance retro-fitted to pre-existing
  rows, that is a separate authorized task, not a migration side effect.
- **Storage estimate (current snapshot scale: 101 systems, 215 observed
  planets, 213 completed drafts)** per full generation run:
  - `orbit_solutions`: 213 rows (~0.3–0.5 KB/row incl. indexes) ≈ 0.1 MB;
  - `orbit_element_provenance`: 213 × 8 = 1,704 rows (~0.2–0.3 KB) ≈ 0.5 MB;
  - `orbit_scientific_warnings`: ≥ 22 rows (21 μ flags + 1 low-quality Tperi;
    W-02/W-05 may add) ≈ 0.02 MB;
  - `catalog_eligibility`: 101 rows (99 eligible + 2 excluded) ≈ 0.03 MB;
  - ledger: ~2 rows per applied batch (batch + entries) ≈ negligible.
  - **Total ≈ 0.6–0.7 MB per run**; growth is linear in run count (≈ 70 MB
    per 100 runs). Index growth included in the per-row estimates.
- **Future scale**: an asteroid phase with ≤ 50 asteroids/belt (K1007-006
  R04) adds per run: 50 solutions + 400 provenance rows per belt; e.g. 101
  belts ⇒ ~5,050 bodies/run ≈ +1.5–2 MB/run. Still linear, still modest.
  Retention/pruning policy (if ever needed) is an owner decision at that
  phase; nothing here deletes history.

## 10. Rollback limitations (stated, not hidden)

1. MariaDB DDL **implicitly commits**; there is no transactional DDL. A
   failed mid-file migration leaves the partial state — the existing
   `migration_runner` semantics (stop, report version + statement index +
   SQLSTATE, no automatic rollback) apply unchanged.
2. The repository has **no down-migrations**. Rollback options, in order of
   preference: (a) leave the new tables in place (unused, harmless — the
   apply tool simply is not run); (b) a NEW owner-approved forward migration
   (e.g. `V0NN__drop_orbit_persistence.sql`) that DROPs the new tables —
   destructive, gated, recorded in `schema_migrations` like any migration;
   (c) restore from a pre-migration backup. `git revert` of migration files
   does NOT undo an applied migration (checksum history would then mismatch
   — hard fail by design).
3. Because the tables are additive and nothing reads them until the apply
   tool exists, the practical rollback risk of V004–V008 is minimal; the
   irreversible part is any DATA written by a future apply run, which is
   governed by the supersession/protection rules (`persistence-contracts.md`
   §9, §14), not by migration rollback.

## 11. HishaFramework interaction (design note; no code change)

- HishaFramework database connections are **thread-bound** (the SDK's
  `IConnection`/`Transaction` are used on their owning thread — the
  established pattern in `src/db/migration_runner.cpp` and
  `src/catalog/sdk_connection.cpp`). Any future migration-run or apply tool
  must execute all statements on the connection-owning thread; no
  statement may be dispatched from a worker thread.
- The apply tool should reuse the `SdkCatalogConnection` adapter pattern
  (narrow `ICatalogConnection` over the SDK connection) so the write path
  stays testable with fake connections (K1007-004 pattern) and keeps
  HishaFramework as the only database API (repo rule: no raw driver use).
- Privilege separation per K1007-006 schema-review: the application user is
  **DML-only**; DDL (the migrations themselves) is a separate owner-gated
  operation. The apply tool must therefore never contain DDL, and the
  migration runner must remain a distinct, owner-invoked path (it already is:
  a tool, not the server runtime; the dedicated server never auto-migrates —
  K1007-006 architecture §1).
- No installed SDK public contract is altered by this proposal; the SDK is
  consumed exactly as K1007-002…K1007-005 established
  (`HishaFramework::DatabaseHost`, `HishaFramework::MariaDB`).