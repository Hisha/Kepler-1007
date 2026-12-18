-- K1007-014A: resumable, target-count-independent universe expansion.
-- Synthetic systems remain separate from catalog provenance.  A batch is
-- committed atomically and its ledger row is committed in the same
-- transaction as the systems it describes.

CREATE TABLE universe_expansions (
    expansion_id       BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    generator_key      VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    generator_version  VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    policy_version     VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    seed               BIGINT UNSIGNED NOT NULL,
    config_identity    CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    baseline_count     BIGINT UNSIGNED NOT NULL,
    completed_through  BIGINT UNSIGNED NOT NULL,
    requested_target   BIGINT UNSIGNED NOT NULL,
    generation_run_id  BIGINT UNSIGNED NOT NULL,
    created_at         DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    updated_at         DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6)
                       ON UPDATE CURRENT_TIMESTAMP(6),
    PRIMARY KEY (expansion_id),
    UNIQUE KEY uq_universe_expansion_identity
        (generator_key, generator_version, policy_version, seed),
    CONSTRAINT fk_universe_expansion_run FOREIGN KEY (generation_run_id)
        REFERENCES generation_runs (run_id) ON DELETE RESTRICT,
    CONSTRAINT ck_universe_expansion_hash CHECK
        (config_identity REGEXP '^[0-9a-f]{64}$'),
    CONSTRAINT ck_universe_expansion_counts CHECK
        (baseline_count >= 1 AND completed_through >= baseline_count
         AND requested_target >= completed_through
         AND requested_target <= 1000000)
) ENGINE=InnoDB;

CREATE TABLE universe_expansion_batches (
    expansion_id       BIGINT UNSIGNED NOT NULL,
    first_ordinal      BIGINT UNSIGNED NOT NULL,
    last_ordinal       BIGINT UNSIGNED NOT NULL,
    canonical_hash     CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    system_count       INT UNSIGNED NOT NULL,
    committed_at       DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (expansion_id, first_ordinal),
    UNIQUE KEY uq_universe_batch_end (expansion_id, last_ordinal),
    CONSTRAINT fk_universe_batch_expansion FOREIGN KEY (expansion_id)
        REFERENCES universe_expansions (expansion_id) ON DELETE CASCADE,
    CONSTRAINT ck_universe_batch_range CHECK
        (first_ordinal >= 1 AND last_ordinal >= first_ordinal
         AND system_count = last_ordinal - first_ordinal + 1),
    CONSTRAINT ck_universe_batch_hash CHECK
        (canonical_hash REGEXP '^[0-9a-f]{64}$')
) ENGINE=InnoDB;

CREATE TABLE universe_system_generation (
    system_id          BIGINT UNSIGNED NOT NULL,
    expansion_id       BIGINT UNSIGNED NOT NULL,
    system_ordinal     BIGINT UNSIGNED NOT NULL,
    stable_key         VARCHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    system_seed        BIGINT UNSIGNED NOT NULL,
    canonical_hash     CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
    PRIMARY KEY (system_id),
    UNIQUE KEY uq_universe_generated_ordinal (expansion_id, system_ordinal),
    UNIQUE KEY uq_universe_generated_key (stable_key),
    UNIQUE KEY uq_universe_generated_seed (expansion_id, system_seed),
    CONSTRAINT fk_universe_generated_system FOREIGN KEY (system_id)
        REFERENCES systems (system_id) ON DELETE CASCADE,
    CONSTRAINT fk_universe_generated_expansion FOREIGN KEY (expansion_id)
        REFERENCES universe_expansions (expansion_id) ON DELETE RESTRICT,
    CONSTRAINT ck_universe_generated_hash CHECK
        (canonical_hash REGEXP '^[0-9a-f]{64}$')
) ENGINE=InnoDB;
