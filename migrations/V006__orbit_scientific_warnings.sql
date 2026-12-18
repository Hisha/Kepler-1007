-- K1007-010 V006: orbit_scientific_warnings — scientific warning records
-- (K1007-009 migration-proposal.md §4, owner-approved).
-- Pure CREATE TABLE addition; no destructive DDL; no procedural SQL.
-- AUTHORED BUT NOT EXECUTED: no database has been migrated with this file
-- (assignment §0B); execution requires a separate owner approval gate.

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
