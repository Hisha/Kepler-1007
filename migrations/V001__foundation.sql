-- K1007-003 V001: foundation tables (proposal §5.12, §5.13, §5.10).
-- game_constants, catalog_sources, generation_runs. No FK dependencies.
-- Idempotent seeds: INSERT ... ON DUPLICATE KEY UPDATE.
-- No procedural SQL; statements are plain DDL/DML split on ';' by the runner.

CREATE TABLE game_constants (
    constant_key            VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    value                   DOUBLE NOT NULL,
    unit                    VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    description             VARCHAR(255) NULL,
    introduced_in_version   INT UNSIGNED NOT NULL,
    PRIMARY KEY (constant_key)
) ENGINE=InnoDB;

INSERT INTO game_constants (constant_key, value, unit, description, introduced_in_version)
VALUES ('gravitational_constant', 6.67430e-11, 'm^3.kg^-1.s^-2',
        'Newtonian constant of gravitation G', 1)
ON DUPLICATE KEY UPDATE value = VALUES(value), unit = VALUES(unit);

INSERT INTO game_constants (constant_key, value, unit, description, introduced_in_version)
VALUES ('astronomical_unit_m', 1.495978707e11, 'm',
        'Astronomical unit in meters (exact, IAU)', 1)
ON DUPLICATE KEY UPDATE value = VALUES(value), unit = VALUES(unit);

INSERT INTO game_constants (constant_key, value, unit, description, introduced_in_version)
VALUES ('solar_mass_kg', 1.98847e30, 'kg',
        'Solar mass in kilograms', 1)
ON DUPLICATE KEY UPDATE value = VALUES(value), unit = VALUES(unit);

INSERT INTO game_constants (constant_key, value, unit, description, introduced_in_version)
VALUES ('earth_mass_kg', 5.9722e24, 'kg',
        'Earth mass in kilograms', 1)
ON DUPLICATE KEY UPDATE value = VALUES(value), unit = VALUES(unit);

INSERT INTO game_constants (constant_key, value, unit, description, introduced_in_version)
VALUES ('jupiter_mass_kg', 1.8982e27, 'kg',
        'Jupiter mass in kilograms', 1)
ON DUPLICATE KEY UPDATE value = VALUES(value), unit = VALUES(unit);

INSERT INTO game_constants (constant_key, value, unit, description, introduced_in_version)
VALUES ('earth_radius_m', 6.371e6, 'm',
        'Earth radius in meters', 1)
ON DUPLICATE KEY UPDATE value = VALUES(value), unit = VALUES(unit);

INSERT INTO game_constants (constant_key, value, unit, description, introduced_in_version)
VALUES ('solar_radius_m', 6.957e8, 'm',
        'Solar radius in meters', 1)
ON DUPLICATE KEY UPDATE value = VALUES(value), unit = VALUES(unit);

INSERT INTO game_constants (constant_key, value, unit, description, introduced_in_version)
VALUES ('solar_luminosity_w', 3.828e26, 'W',
        'Solar luminosity in watts (IAU)', 1)
ON DUPLICATE KEY UPDATE value = VALUES(value), unit = VALUES(unit);

INSERT INTO game_constants (constant_key, value, unit, description, introduced_in_version)
VALUES ('light_year_m', 9.4607304725808e15, 'm',
        'Light year in meters', 1)
ON DUPLICATE KEY UPDATE value = VALUES(value), unit = VALUES(unit);

INSERT INTO game_constants (constant_key, value, unit, description, introduced_in_version)
VALUES ('day_seconds', 86400, 's',
        'Seconds per day', 1)
ON DUPLICATE KEY UPDATE value = VALUES(value), unit = VALUES(unit);

INSERT INTO game_constants (constant_key, value, unit, description, introduced_in_version)
VALUES ('year_seconds', 3.15576e7, 's',
        'Seconds per year (Julian year 365.25 d)', 1)
ON DUPLICATE KEY UPDATE value = VALUES(value), unit = VALUES(unit);

INSERT INTO game_constants (constant_key, value, unit, description, introduced_in_version)
VALUES ('moon_mass_kg', 7.342e22, 'kg',
        'Moon mass in kilograms', 1)
ON DUPLICATE KEY UPDATE value = VALUES(value), unit = VALUES(unit);

CREATE TABLE catalog_sources (
    source_id       BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    source_key      VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    display_name    VARCHAR(128) NOT NULL,
    catalog_version VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    description     VARCHAR(255) NULL,
    created_at      DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    updated_at      DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6)
                    ON UPDATE CURRENT_TIMESTAMP(6),
    PRIMARY KEY (source_id),
    UNIQUE KEY uq_catalog_sources_release (source_key, catalog_version)
) ENGINE=InnoDB;

CREATE TABLE generation_runs (
    run_id            BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    generator_key     VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    generator_version VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    seed              BIGINT UNSIGNED NOT NULL,
    parameters        LONGTEXT NULL,
    status            ENUM('planned','running','completed','failed','abandoned')
                      NOT NULL DEFAULT 'planned',
    created_at        DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    completed_at      DATETIME(6) NULL,
    PRIMARY KEY (run_id),
    UNIQUE KEY uq_generation_run_triple (generator_key, generator_version, seed),
    CONSTRAINT ck_gen_params_json CHECK (parameters IS NULL OR json_valid(parameters))
) ENGINE=InnoDB;
