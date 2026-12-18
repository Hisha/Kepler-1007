-- K1007-010 V008: orbit_apply_batches + orbit_apply_entries — the
-- owner-gated apply ledger / partial-batch recovery metadata
-- (K1007-009 migration-proposal.md §6, owner-approved).
-- Pure CREATE TABLE additions; no destructive DDL; no procedural SQL.
-- AUTHORED BUT NOT EXECUTED: no database has been migrated with this file
-- (assignment §0B); execution requires a separate owner approval gate.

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
