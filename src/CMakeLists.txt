add_executable(kepler1007 main.cpp)
target_compile_features(kepler1007 PRIVATE cxx_std_20)
target_link_libraries(kepler1007 PRIVATE HishaFramework::Core)

# K1007-002: Host-configured database connectivity application. It is the
# read-only acceptance vehicle for the opt-in live test; it never runs as
# part of the default CTest suite. Threads and MariaDB Connector/C come from
# the HishaFramework::MariaDB documented dependency closure.
add_executable(kepler1007-db-connect db_connect.cpp)
target_compile_features(kepler1007-db-connect PRIVATE cxx_std_20)
target_link_libraries(kepler1007-db-connect PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB)

# K1007-003: schema migration tool — the apply vehicle for V001–V003.
# Every apply is owner-gated; the owner correction of 2026-12-14 authorized
# applying V001–V003 to the development database kepler1007 (former
# decisions D9/D10 are void). This target only builds the tool. It links the
# same documented dependency closure as kepler1007-db-connect (Threads and
# MariaDB Connector/C come from the SDK).
add_executable(kepler1007-schema-migrate
  db/schema_migrate_tool.cpp
  db/migration_runner.cpp)
target_compile_features(kepler1007-schema-migrate PRIVATE cxx_std_20)
target_include_directories(kepler1007-schema-migrate PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepler1007-schema-migrate PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB)

# K1007-004: astronomical catalog acquisition/import CLI
# (`kepler1007-catalog acquire|verify|plan|import`). Live acquisition uses
# libcurl (decision D-DEP); every database path goes through the installed
# HishaFramework SDK (DatabaseHost + MariaDB closure), never a raw client.
# The `--import` write authorization and the verified DB identity guard live
# in catalog_tool.cpp / importer.cpp (mapping §7).
add_executable(kepler1007-catalog
  catalog/catalog_tool.cpp
  catalog/csv_parser.cpp
  catalog/http_fetch.cpp
  catalog/importer.cpp
  catalog/manifest.cpp
  catalog/normalize.cpp
  catalog/sdk_connection.cpp
  catalog/selection.cpp
  catalog/snapshot.cpp
  catalog/tap_query.cpp
  db/migration_runner.cpp)
target_compile_features(kepler1007-catalog PRIVATE cxx_std_20)
target_include_directories(kepler1007-catalog PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepler1007-catalog PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB
  CURL::libcurl)

# K1007-005: dedicated server foundation. StandaloneRuntime owns the process
# lifecycle (configuration validation, SIGINT/SIGTERM handling, bounded
# graceful shutdown, exit-status mapping); DatabaseModule/MariaDB provide the
# single read-only database connection (credentials via the KEPLER_DB_*
# environment contract, never a config or CLI value). The simulation layer is
# pure C++ with no SDK dependency. K1007-013 Phase 3: the server binary
# carries the hierarchical position stack (kepler_propagation +
# hierarchical_positions) that composes moon -> planet -> star offsets over
# the loaded active-orbit hierarchy.
add_executable(kepler1007-server
  server/server_main.cpp
  server/server_application.cpp
  server/server_config.cpp
  server/sdk_query_source.cpp
  server/db_startup.cpp
  server/universe_loader.cpp
  sim/fixed_step_runtime.cpp
  sim/kepler_propagation.cpp
  sim/hierarchical_positions.cpp)
target_compile_features(kepler1007-server PRIVATE cxx_std_20)
target_include_directories(kepler1007-server PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepler1007-server PRIVATE
  HishaFramework::Runtime
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB)

# K1007-008: read-only orbital preview CLI. Pure sources only (contract
# §10): the catalog parsing/selection + generation completion chain plus
# canonical/orbit-rule helpers. NO SDK, NO libcurl, NO database linkage —
# the tool reads only an explicitly provided local input file.
add_executable(kepler1007-orbit-preview
  preview/preview_main.cpp
  preview/preview.cpp
  catalog/csv_parser.cpp
  catalog/normalize.cpp
  catalog/selection.cpp
  generation/observations.cpp
  generation/eligibility.cpp
  generation/completion.cpp
  generation/canonical.cpp
  db/orbit_rules.cpp)
