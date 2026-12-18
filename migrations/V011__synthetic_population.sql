-- K1007-014B V011: additive, separately identified synthetic star/planet
-- completion and generated-moon checkpointing. Existing V010, V009 and
-- observed scientific rows are not altered.

INSERT IGNORE INTO game_constants
    (constant_key, value, unit, description, introduced_in_version)
VALUES ('stefan_boltzmann_w_m2_k4', 5.670374419e-8, 'W.m^-2.K^-4',
        'Stefan-Boltzmann constant used by K1007-014B P2 stellar proxies', 11);

INSERT IGNORE INTO game_constants
    (constant_key, value, unit, description, introduced_in_version)
VALUES ('solar_effective_temperature_k', 5772, 'K',
        'Nominal solar effective temperature used by K1007-014B P2 proxies', 11);

CREATE TABLE synthetic_population_runs (
    population_run_id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    expansion_id BIGINT UNSIGNED NOT NULL,
    generation_run_id BIGINT UNSIGNED NOT NULL,
    generator_key VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    generator_version VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    policy_version VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    seed BIGINT UNSIGNED NOT NULL,
    config_identity CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    baseline_count BIGINT UNSIGNED NOT NULL DEFAULT 101,
    requested_target BIGINT UNSIGNED NOT NULL,
    completed_through BIGINT UNSIGNED NOT NULL DEFAULT 101,
    status ENUM('running','completed','failed') NOT NULL DEFAULT 'running',
    created_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    updated_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6)
               ON UPDATE CURRENT_TIMESTAMP(6),
    PRIMARY KEY (population_run_id),
    UNIQUE KEY uq_synthetic_population_identity
        (generator_key, generator_version, policy_version, seed),
    UNIQUE KEY uq_synthetic_population_expansion (population_run_id, expansion_id),
    CONSTRAINT fk_synthetic_population_expansion FOREIGN KEY (expansion_id)
        REFERENCES universe_expansions (expansion_id) ON DELETE RESTRICT,
    CONSTRAINT fk_synthetic_population_generation_run FOREIGN KEY (generation_run_id)
        REFERENCES generation_runs (run_id) ON DELETE RESTRICT,
    CONSTRAINT ck_synthetic_population_config_hash CHECK
        (config_identity REGEXP '^[0-9a-f]{64}$'),
    CONSTRAINT ck_synthetic_population_range CHECK
        (baseline_count = 101 AND completed_through >= baseline_count
         AND requested_target >= completed_through AND requested_target <= 1000000)
) ENGINE=InnoDB;

CREATE TABLE synthetic_population_batches (
    population_run_id BIGINT UNSIGNED NOT NULL,
    first_ordinal BIGINT UNSIGNED NOT NULL,
    last_ordinal BIGINT UNSIGNED NOT NULL,
    system_count INT UNSIGNED NOT NULL,
    canonical_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    committed_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (population_run_id, first_ordinal),
    UNIQUE KEY uq_synthetic_population_batch_end
        (population_run_id, last_ordinal),
    CONSTRAINT fk_synthetic_population_batch_run FOREIGN KEY (population_run_id)
        REFERENCES synthetic_population_runs (population_run_id) ON DELETE RESTRICT,
    CONSTRAINT ck_synthetic_population_batch_range CHECK
        (first_ordinal >= 102 AND last_ordinal >= first_ordinal
         AND system_count = last_ordinal - first_ordinal + 1),
    CONSTRAINT ck_synthetic_population_batch_hash CHECK
        (canonical_hash REGEXP '^[0-9a-f]{64}$')
) ENGINE=InnoDB;

