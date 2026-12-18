-- K1007-010 V007: catalog_eligibility — durable per-run eligibility
-- decisions (K1007-009 migration-proposal.md §5, owner-approved).
-- Pure CREATE TABLE addition; no destructive DDL; no procedural SQL.
-- AUTHORED BUT NOT EXECUTED: no database has been migrated with this file
-- (assignment §0B); execution requires a separate owner approval gate.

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
