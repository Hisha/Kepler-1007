-- K1007-003 V002: identity and hierarchy core (proposal §5.4, §5.2, §5.3,
-- §5.5, §5.6). body_types (+ idempotent seeds), systems,
-- system_catalog_ids, celestial_bodies, asteroid_field_properties.
-- Tables are created before the tables that reference them.

CREATE TABLE body_types (
    type_key            VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    display_name        VARCHAR(64) NOT NULL,
    description         VARCHAR(255) NULL,
    seeded_in_version   INT UNSIGNED NOT NULL,
    PRIMARY KEY (type_key)
) ENGINE=InnoDB;

INSERT INTO body_types (type_key, display_name, description, seeded_in_version)
VALUES ('star', 'Star', 'A stellar body; may be a single-star system root', 2)
ON DUPLICATE KEY UPDATE display_name = VALUES(display_name);

INSERT INTO body_types (type_key, display_name, description, seeded_in_version)
VALUES ('planet', 'Planet', 'A planet orbiting a star or barycenter', 2)
ON DUPLICATE KEY UPDATE display_name = VALUES(display_name);

INSERT INTO body_types (type_key, display_name, description, seeded_in_version)
VALUES ('moon', 'Moon', 'A natural satellite orbiting a planet (or barycenter)', 2)
ON DUPLICATE KEY UPDATE display_name = VALUES(display_name);

INSERT INTO body_types (type_key, display_name, description, seeded_in_version)
VALUES ('barycenter', 'Barycenter',
        'Geometric mass center used as a multi-star system root', 2)
ON DUPLICATE KEY UPDATE display_name = VALUES(display_name);

INSERT INTO body_types (type_key, display_name, description, seeded_in_version)
VALUES ('asteroid_field', 'Asteroid Field',
        'An asteroid belt/field orbiting a star or barycenter', 2)
ON DUPLICATE KEY UPDATE display_name = VALUES(display_name);

CREATE TABLE systems (
    system_id           BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    internal_designation VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    display_name        VARCHAR(128) NULL,
    membership_status   ENUM('candidate','selected','retired') NOT NULL DEFAULT 'candidate',
    is_origin           TINYINT(1) NOT NULL DEFAULT 0,
    origin_unique       TINYINT(1) GENERATED ALWAYS AS (IF(is_origin = 1, 1, NULL)) STORED,
    position_frame      VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL
                        DEFAULT 'kepler1007-inertial',
    position_x_m        DOUBLE NULL,
    position_y_m        DOUBLE NULL,
    position_z_m        DOUBLE NULL,
    position_quality    ENUM('exact','measured','estimated','generated','unknown')
                        NOT NULL DEFAULT 'unknown',
    created_at          DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    updated_at          DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6)
                        ON UPDATE CURRENT_TIMESTAMP(6),
    PRIMARY KEY (system_id),
    UNIQUE KEY uq_systems_designation (internal_designation),
    UNIQUE KEY uq_systems_origin (origin_unique),
    CONSTRAINT ck_sys_is_origin CHECK (is_origin IN (0, 1)),
    CONSTRAINT ck_sys_frame CHECK (position_frame IN ('kepler1007-inertial')),
    CONSTRAINT ck_sys_pos_unknown CHECK (position_quality <> 'unknown'
        OR (position_x_m IS NULL AND position_y_m IS NULL AND position_z_m IS NULL)),
    CONSTRAINT ck_sys_pos_known CHECK (position_quality = 'unknown'
        OR position_x_m IS NOT NULL OR position_y_m IS NOT NULL OR position_z_m IS NOT NULL)
) ENGINE=InnoDB;

CREATE TABLE system_catalog_ids (
    system_catalog_id   BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    system_id           BIGINT UNSIGNED NOT NULL,
    source_id           BIGINT UNSIGNED NOT NULL,
    external_catalog_id VARCHAR(128) NOT NULL,
    alias               VARCHAR(128) NULL,
    created_at          DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (system_catalog_id),
    UNIQUE KEY uq_system_catalog_ids_source (source_id, external_catalog_id),
    KEY idx_system_catalog_ids_system (system_id),
    CONSTRAINT fk_syscatids_system FOREIGN KEY (system_id)
        REFERENCES systems (system_id) ON DELETE CASCADE,
    CONSTRAINT fk_syscatids_source FOREIGN KEY (source_id)
        REFERENCES catalog_sources (source_id) ON DELETE RESTRICT
) ENGINE=InnoDB;