target_compile_features(kepler1007-orbit-preview PRIVATE cxx_std_20)
target_include_directories(kepler1007-orbit-preview PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})

# K1007-010: gated persistence apply vehicle. The default (preview) path is
# pure offline — the catalog parsing/selection + generation completion chain
# plus the persistence mapping/identity core; no SDK linkage is exercised
# there. The opt-in --apply path is the ONLY write path: it runs through the
# transactional OrbitApplyEngine over the installed SDK connection
# (DatabaseHost + MariaDB closure), behind the authorization gate (explicit
# operator flag + owner-approved batch identity) enforced before any
# connection use. DDL never occurs in this tool.
add_executable(kepler1007-orbit-apply
  persistence/apply_tool.cpp
  persistence/persistence.cpp
  persistence/apply_engine.cpp
  catalog/csv_parser.cpp
  catalog/normalize.cpp
  catalog/selection.cpp
  catalog/sdk_connection.cpp
  generation/observations.cpp
  generation/eligibility.cpp
  generation/completion.cpp
  generation/canonical.cpp
  db/orbit_rules.cpp)
target_compile_features(kepler1007-orbit-apply PRIVATE cxx_std_20)
target_include_directories(kepler1007-orbit-apply PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepler1007-orbit-apply PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB)

# K1007-012 Phase 1: read-only scientific review classifier. Issues SELECT
# statements ONLY (no write transaction is ever opened); its outputs are the
# owner-review manifest and candidate report. Every database path goes
# through the installed HishaFramework SDK (DatabaseHost + MariaDB closure,
# same pattern as kepler1007-orbit-apply). Classification logic lives in the
# pure review_policy module (covered offline by kepler_validation_review).
add_executable(kepler1007-orbit-review
  review/review_tool.cpp
  review/review_policy.cpp
  catalog/sdk_connection.cpp)
target_compile_features(kepler1007-orbit-review PRIVATE cxx_std_20)
target_include_directories(kepler1007-orbit-review PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepler1007-orbit-review PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB)

# K1007-012 Phase 2: gated transactional orbit activation vehicle. The
# default (preview) path is pure offline — strict parses of the decisions
# artifact + review manifest and the full gate cross-checks; no SDK linkage
# is exercised there. The opt-in --apply path is the ONLY write path: it runs
# through the transactional OrbitActivationEngine over the installed SDK
# connection (DatabaseHost + MariaDB closure), behind the authorization gate
# (explicit operator flag + owner-approved decisions identity) enforced
# before any connection use. DDL never occurs in this tool.
add_executable(kepler1007-orbit-activate
  activation/activate_tool.cpp
  activation/activation_engine.cpp
  activation/activation_json.cpp
  catalog/sdk_connection.cpp)
target_compile_features(kepler1007-orbit-activate PRIVATE cxx_std_20)
target_include_directories(kepler1007-orbit-activate PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepler1007-orbit-activate PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB)

# K1007-012 Phase 4: read-only orbit-position vehicle for the reconstruction
# comparison (REQ-012-008). Pure/offline — NO SDK, NO database, NO network:
# it reads an explicitly provided TSV dump of the `orbits` table and
# propagates every row with the production two-body Keplerian propagator.
# Identical orbit rows must yield bit-identical positions across two clean
# rebuilds.
add_executable(kepler1007-orbit-positions
  verification/orbit_positions_tool.cpp
  sim/kepler_propagation.cpp)
target_compile_features(kepler1007-orbit-positions PRIVATE cxx_std_20)
target_include_directories(kepler1007-orbit-positions PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})

# K1007-013 Phase 1: offline moon-population preview CLI (REQ-013-003 and
# the offline subset of REQ-013-005). Pure/offline — NO SDK, NO database,
# NO network: it reads an explicitly provided TSV dump of planet inputs and
# runs the production pure moon core with independent physical checks. The
# guarded real-DB apply path (Phase 2) is a separate target reusing the same
# pure core.
add_executable(kepler1007-moon-preview
  moons/moon_preview_tool.cpp
  moons/moon_plan.cpp
  generation/canonical.cpp
  generation/completion.cpp
  db/orbit_rules.cpp
  sim/kepler_propagation.cpp
  sim/hierarchical_positions.cpp)