CREATE TABLE synthetic_system_populations (
    system_population_id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    population_run_id BIGINT UNSIGNED NOT NULL,
    expansion_id BIGINT UNSIGNED NOT NULL,
    system_id BIGINT UNSIGNED NOT NULL,
    system_ordinal BIGINT UNSIGNED NOT NULL,
    stable_key VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    system_seed BIGINT UNSIGNED NOT NULL,
    v1_canonical_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    architecture ENUM('single','binary_s_type','binary_p_type',
                      'binary_no_stable_zone') NOT NULL,
    requested_planet_count SMALLINT UNSIGNED NOT NULL,
    planet_count SMALLINT UNSIGNED NOT NULL,
    star_count TINYINT UNSIGNED NOT NULL,
    outcome_code VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    canonical_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    created_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (system_population_id),
    UNIQUE KEY uq_synthetic_system_population_ordinal
        (population_run_id, system_ordinal),
    UNIQUE KEY uq_synthetic_system_population_stable_key
        (population_run_id, stable_key),
    UNIQUE KEY uq_synthetic_system_population_system
        (population_run_id, system_id),
    UNIQUE KEY uq_synthetic_system_population_id_run
        (system_population_id, population_run_id),
    CONSTRAINT fk_synthetic_system_population_run_expansion
        FOREIGN KEY (population_run_id, expansion_id)
        REFERENCES synthetic_population_runs (population_run_id, expansion_id)
        ON DELETE RESTRICT,
    CONSTRAINT fk_synthetic_system_population_v1
        FOREIGN KEY (expansion_id, system_ordinal)
        REFERENCES universe_system_generation (expansion_id, system_ordinal)
        ON DELETE RESTRICT,
    CONSTRAINT fk_synthetic_system_population_system FOREIGN KEY (system_id)
        REFERENCES systems (system_id) ON DELETE RESTRICT,
    CONSTRAINT ck_synthetic_system_population_hashes CHECK
        (v1_canonical_hash REGEXP '^[0-9a-f]{64}$'
         AND canonical_hash REGEXP '^[0-9a-f]{64}$'),
    CONSTRAINT ck_synthetic_system_population_counts CHECK
        (system_ordinal >= 102 AND requested_planet_count <= 15
         AND planet_count <= requested_planet_count
         AND star_count IN (1,2))
) ENGINE=InnoDB;

