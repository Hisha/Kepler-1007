-- K1007-014 V012: additive P2 asteroid fields, resource pockets, mineable
-- node definitions, explicit system outcomes and separately mutable runtime
-- depletion state. V001-V011 scientific content is not changed.

INSERT IGNORE INTO game_constants
    (constant_key, value, unit, description, introduced_in_version)
VALUES
    ('asteroid_respawn_cooldown_us', 604800000000, 'game_us',
     'Versioned K1007-014 P2 fixed game-time depletion cooldown', 12);

CREATE TABLE asteroid_generation_runs (
    asteroid_run_id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    generation_run_id BIGINT UNSIGNED NOT NULL,
    generator_key VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    generator_version VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    policy_version VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    seed BIGINT UNSIGNED NOT NULL,
    config_identity CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    source_identity CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    requested_target BIGINT UNSIGNED NOT NULL,
    completed_through BIGINT UNSIGNED NOT NULL DEFAULT 0,
    batch_size INT UNSIGNED NOT NULL,
    status ENUM('running','completed','failed') NOT NULL DEFAULT 'running',
    created_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    updated_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6)
               ON UPDATE CURRENT_TIMESTAMP(6),
    PRIMARY KEY (asteroid_run_id),
    UNIQUE KEY uq_asteroid_run_identity
        (generator_key, generator_version, policy_version, seed),
    UNIQUE KEY uq_asteroid_run_generation (generation_run_id),
    CONSTRAINT fk_asteroid_run_generation FOREIGN KEY (generation_run_id)
        REFERENCES generation_runs (run_id) ON DELETE RESTRICT,
    CONSTRAINT ck_asteroid_run_hashes CHECK
        (config_identity REGEXP '^[0-9a-f]{64}$'
         AND source_identity REGEXP '^[0-9a-f]{64}$'),
    CONSTRAINT ck_asteroid_run_range CHECK
        (requested_target BETWEEN 101 AND 1000000
         AND completed_through <= requested_target
         AND batch_size BETWEEN 1 AND 4096)
) ENGINE=InnoDB;

CREATE TABLE asteroid_generation_batches (
    asteroid_run_id BIGINT UNSIGNED NOT NULL,
    first_ordinal BIGINT UNSIGNED NOT NULL,
    last_ordinal BIGINT UNSIGNED NOT NULL,
    system_count INT UNSIGNED NOT NULL,
    field_count INT UNSIGNED NOT NULL,
    pocket_count INT UNSIGNED NOT NULL,
    node_count INT UNSIGNED NOT NULL,
    canonical_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    committed_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (asteroid_run_id, first_ordinal),
    UNIQUE KEY uq_asteroid_batch_end (asteroid_run_id, last_ordinal),
    CONSTRAINT fk_asteroid_batch_run FOREIGN KEY (asteroid_run_id)
        REFERENCES asteroid_generation_runs (asteroid_run_id)
        ON DELETE RESTRICT,
    CONSTRAINT ck_asteroid_batch_range CHECK
        (first_ordinal >= 1 AND last_ordinal >= first_ordinal
         AND system_count = last_ordinal - first_ordinal + 1
         AND system_count <= 4096),
    CONSTRAINT ck_asteroid_batch_hash CHECK
        (canonical_hash REGEXP '^[0-9a-f]{64}$')
) ENGINE=InnoDB;