target_compile_features(kepler1007-moon-preview PRIVATE cxx_std_20)
target_include_directories(kepler1007-moon-preview PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})

# K1007-013 Phase 2: gated moon-population apply vehicle (REQ-013-005).
# Default VERIFY mode is read-only; APPLY requires the explicit operator
# flag + owner-approved batch identity and runs through the transactional
# MoonApplyEngine over the SdkCatalogConnection (K1007-010 privilege-
# separation pattern). Config comes only from KEPLER_DB_* environment
# variables; DDL never occurs here (V009 is applied by schema-migrate).
add_executable(kepler1007-moon-apply
  moons/moon_apply_tool.cpp
  moons/moon_apply_engine.cpp
  moons/moon_plan.cpp
  catalog/sdk_connection.cpp
  generation/canonical.cpp
  generation/completion.cpp
  db/orbit_rules.cpp)
target_compile_features(kepler1007-moon-apply PRIVATE cxx_std_20)
target_include_directories(kepler1007-moon-apply PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepler1007-moon-apply PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB)

# K1007-014A: configuration-driven, deterministic, resumable universe
# expansion. Preview is database-free; --apply uses the installed SDK and
# commits bounded batches with a durable ledger.
add_executable(kepler1007-universe-expand
  universe_generation/universe_expand_tool.cpp
  universe_generation/universe_generation.cpp
  universe_generation/universe_apply.cpp
  catalog/sdk_connection.cpp)
target_compile_features(kepler1007-universe-expand PRIVATE cxx_std_20)
target_include_directories(kepler1007-universe-expand PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepler1007-universe-expand PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB)

# K1007-014B: explicit, versioned synthetic star/planet completion. Default
# operation is read-only DB preview; writes require --apply plus the freshly
# computed --approved-batch hash.
add_executable(kepler1007-synthetic-populate
  universe_generation/population_tool.cpp
  universe_generation/population.cpp
  universe_generation/population_apply.cpp
  universe_generation/universe_generation.cpp
  catalog/sdk_connection.cpp
  generation/canonical.cpp
  generation/completion.cpp
  db/orbit_rules.cpp)
target_compile_features(kepler1007-synthetic-populate PRIVATE cxx_std_20)
target_include_directories(kepler1007-synthetic-populate PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepler1007-synthetic-populate PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB)

# K1007-014B: resumable generated-moon completion using the installed
# K1007-013 pure moon engine. This is separate from the observed-moon run.
add_executable(kepler1007-synthetic-moons
  universe_generation/moon_population_tool.cpp
  universe_generation/moon_apply.cpp
  moons/moon_plan.cpp
  catalog/sdk_connection.cpp
  generation/canonical.cpp
  generation/completion.cpp
  db/orbit_rules.cpp)
target_compile_features(kepler1007-synthetic-moons PRIVATE cxx_std_20)
target_include_directories(kepler1007-synthetic-moons PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepler1007-synthetic-moons PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB)

# K1007-014: separate P2 asteroid completion stage. Preview and apply both
# use the existing installed SDK connection boundary; only an explicit
# --apply plus a freshly reproduced approved batch hash opens a write
# transaction. Field/node definitions remain separate from mutable runtime
# node state.
add_executable(kepler1007-asteroids
  asteroids/asteroid_tool.cpp
  asteroids/asteroid_apply.cpp
  asteroids/asteroid_generation.cpp
  asteroids/mining_state.cpp
  asteroids/position_projection.cpp
  catalog/sdk_connection.cpp
  universe_generation/population.cpp
  universe_generation/population_apply.cpp
  universe_generation/universe_generation.cpp
  universe_generation/moon_apply.cpp
  moons/moon_plan.cpp
  generation/canonical.cpp
  generation/completion.cpp
  db/orbit_rules.cpp
  sim/kepler_propagation.cpp
  sim/hierarchical_positions.cpp)
target_compile_features(kepler1007-asteroids PRIVATE cxx_std_20)
target_include_directories(kepler1007-asteroids PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kepler1007-asteroids PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB)