CREATE TABLE synthetic_body_metadata (
    body_id BIGINT UNSIGNED NOT NULL,
    population_run_id BIGINT UNSIGNED NOT NULL,
    system_population_id BIGINT UNSIGNED NOT NULL,
    stable_body_key VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    body_seed BIGINT UNSIGNED NOT NULL,
    body_role ENUM('primary_star','secondary_star','barycenter','planet') NOT NULL,
    confidence_tier ENUM('P0','P1','P2','P3') NOT NULL,
    planet_class ENUM('rocky','super_earth','neptunian','giant') NULL,
    model_label VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    luminosity_proxy_w DOUBLE NULL,
    spectral_class_proxy VARCHAR(16) CHARACTER SET ascii COLLATE ascii_bin NULL,
    temperature_proxy_k DOUBLE NULL,
    assumed_density_kg_m3 DOUBLE NULL,
    equilibrium_temperature_proxy_k DOUBLE NULL,
    source_input_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    canonical_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    PRIMARY KEY (body_id),
    UNIQUE KEY uq_synthetic_body_metadata_run_key
        (population_run_id, stable_body_key),
    UNIQUE KEY uq_synthetic_body_metadata_run_seed
        (population_run_id, body_seed),
    CONSTRAINT fk_synthetic_body_metadata_body FOREIGN KEY (body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE RESTRICT,
    CONSTRAINT fk_synthetic_body_metadata_system_run
        FOREIGN KEY (system_population_id, population_run_id)
        REFERENCES synthetic_system_populations
            (system_population_id, population_run_id) ON DELETE RESTRICT,
    CONSTRAINT ck_synthetic_body_metadata_hashes CHECK
        (source_input_hash REGEXP '^[0-9a-f]{64}$'
         AND canonical_hash REGEXP '^[0-9a-f]{64}$'),
    CONSTRAINT ck_synthetic_body_metadata_values CHECK
        ((luminosity_proxy_w IS NULL OR luminosity_proxy_w > 0)
         AND (temperature_proxy_k IS NULL OR temperature_proxy_k > 0)
         AND (assumed_density_kg_m3 IS NULL OR assumed_density_kg_m3 > 0)
         AND (equilibrium_temperature_proxy_k IS NULL
              OR equilibrium_temperature_proxy_k > 0))
) ENGINE=InnoDB;

CREATE TABLE synthetic_orbit_decisions (
    decision_id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    population_run_id BIGINT UNSIGNED NOT NULL,
    system_population_id BIGINT UNSIGNED NOT NULL,
    body_id BIGINT UNSIGNED NULL,
    stable_body_key VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    parent_stable_key VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NULL,
    decision ENUM('active','deferred','rejected') NOT NULL,
    reason_code VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NULL,
    canonical_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    PRIMARY KEY (decision_id),
    UNIQUE KEY uq_synthetic_orbit_decision_key
        (population_run_id, stable_body_key),
    KEY idx_synthetic_orbit_decision_system (system_population_id),
    CONSTRAINT fk_synthetic_orbit_decision_system
        FOREIGN KEY (system_population_id, population_run_id)
        REFERENCES synthetic_system_populations
            (system_population_id, population_run_id) ON DELETE RESTRICT,
    CONSTRAINT fk_synthetic_orbit_decision_body FOREIGN KEY (body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE RESTRICT,
    CONSTRAINT ck_synthetic_orbit_decision_hash CHECK
        (canonical_hash REGEXP '^[0-9a-f]{64}$'),
    CONSTRAINT ck_synthetic_orbit_decision_shape CHECK
        ((decision = 'active' AND body_id IS NOT NULL AND reason_code IS NULL)
         OR (decision <> 'active' AND reason_code IS NOT NULL))
) ENGINE=InnoDB;

CREATE TABLE synthetic_orbit_element_provenance (
    orbit_id BIGINT UNSIGNED NOT NULL,
    element_key ENUM('semi_major_axis_m','eccentricity','inclination_deg',
                     'lon_asc_node_deg','arg_periapsis_deg',
                     'mean_anomaly_at_epoch_deg','epoch_game_us','mu_m3_s2')
                NOT NULL,
    formula_id VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    reference_frame VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    assumption_note VARCHAR(255) NOT NULL,
    inputs_json LONGTEXT NOT NULL,
    canonical_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    PRIMARY KEY (orbit_id, element_key),
    CONSTRAINT fk_synthetic_orbit_element_orbit FOREIGN KEY (orbit_id)
        REFERENCES orbits (orbit_id) ON DELETE RESTRICT,
    CONSTRAINT ck_synthetic_orbit_element_inputs CHECK (json_valid(inputs_json)),
    CONSTRAINT ck_synthetic_orbit_element_hash CHECK
        (canonical_hash REGEXP '^[0-9a-f]{64}$')
) ENGINE=InnoDB;

CREATE TABLE synthetic_population_warnings (
    warning_id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    population_run_id BIGINT UNSIGNED NOT NULL,
    system_population_id BIGINT UNSIGNED NOT NULL,
    stable_body_key VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NULL,
    warning_code VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    warning_context VARCHAR(512) CHARACTER SET ascii COLLATE ascii_bin NULL,
    PRIMARY KEY (warning_id),
    UNIQUE KEY uq_synthetic_population_warning
        (system_population_id, warning_code, stable_body_key),
    CONSTRAINT fk_synthetic_population_warning_system
        FOREIGN KEY (system_population_id, population_run_id)
        REFERENCES synthetic_system_populations
            (system_population_id, population_run_id) ON DELETE RESTRICT
) ENGINE=InnoDB;

CREATE TABLE synthetic_moon_population_runs (
    moon_population_run_id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    population_run_id BIGINT UNSIGNED NOT NULL,
    generation_run_id BIGINT UNSIGNED NOT NULL,
    generator_key VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    generator_version VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    policy_version VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    seed BIGINT UNSIGNED NOT NULL,
    config_identity CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    requested_target BIGINT UNSIGNED NOT NULL,
    completed_through BIGINT UNSIGNED NOT NULL DEFAULT 101,
    status ENUM('running','completed','failed') NOT NULL DEFAULT 'running',
    created_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    updated_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6)
               ON UPDATE CURRENT_TIMESTAMP(6),
    PRIMARY KEY (moon_population_run_id),
    UNIQUE KEY uq_synthetic_moon_population_identity
        (population_run_id, generator_key, generator_version, policy_version, seed),
    UNIQUE KEY uq_synthetic_moon_population_parent
        (moon_population_run_id, population_run_id),
    CONSTRAINT fk_synthetic_moon_population_run_population
        FOREIGN KEY (population_run_id)
        REFERENCES synthetic_population_runs (population_run_id) ON DELETE RESTRICT,
    CONSTRAINT fk_synthetic_moon_population_run_generation
        FOREIGN KEY (generation_run_id)
        REFERENCES generation_runs (run_id) ON DELETE RESTRICT,
    CONSTRAINT ck_synthetic_moon_population_config_hash CHECK
        (config_identity REGEXP '^[0-9a-f]{64}$'),
    CONSTRAINT ck_synthetic_moon_population_range CHECK
        (completed_through >= 101 AND requested_target >= completed_through
         AND requested_target <= 1000000)
) ENGINE=InnoDB;

CREATE TABLE synthetic_moon_population_batches (
    moon_population_run_id BIGINT UNSIGNED NOT NULL,
    first_ordinal BIGINT UNSIGNED NOT NULL,
    last_ordinal BIGINT UNSIGNED NOT NULL,
    system_count INT UNSIGNED NOT NULL,
    planet_count INT UNSIGNED NOT NULL,
    generated_moon_count INT UNSIGNED NOT NULL,
    zero_or_skipped_count INT UNSIGNED NOT NULL,
    canonical_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    committed_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (moon_population_run_id, first_ordinal),
    UNIQUE KEY uq_synthetic_moon_batch_end
        (moon_population_run_id, last_ordinal),
    CONSTRAINT fk_synthetic_moon_batch_run
        FOREIGN KEY (moon_population_run_id)
        REFERENCES synthetic_moon_population_runs (moon_population_run_id)
        ON DELETE RESTRICT,
    CONSTRAINT ck_synthetic_moon_batch_range CHECK
        (first_ordinal >= 102 AND last_ordinal >= first_ordinal
         AND system_count = last_ordinal - first_ordinal + 1),
    CONSTRAINT ck_synthetic_moon_batch_hash CHECK
        (canonical_hash REGEXP '^[0-9a-f]{64}$')
) ENGINE=InnoDB;

CREATE TABLE synthetic_moon_system_populations (
    moon_system_population_id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    moon_population_run_id BIGINT UNSIGNED NOT NULL,
    population_run_id BIGINT UNSIGNED NOT NULL,
    system_population_id BIGINT UNSIGNED NOT NULL,
    system_ordinal BIGINT UNSIGNED NOT NULL,
    planet_count SMALLINT UNSIGNED NOT NULL,
    outcomes_written SMALLINT UNSIGNED NOT NULL,
    generated_moon_count SMALLINT UNSIGNED NOT NULL,
    zero_or_skipped_count SMALLINT UNSIGNED NOT NULL,
    canonical_hash CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    PRIMARY KEY (moon_system_population_id),
    UNIQUE KEY uq_synthetic_moon_system_ordinal
        (moon_population_run_id, system_ordinal),
    UNIQUE KEY uq_synthetic_moon_system_key
        (moon_population_run_id, system_population_id),
    CONSTRAINT fk_synthetic_moon_system_run
        FOREIGN KEY (moon_population_run_id, population_run_id)
        REFERENCES synthetic_moon_population_runs
            (moon_population_run_id, population_run_id)
        ON DELETE RESTRICT,
    CONSTRAINT fk_synthetic_moon_system_population
        FOREIGN KEY (system_population_id, population_run_id)
        REFERENCES synthetic_system_populations
            (system_population_id, population_run_id)
        ON DELETE RESTRICT,
    CONSTRAINT ck_synthetic_moon_system_counts CHECK
        (system_ordinal >= 102 AND planet_count <= 15
         AND outcomes_written <= planet_count
         AND generated_moon_count <= 20 * outcomes_written
         AND zero_or_skipped_count <= outcomes_written),
    CONSTRAINT ck_synthetic_moon_system_hash CHECK
        (canonical_hash REGEXP '^[0-9a-f]{64}$')
) ENGINE=InnoDB;