CREATE TABLE asteroid_system_completions (
    asteroid_completion_id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    asteroid_run_id BIGINT UNSIGNED NOT NULL,
    system_id BIGINT UNSIGNED NOT NULL,
    system_ordinal BIGINT UNSIGNED NOT NULL,
    stable_key VARCHAR(128) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    outcome_code ENUM('fields_generated','zero_fields','deferred',
                      'fields_deferred') NOT NULL,
    reason_code VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NULL,
    requested_field_count TINYINT UNSIGNED NOT NULL,
    rejected_field_count TINYINT UNSIGNED NOT NULL DEFAULT 0,
    generated_field_count TINYINT UNSIGNED NOT NULL,
    source_input_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    canonical_text LONGTEXT CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    canonical_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    PRIMARY KEY (asteroid_completion_id),
    UNIQUE KEY uq_asteroid_completion_system
        (asteroid_run_id, system_id),
    UNIQUE KEY uq_asteroid_completion_ordinal
        (asteroid_run_id, system_ordinal),
    UNIQUE KEY uq_asteroid_completion_id_run
        (asteroid_completion_id, asteroid_run_id),
    KEY idx_asteroid_completion_stable
        (asteroid_run_id, stable_key),
    CONSTRAINT fk_asteroid_completion_run FOREIGN KEY (asteroid_run_id)
        REFERENCES asteroid_generation_runs (asteroid_run_id)
        ON DELETE RESTRICT,
    CONSTRAINT fk_asteroid_completion_system FOREIGN KEY (system_id)
        REFERENCES systems (system_id) ON DELETE RESTRICT,
    CONSTRAINT ck_asteroid_completion_counts CHECK
        (system_ordinal BETWEEN 1 AND 1000000
         AND requested_field_count <= 15
         AND rejected_field_count <= requested_field_count
         AND generated_field_count <= requested_field_count),
    CONSTRAINT ck_asteroid_completion_shape CHECK
        ((outcome_code = 'fields_generated' AND generated_field_count > 0)
         OR (outcome_code = 'zero_fields' AND generated_field_count = 0
             AND requested_field_count = 0 AND reason_code = 'zero_fields')
         OR (outcome_code IN ('deferred','fields_deferred')
             AND generated_field_count = 0 AND reason_code IS NOT NULL)),
    CONSTRAINT ck_asteroid_completion_hashes CHECK
        (source_input_hash REGEXP '^[0-9a-f]{64}$'
         AND canonical_hash REGEXP '^[0-9a-f]{64}$')
) ENGINE=InnoDB;

