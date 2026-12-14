-- K1007-003 V003: provenance and clock (proposal §5.8, §5.7, §5.9, §5.11).
-- catalog_observations, orbits, body_provenance, simulation_clock.
-- Order respects FK dependencies: orbits follows catalog_observations and
-- celestial_bodies; body_provenance follows generation_runs/catalog_sources/
-- celestial_bodies; simulation_clock has no FK deps.

CREATE TABLE catalog_observations (
    observation_id  BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    source_id       BIGINT UNSIGNED NOT NULL,
    external_object_id VARCHAR(128) NOT NULL,
    subject_system_id BIGINT UNSIGNED NULL,
    subject_body_id BIGINT UNSIGNED NULL,
    property_key    VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    value_status    ENUM('reported','unknown','not_reported') NOT NULL DEFAULT 'reported',
    value_double    DOUBLE NULL,
    value_text      VARCHAR(255) NULL,
    unit            VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NULL,
    uncertainty_double DOUBLE NULL,
    uncertainty_kind ENUM('none','absolute','sigma','fractional','unknown')
                    NULL DEFAULT 'unknown',
    observed_at     DATE NULL,
    quality         ENUM('measured','estimated','modeled','reported','unknown')
                    NOT NULL DEFAULT 'unknown',
    ingest_batch    VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NULL,
    created_at      DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (observation_id),
    KEY idx_obs_source_object (source_id, external_object_id),
    KEY idx_obs_subject_system (subject_system_id),
    KEY idx_obs_subject_body (subject_body_id),
    CONSTRAINT fk_obs_source FOREIGN KEY (source_id)
        REFERENCES catalog_sources (source_id) ON DELETE RESTRICT,
    CONSTRAINT fk_obs_system FOREIGN KEY (subject_system_id)
        REFERENCES systems (system_id) ON DELETE SET NULL,
    CONSTRAINT fk_obs_body FOREIGN KEY (subject_body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE SET NULL,
    CONSTRAINT ck_obs_value_shape CHECK (
        (value_status = 'reported'
            AND ((value_double IS NOT NULL AND value_text IS NULL)
                 OR (value_double IS NULL AND value_text IS NOT NULL)))
        OR (value_status <> 'reported'
            AND value_double IS NULL AND value_text IS NULL))
) ENGINE=InnoDB;

CREATE TABLE orbits (
    orbit_id                    BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    body_id                     BIGINT UNSIGNED NOT NULL,
    parent_body_id              BIGINT UNSIGNED NOT NULL,
    semi_major_axis_m           DOUBLE NOT NULL,
    eccentricity                DOUBLE NOT NULL,
    inclination_deg             DOUBLE NOT NULL,
    lon_asc_node_deg            DOUBLE NOT NULL,
    arg_periapsis_deg           DOUBLE NOT NULL,
    mean_anomaly_at_epoch_deg   DOUBLE NOT NULL,
    epoch_game_us               BIGINT NOT NULL,
    mu_m3_s2                    DOUBLE NOT NULL,
    mu_source                   ENUM('catalog_gm','derived_from_parent_mass',
                                     'derived_from_relative_orbit','generated',
                                     'estimated') NOT NULL,
    orbit_provenance            ENUM('catalog_derived','generated','adjusted',
                                     'manual') NOT NULL,
    derived_from_observation_id BIGINT UNSIGNED NULL,
    created_at                  DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    updated_at                  DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6)
                                ON UPDATE CURRENT_TIMESTAMP(6),
    PRIMARY KEY (orbit_id),
    UNIQUE KEY uq_orbits_body (body_id),
    KEY idx_orbits_parent (parent_body_id),
    KEY idx_orbits_derived_obs (derived_from_observation_id),
    CONSTRAINT fk_orbits_body FOREIGN KEY (body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE CASCADE,
    CONSTRAINT fk_orbits_parent FOREIGN KEY (parent_body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE RESTRICT,
    CONSTRAINT fk_orbits_observation FOREIGN KEY (derived_from_observation_id)
        REFERENCES catalog_observations (observation_id) ON DELETE SET NULL,
    CONSTRAINT ck_orbit_no_self CHECK (body_id <> parent_body_id),
    CONSTRAINT ck_orbit_semi_major CHECK (semi_major_axis_m > 0),
    CONSTRAINT ck_orbit_eccentricity CHECK (eccentricity >= 0 AND eccentricity < 1),
    CONSTRAINT ck_orbit_inclination CHECK (inclination_deg >= 0 AND inclination_deg <= 180),
    CONSTRAINT ck_orbit_lon_node CHECK (lon_asc_node_deg >= 0 AND lon_asc_node_deg < 360),
    CONSTRAINT ck_orbit_arg_peri CHECK (arg_periapsis_deg >= 0 AND arg_periapsis_deg < 360),
    CONSTRAINT ck_orbit_mean_anomaly CHECK (mean_anomaly_at_epoch_deg >= 0
        AND mean_anomaly_at_epoch_deg < 360),
    CONSTRAINT ck_orbit_epoch CHECK (epoch_game_us >= 0),
    CONSTRAINT ck_orbit_mu CHECK (mu_m3_s2 > 0)
) ENGINE=InnoDB;

CREATE TABLE body_provenance (
    body_id           BIGINT UNSIGNED NOT NULL,
    origin            ENUM('catalog','generated','manual') NOT NULL,
    source_id         BIGINT UNSIGNED NULL,
    external_object_id VARCHAR(128) NULL,
    generation_run_id BIGINT UNSIGNED NULL,
    body_seed         BIGINT UNSIGNED NULL,
    ingested_at       DATETIME(6) NULL,
    notes             VARCHAR(255) NULL,
    PRIMARY KEY (body_id),
    UNIQUE KEY uq_prov_run_seed (generation_run_id, body_seed),
    KEY idx_prov_source (source_id),
    CONSTRAINT fk_prov_body FOREIGN KEY (body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE CASCADE,
    CONSTRAINT fk_prov_source FOREIGN KEY (source_id)
        REFERENCES catalog_sources (source_id) ON DELETE RESTRICT,
    CONSTRAINT fk_prov_run FOREIGN KEY (generation_run_id)
        REFERENCES generation_runs (run_id) ON DELETE RESTRICT,
    CONSTRAINT ck_prov_catalog_shape CHECK (origin <> 'catalog'
        OR (source_id IS NOT NULL AND generation_run_id IS NULL AND body_seed IS NULL)),
    CONSTRAINT ck_prov_generated_shape CHECK (origin <> 'generated'
        OR (generation_run_id IS NOT NULL AND body_seed IS NOT NULL AND source_id IS NULL)),
    CONSTRAINT ck_prov_manual_shape CHECK (origin <> 'manual'
        OR (source_id IS NULL AND generation_run_id IS NULL AND body_seed IS NULL))
) ENGINE=InnoDB;

CREATE TABLE simulation_clock (
    clock_id            TINYINT UNSIGNED NOT NULL,
    contract_version    INT UNSIGNED NOT NULL DEFAULT 1,
    epoch_game_us       BIGINT NOT NULL,
    elapsed_game_us     BIGINT NOT NULL DEFAULT 0,
    time_scale          DOUBLE NOT NULL DEFAULT 1,
    scale_version       INT UNSIGNED NOT NULL DEFAULT 1,
    last_wall_persist_utc DATETIME(6) NULL,
    updated_at          DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6)
                        ON UPDATE CURRENT_TIMESTAMP(6),
    PRIMARY KEY (clock_id),
    CONSTRAINT ck_clock_singleton CHECK (clock_id = 1),
    CONSTRAINT ck_clock_elapsed_nonnegative CHECK (elapsed_game_us >= 0),
    CONSTRAINT ck_clock_scale_positive CHECK (time_scale > 0)
) ENGINE=InnoDB;
