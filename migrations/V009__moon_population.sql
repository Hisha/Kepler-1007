-- K1007-013 V009: moon_population — additive per-moon identity, per-planet
-- outcome and warning tables for the deterministic moon population
-- (assignments/K1007-013/schema-and-identity-contract.md §2, design of
-- record). Pure CREATE TABLE addition: no existing table or migration is
-- modified; applying V009 to the K1007-012 baseline is a no-op on all
-- existing tables. Moon body rows, moon orbit rows and body provenance
-- reuse celestial_bodies / orbits / body_provenance unchanged (§1).
-- No procedural SQL; statements are plain DDL split on ';' by the runner.

CREATE TABLE moon_population_entries (
    entry_id          BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    body_id           BIGINT UNSIGNED NOT NULL,
    generation_run_id BIGINT UNSIGNED NOT NULL,
    parent_body_id    BIGINT UNSIGNED NOT NULL,
    moon_seed         BIGINT UNSIGNED NOT NULL,
    policy_version    VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    config_identity   CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    canonical_hash    CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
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

CREATE TABLE moon_population_outcomes (
    outcome_id        BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    generation_run_id BIGINT UNSIGNED NOT NULL,
    parent_body_id    BIGINT UNSIGNED NOT NULL,
    decision          ENUM('moons_generated','zero_moons','skipped') NOT NULL,
    reason_code       VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NULL,
    moon_count        SMALLINT UNSIGNED NOT NULL DEFAULT 0,
    inputs_hash       CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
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

CREATE TABLE moon_population_warnings (
    warning_id    BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    entry_id      BIGINT UNSIGNED NOT NULL,
    warning_code  VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    severity      ENUM('info','warn','error') NOT NULL DEFAULT 'warn',
    inputs_summary VARCHAR(512) CHARACTER SET ascii COLLATE ascii_bin NULL,
    diagnostics_json LONGTEXT NULL,
    created_at    DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (warning_id),
    UNIQUE KEY uq_moon_warnings_entry_code (entry_id, warning_code),
    CONSTRAINT fk_moon_warnings_entry FOREIGN KEY (entry_id)
        REFERENCES moon_population_entries (entry_id) ON DELETE CASCADE,
    CONSTRAINT ck_moon_warn_diag_json CHECK (diagnostics_json IS NULL
        OR json_valid(diagnostics_json))
) ENGINE=InnoDB;
