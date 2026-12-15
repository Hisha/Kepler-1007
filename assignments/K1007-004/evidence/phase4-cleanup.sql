-- K1007-004 Phase 4 (INIT4): controlled FK-safe cleanup of the previous
-- K1007-004 import ONLY (catalog source_id 14, batch
-- k1007-004-20261214T211546Z). Owner-approved 2026-12-14.
--
-- Fail-safe design (canary-verified before this run):
--   * Every guard is `SET @g := IF(<condition>, 1, (multi-row subquery))`.
--     A satisfied condition short-circuits (no error); a violated condition
--     raises ERROR 1242 "Subquery returns more than 1 row".
--   * The mariadb batch client aborts the script on the first error
--     (exit 1), so COMMIT is never reached on any mismatch.
--   * The open transaction is rolled back automatically on disconnect
--     (verified by canary: zero residue).
--   * DELETE order is FK-safe (dependents first); FK enforcement is never
--     disabled. No DDL. game_constants / body_types / schema_migrations /
--     migration files are NOT modified.
--
-- Expected row counts come from the Phase 3 preflight inventory
-- (evidence/phase3-preflight-inventory.txt). A verified restorable backup
-- exists at evidence/backup-kepler1007-preinit-20261215T001942Z.sql.

-- (0) Pre-transaction ownership guards (read-only; abort before any write
--     unless the DB is exactly the inventoried Phase-3 state).
SET @g := IF(
     (SELECT COUNT(*) FROM catalog_sources) = 1
 AND (SELECT COUNT(*) FROM catalog_sources WHERE source_id = 14) = 1
 AND (SELECT COUNT(*) FROM systems) = 101
 AND (SELECT COUNT(*) FROM system_catalog_ids) = 101
 AND (SELECT COUNT(*) FROM system_catalog_ids WHERE source_id = 14) = 101
 AND (SELECT COUNT(*) FROM system_catalog_ids c
      LEFT JOIN systems s ON s.system_id = c.system_id
      WHERE s.system_id IS NULL) = 0
 AND (SELECT COUNT(*) FROM systems s
      JOIN system_catalog_ids c ON c.system_id = s.system_id
      WHERE c.source_id = 14) = 101
 AND (SELECT COUNT(*) FROM celestial_bodies) = 315
 AND (SELECT COUNT(*) FROM celestial_bodies b
      JOIN system_catalog_ids c ON c.system_id = b.system_id
      WHERE c.source_id = 14) = 315
 AND (SELECT COUNT(*) FROM catalog_observations) = 7556
 AND (SELECT COUNT(*) FROM catalog_observations WHERE source_id = 14) = 7556
 AND (SELECT COUNT(*) FROM body_provenance) = 315
 AND (SELECT COUNT(*) FROM body_provenance WHERE source_id = 14) = 315
 AND (SELECT COUNT(*) FROM orbits) = 0
 AND (SELECT COUNT(*) FROM asteroid_field_properties) = 0
 AND (SELECT COUNT(*) FROM generation_runs) = 0
 AND (SELECT COUNT(*) FROM simulation_clock) = 0,
 1, (SELECT table_name FROM information_schema.tables
     WHERE table_schema = DATABASE()));

START TRANSACTION;

-- (1) Observations (FK dependents: catalog_sources, systems, bodies).
DELETE FROM catalog_observations WHERE source_id = 14;
SET @n := ROW_COUNT();
SET @g := IF(@n = 7556, 1, (SELECT table_name FROM information_schema.tables
                            WHERE table_schema = DATABASE()));

-- (2) Provenance (FK dependents: celestial_bodies, catalog_sources).
DELETE FROM body_provenance WHERE source_id = 14;
SET @n := ROW_COUNT();
SET @g := IF(@n = 315, 1, (SELECT table_name FROM information_schema.tables
                            WHERE table_schema = DATABASE()));

-- (3) System catalog ids (FK dependents: systems, catalog_sources).
DELETE FROM system_catalog_ids WHERE source_id = 14;
SET @n := ROW_COUNT();
SET @g := IF(@n = 101, 1, (SELECT table_name FROM information_schema.tables
                            WHERE table_schema = DATABASE()));

-- (4) Bodies: proven above (pre-transaction) that every one of the 315
--     bodies belongs to a source-14-linked system, and that the total is
--     exactly 315; the ROW_COUNT guard re-asserts the deletion count.
DELETE FROM celestial_bodies;
SET @n := ROW_COUNT();
SET @g := IF(@n = 315, 1, (SELECT table_name FROM information_schema.tables
                            WHERE table_schema = DATABASE()));

-- (5) Systems: proven above that every system has a source-14 catalog id
--     and every catalog id points at an existing system (exact 1:1), and
--     that the total is exactly 101; the ROW_COUNT guard re-asserts it.
DELETE FROM systems;
SET @n := ROW_COUNT();
SET @g := IF(@n = 101, 1, (SELECT table_name FROM information_schema.tables
                            WHERE table_schema = DATABASE()));

-- (6) The single source row.
DELETE FROM catalog_sources WHERE source_id = 14;
SET @n := ROW_COUNT();
SET @g := IF(@n = 1, 1, (SELECT table_name FROM information_schema.tables
                          WHERE table_schema = DATABASE()));

-- (7) Final state: all six catalog tables empty; seeds and migration
--     history untouched.
SET @g := IF(
     (SELECT COUNT(*) FROM catalog_sources) = 0
 AND (SELECT COUNT(*) FROM systems) = 0
 AND (SELECT COUNT(*) FROM system_catalog_ids) = 0
 AND (SELECT COUNT(*) FROM celestial_bodies) = 0
 AND (SELECT COUNT(*) FROM catalog_observations) = 0
 AND (SELECT COUNT(*) FROM body_provenance) = 0
 AND (SELECT COUNT(*) FROM orbits) = 0
 AND (SELECT COUNT(*) FROM game_constants) = 12
 AND (SELECT COUNT(*) FROM body_types) = 5
 AND (SELECT COUNT(*) FROM schema_migrations) = 3,
 1, (SELECT table_name FROM information_schema.tables
     WHERE table_schema = DATABASE()));

COMMIT;
SELECT 'CLEANUP-COMMITTED' AS result;