CREATE TABLE asteroid_fields (
    asteroid_field_id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    asteroid_run_id BIGINT UNSIGNED NOT NULL,
    asteroid_completion_id BIGINT UNSIGNED NOT NULL,
    system_id BIGINT UNSIGNED NOT NULL,
    stable_key VARCHAR(192) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    host_body_id BIGINT UNSIGNED NOT NULL,
    host_stable_key VARCHAR(128) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    host_mode ENUM('single_star','binary_s_type','binary_p_type') NOT NULL,
    reference_frame ENUM('stellar_component','system_barycenter') NOT NULL,
    confidence_tier ENUM('P2') NOT NULL DEFAULT 'P2',
    seed BIGINT UNSIGNED NOT NULL,
    semi_major_axis_m DOUBLE NOT NULL,
    eccentricity DOUBLE NOT NULL,
    inclination_deg DOUBLE NOT NULL,
    lon_asc_node_deg DOUBLE NOT NULL,
    arg_periapsis_deg DOUBLE NOT NULL,
    mean_anomaly_at_epoch_deg DOUBLE NOT NULL,
    epoch_game_us BIGINT NOT NULL,
    mu_m3_s2 DOUBLE NOT NULL,
    period_seconds DOUBLE NOT NULL,
    width_fraction DOUBLE NOT NULL,
    angular_extent_deg DOUBLE NOT NULL,
    source_input_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    canonical_text LONGTEXT CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    canonical_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    PRIMARY KEY (asteroid_field_id),
    UNIQUE KEY uq_asteroid_field_run_key (asteroid_run_id, stable_key),
    UNIQUE KEY uq_asteroid_field_id_run (asteroid_field_id, asteroid_run_id),
    KEY idx_asteroid_field_system (system_id, asteroid_run_id),
    KEY idx_asteroid_field_host (host_body_id, asteroid_run_id),
    CONSTRAINT fk_asteroid_field_completion
        FOREIGN KEY (asteroid_completion_id, asteroid_run_id)
        REFERENCES asteroid_system_completions
            (asteroid_completion_id, asteroid_run_id) ON DELETE RESTRICT,
    CONSTRAINT fk_asteroid_field_system FOREIGN KEY (system_id)
        REFERENCES systems (system_id) ON DELETE RESTRICT,
    CONSTRAINT fk_asteroid_field_host FOREIGN KEY (host_body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE RESTRICT,
    CONSTRAINT ck_asteroid_field_orbit CHECK
        (semi_major_axis_m > 0 AND eccentricity >= 0 AND eccentricity < 0.2
         AND inclination_deg >= 0 AND inclination_deg <= 180
         AND lon_asc_node_deg >= 0 AND lon_asc_node_deg < 360
         AND arg_periapsis_deg >= 0 AND arg_periapsis_deg < 360
         AND mean_anomaly_at_epoch_deg >= 0
         AND mean_anomaly_at_epoch_deg < 360
         AND epoch_game_us >= 0 AND mu_m3_s2 > 0 AND period_seconds > 0),
    CONSTRAINT ck_asteroid_field_zone CHECK
        (width_fraction > 0 AND width_fraction <= 0.5
         AND angular_extent_deg > 0 AND angular_extent_deg < 360),
    CONSTRAINT ck_asteroid_field_hashes CHECK
        (source_input_hash REGEXP '^[0-9a-f]{64}$'
         AND canonical_hash REGEXP '^[0-9a-f]{64}$'),
    CONSTRAINT ck_asteroid_field_frame CHECK
        ((host_mode = 'binary_p_type'
          AND reference_frame = 'system_barycenter')
         OR (host_mode <> 'binary_p_type'
             AND reference_frame = 'stellar_component'))
) ENGINE=InnoDB;

CREATE TABLE asteroid_resource_pockets (
    asteroid_pocket_id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    asteroid_field_id BIGINT UNSIGNED NOT NULL,
    stable_key VARCHAR(224) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    seed BIGINT UNSIGNED NOT NULL,
    resource_kind ENUM('silicate','metallic_iron_nickel','carbonaceous',
                       'water_ice','rare_metal_trace') NOT NULL,
    inner_axis_m DOUBLE NOT NULL,
    outer_axis_m DOUBLE NOT NULL,
    center_mean_anomaly_deg DOUBLE NOT NULL,
    angular_extent_deg DOUBLE NOT NULL,
    abundance_factor DOUBLE NOT NULL,
    canonical_text LONGTEXT CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    canonical_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    PRIMARY KEY (asteroid_pocket_id),
    UNIQUE KEY uq_asteroid_pocket_field_key
        (asteroid_field_id, stable_key),
    UNIQUE KEY uq_asteroid_pocket_id_field
        (asteroid_pocket_id, asteroid_field_id),
    CONSTRAINT fk_asteroid_pocket_field FOREIGN KEY (asteroid_field_id)
        REFERENCES asteroid_fields (asteroid_field_id) ON DELETE RESTRICT,
    CONSTRAINT ck_asteroid_pocket_zone CHECK
        (inner_axis_m > 0 AND outer_axis_m > inner_axis_m
         AND center_mean_anomaly_deg >= 0
         AND center_mean_anomaly_deg < 360
         AND angular_extent_deg > 0 AND angular_extent_deg < 360
         AND abundance_factor > 0 AND abundance_factor <= 1),
    CONSTRAINT ck_asteroid_pocket_hash CHECK
        (canonical_hash REGEXP '^[0-9a-f]{64}$')
) ENGINE=InnoDB;

CREATE TABLE asteroid_mineable_nodes (
    asteroid_node_id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    asteroid_run_id BIGINT UNSIGNED NOT NULL,
    asteroid_field_id BIGINT UNSIGNED NOT NULL,
    asteroid_pocket_id BIGINT UNSIGNED NOT NULL,
    system_id BIGINT UNSIGNED NOT NULL,
    stable_key VARCHAR(256) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    host_body_id BIGINT UNSIGNED NOT NULL,
    seed BIGINT UNSIGNED NOT NULL,
    resource_kind ENUM('silicate','metallic_iron_nickel','carbonaceous',
                       'water_ice','rare_metal_trace') NOT NULL,
    initial_quantity_kg DOUBLE NOT NULL,
    radial_fraction DOUBLE NOT NULL,
    angular_offset_deg DOUBLE NOT NULL,
    semi_major_axis_m DOUBLE NOT NULL,
    eccentricity DOUBLE NOT NULL,
    inclination_deg DOUBLE NOT NULL,
    lon_asc_node_deg DOUBLE NOT NULL,
    arg_periapsis_deg DOUBLE NOT NULL,
    mean_anomaly_at_epoch_deg DOUBLE NOT NULL,
    epoch_game_us BIGINT NOT NULL,
    mu_m3_s2 DOUBLE NOT NULL,
    period_seconds DOUBLE NOT NULL,
    source_input_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    canonical_text LONGTEXT CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    canonical_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    PRIMARY KEY (asteroid_node_id),
    UNIQUE KEY uq_asteroid_node_run_key (asteroid_run_id, stable_key),
    UNIQUE KEY uq_asteroid_node_field_key (asteroid_field_id, stable_key),
    UNIQUE KEY uq_asteroid_node_id_run (asteroid_node_id, asteroid_run_id),
    KEY idx_asteroid_node_system (system_id, asteroid_run_id),
    KEY idx_asteroid_node_pocket (asteroid_pocket_id, stable_key),
    CONSTRAINT fk_asteroid_node_run FOREIGN KEY (asteroid_run_id)
        REFERENCES asteroid_generation_runs (asteroid_run_id)
        ON DELETE RESTRICT,
    CONSTRAINT fk_asteroid_node_field_run
        FOREIGN KEY (asteroid_field_id, asteroid_run_id)
        REFERENCES asteroid_fields (asteroid_field_id, asteroid_run_id)
        ON DELETE RESTRICT,
    CONSTRAINT fk_asteroid_node_pocket_field
        FOREIGN KEY (asteroid_pocket_id, asteroid_field_id)
        REFERENCES asteroid_resource_pockets
            (asteroid_pocket_id, asteroid_field_id) ON DELETE RESTRICT,
    CONSTRAINT fk_asteroid_node_system FOREIGN KEY (system_id)
        REFERENCES systems (system_id) ON DELETE RESTRICT,
    CONSTRAINT fk_asteroid_node_host FOREIGN KEY (host_body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE RESTRICT,
    CONSTRAINT ck_asteroid_node_values CHECK
        (initial_quantity_kg > 0 AND initial_quantity_kg <= 1000000000
         AND radial_fraction >= 0 AND radial_fraction <= 1
         AND semi_major_axis_m > 0 AND eccentricity >= 0
         AND eccentricity < 0.2 AND inclination_deg >= 0
         AND inclination_deg <= 180 AND lon_asc_node_deg >= 0
         AND lon_asc_node_deg < 360 AND arg_periapsis_deg >= 0
         AND arg_periapsis_deg < 360 AND mean_anomaly_at_epoch_deg >= 0
         AND mean_anomaly_at_epoch_deg < 360 AND epoch_game_us >= 0
         AND mu_m3_s2 > 0 AND period_seconds > 0),
    CONSTRAINT ck_asteroid_node_hashes CHECK
        (source_input_hash REGEXP '^[0-9a-f]{64}$'
         AND canonical_hash REGEXP '^[0-9a-f]{64}$')
) ENGINE=InnoDB;

CREATE TABLE asteroid_node_runtime_state (
    asteroid_node_id BIGINT UNSIGNED NOT NULL,
    available_quantity_kg DOUBLE NOT NULL,
    state ENUM('available','depleted') NOT NULL DEFAULT 'available',
    next_respawn_game_us BIGINT NULL,
    runtime_policy_version VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin
        NOT NULL,
    version BIGINT UNSIGNED NOT NULL DEFAULT 0,
    updated_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6)
               ON UPDATE CURRENT_TIMESTAMP(6),
    PRIMARY KEY (asteroid_node_id),
    KEY idx_asteroid_respawn_due
        (state, next_respawn_game_us, asteroid_node_id),
    CONSTRAINT fk_asteroid_runtime_node FOREIGN KEY (asteroid_node_id)
        REFERENCES asteroid_mineable_nodes (asteroid_node_id)
        ON DELETE RESTRICT,
    CONSTRAINT ck_asteroid_runtime_quantity CHECK
        (available_quantity_kg >= 0 AND available_quantity_kg <= 1000000000),
    CONSTRAINT ck_asteroid_runtime_state CHECK
        ((state = 'available' AND next_respawn_game_us IS NULL)
         OR (state = 'depleted' AND available_quantity_kg = 0
             AND next_respawn_game_us IS NOT NULL
             AND next_respawn_game_us >= 0))
) ENGINE=InnoDB;
