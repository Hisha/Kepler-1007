-- K1007-010 V004: orbit_solutions — the draft/solution layer
-- (K1007-009 migration-proposal.md §2, owner-approved).
-- Pure CREATE TABLE addition; no ALTER of any V001–V003 object; no
-- destructive DDL; no procedural SQL (statements split on ';' by the
-- runner). Depends on generation_runs, systems, catalog_sources,
-- catalog_observations, celestial_bodies (all existing).
-- AUTHORED BUT NOT EXECUTED: no database has been migrated with this file
-- (assignment §0B); execution requires a separate owner approval gate.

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
