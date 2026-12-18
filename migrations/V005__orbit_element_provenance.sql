-- K1007-010 V005: orbit_element_provenance — per-element provenance
-- (K1007-009 migration-proposal.md §3, owner-approved).
-- Pure CREATE TABLE addition; no destructive DDL; no procedural SQL.
-- AUTHORED BUT NOT EXECUTED: no database has been migrated with this file
-- (assignment §0B); execution requires a separate owner approval gate.

-- Refines K1007-006 schema-review §6.3: keyed by solution_id (drafts
-- predate orbits rows); reference_frame extended with 'n/a' (DTO parity,
-- mismatch M1); string source key + reproducible inputs added.
CREATE TABLE orbit_element_provenance (
    solution_id            BIGINT UNSIGNED NOT NULL,
    element_key            ENUM('semi_major_axis_m','eccentricity',
                                'inclination_deg','lon_asc_node_deg',
                                'arg_periapsis_deg','mean_anomaly_at_epoch_deg',
                                'epoch_game_us','mu_m3_s2') NOT NULL,
    provenance_class       ENUM('observed','derived','estimated','generated') NOT NULL,
    source_observation_id  BIGINT UNSIGNED NULL,
    source_observation_key VARCHAR(255) CHARACTER SET ascii COLLATE ascii_bin NULL,
    formula_id             VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NULL,
    reference_frame        ENUM('n/a','sky','system_plane','unspecified-completion') NOT NULL,
    assumption_note        VARCHAR(255) NULL,
    uncertainty_double     DOUBLE NULL,
    uncertainty_kind       VARCHAR(32) NULL,
    inputs_json            LONGTEXT NULL,
    created_at             DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6),
    PRIMARY KEY (solution_id, element_key),
    CONSTRAINT fk_oep_solution FOREIGN KEY (solution_id)
        REFERENCES orbit_solutions (solution_id) ON DELETE CASCADE,
    -- K1007-011 documented defect fix (rebuild + revised checksum). The
    -- owner-approved K1007-009 design specified ON DELETE SET NULL here,
    -- but MariaDB 11.8 (error 1901) forbids a CHECK constraint that
    -- references a column whose FK uses ON DELETE SET NULL. The
    -- ck_oep_observed / ck_oep_generated scientific-integrity CHECKs must
    -- reference source_observation_id, so SET NULL is unimplementable on
    -- this platform. ON DELETE RESTRICT preserves every CHECK constraint
    -- and the FK, and strengthens protection of the original NASA
    -- observations (a referenced observation can no longer be deleted or
    -- silently unbound). No import/apply/pipeline step deletes
    -- catalog_observations, so this has no functional downside.
    CONSTRAINT fk_oep_obs FOREIGN KEY (source_observation_id)
        REFERENCES catalog_observations (observation_id) ON DELETE RESTRICT,
    -- observed ⇒ source reference required (id once bound, key pre-binding):
    CONSTRAINT ck_oep_observed CHECK (provenance_class <> 'observed'
        OR source_observation_id IS NOT NULL
        OR source_observation_key IS NOT NULL),
    CONSTRAINT ck_oep_derived CHECK (provenance_class <> 'derived'
        OR formula_id IS NOT NULL),
    -- generated/estimated carry neither source nor formula:
    CONSTRAINT ck_oep_generated CHECK (provenance_class IN ('observed','derived')
        OR (source_observation_id IS NULL AND source_observation_key IS NULL)),
    CONSTRAINT ck_oep_inputs_json CHECK (inputs_json IS NULL OR json_valid(inputs_json)),
    -- OPTIONAL strictness (owner decision OD-5): only the inclination is a
    -- sky-frame observable in the current data model; remove this CHECK by
    -- future migration only if measured node data ever becomes legitimate:
    CONSTRAINT ck_oep_sky_i CHECK (reference_frame <> 'sky'
        OR element_key = 'inclination_deg')
) ENGINE=InnoDB;