CREATE TABLE celestial_bodies (
    body_id             BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    system_id           BIGINT UNSIGNED NOT NULL,
    type_key            VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    local_designation   VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NULL,
    display_name        VARCHAR(128) NULL,
    mass_kg             DOUBLE NULL,
    mass_quality        ENUM('measured','estimated','generated','unknown')
                        NOT NULL DEFAULT 'unknown',
    radius_m            DOUBLE NULL,
    radius_quality      ENUM('measured','estimated','generated','unknown')
                        NOT NULL DEFAULT 'unknown',
    luminosity_w        DOUBLE NULL,
    luminosity_quality  ENUM('measured','estimated','generated','unknown')
                        NOT NULL DEFAULT 'unknown',
    temperature_k       DOUBLE NULL,
    temperature_quality ENUM('measured','estimated','generated','unknown')
                        NOT NULL DEFAULT 'unknown',
    spectral_class      VARCHAR(16) CHARACTER SET ascii COLLATE ascii_bin NULL,
    created_at          DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    updated_at          DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6)
                        ON UPDATE CURRENT_TIMESTAMP(6),
    PRIMARY KEY (body_id),
    UNIQUE KEY uq_bodies_system_designation (system_id, local_designation),
    KEY idx_bodies_type (type_key),
    CONSTRAINT fk_bodies_system FOREIGN KEY (system_id)
        REFERENCES systems (system_id) ON DELETE CASCADE,
    CONSTRAINT fk_bodies_type FOREIGN KEY (type_key)
        REFERENCES body_types (type_key) ON DELETE RESTRICT,
    CONSTRAINT ck_body_mass CHECK (mass_kg IS NULL OR mass_kg > 0),
    CONSTRAINT ck_body_radius CHECK (radius_m IS NULL OR radius_m > 0),
    CONSTRAINT ck_body_luminosity CHECK (luminosity_w IS NULL OR luminosity_w > 0),
    CONSTRAINT ck_body_temperature CHECK (temperature_k IS NULL OR temperature_k > 0),
    CONSTRAINT ck_body_mass_quality CHECK (mass_quality = 'unknown'
        OR mass_kg IS NOT NULL),
    CONSTRAINT ck_body_mass_value CHECK (mass_quality <> 'unknown'
        OR mass_kg IS NULL),
    CONSTRAINT ck_body_radius_quality CHECK (radius_quality = 'unknown'
        OR radius_m IS NOT NULL),
    CONSTRAINT ck_body_radius_value CHECK (radius_quality <> 'unknown'
        OR radius_m IS NULL),
    CONSTRAINT ck_body_luminosity_quality CHECK (luminosity_quality = 'unknown'
        OR luminosity_w IS NOT NULL),
    CONSTRAINT ck_body_luminosity_value CHECK (luminosity_quality <> 'unknown'
        OR luminosity_w IS NULL),
    CONSTRAINT ck_body_temperature_quality CHECK (temperature_quality = 'unknown'
        OR temperature_k IS NOT NULL),
    CONSTRAINT ck_body_temperature_value CHECK (temperature_quality <> 'unknown'
        OR temperature_k IS NULL)
) ENGINE=InnoDB;

CREATE TABLE asteroid_field_properties (
    body_id                 BIGINT UNSIGNED NOT NULL,
    inner_radius_m          DOUBLE NOT NULL,
    outer_radius_m          DOUBLE NOT NULL,
    particle_density_per_m3 DOUBLE NULL,
    created_at              DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    updated_at              DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6)
                            ON UPDATE CURRENT_TIMESTAMP(6),
    PRIMARY KEY (body_id),
    CONSTRAINT fk_fieldprops_body FOREIGN KEY (body_id)
        REFERENCES celestial_bodies (body_id) ON DELETE CASCADE,
    CONSTRAINT ck_field_inner_positive CHECK (inner_radius_m > 0),
    CONSTRAINT ck_field_outer_positive CHECK (outer_radius_m > 0),
    CONSTRAINT ck_field_extent CHECK (outer_radius_m > inner_radius_m),
    CONSTRAINT ck_field_density CHECK (particle_density_per_m3 IS NULL
        OR particle_density_per_m3 >= 0)
) ENGINE=InnoDB;
