# Kepler-1007 tests (approved K1007-002 Phase A proposal: T1–T4 always,
# T6 opt-in live acceptance; K1007-003 Phase B: deterministic validation
# test always registered, live schema test opt-in).
#
# T1 (kepler_positive_sdk_integration) runs the application binary itself.
# T2 (kepler_negative_host_failure) exercises a meaningful SDK failure path.
# T3 (kepler_negative_package_discovery) proves that deliberately disabled
# HishaFramework package discovery fails configuration.
# T4 (kepler_negative_database_configuration) exercises deterministic
# database failure paths WITHOUT a running database (K1007-002).
# T6 (kepler_live_db_acceptance) is registered ONLY when the project is
# deliberately configured with -DKEPLER_ENABLE_LIVE_DB_TESTS=ON (default
# OFF); routine Debug/Release suites never contain it.
# kepler_validation_orbit_rules (K1007-003) is ALWAYS registered: deterministic
# orbit-rule/migration-runner semantics with NO database, NO network (it links
# HishaFramework::DatabaseHost for result-cell value types only — no connection
# is ever created).
# kepler_schema_live_integration (K1007-003) is registered ONLY when the
# project is deliberately configured with -DKEPLER_ENABLE_SCHEMA_TESTS=ON
# (default OFF) and labeled "schema-live"; actual execution additionally
# requires the owner-authorized development-database environment (KEPLER_DB_*,
# owner correction 2026-12-14: kepler1007 IS the development database).
#
# All checks are explicit result inspections (no assert) and remain active
# in Release. Every test carries an explicit timeout.

# ── T2: negative SDK failure path ─────────────────────────────────────────
add_executable(kepler_negative_host_failure negative_host_failure.cpp)
target_compile_features(kepler_negative_host_failure PRIVATE cxx_std_20)
target_link_libraries(kepler_negative_host_failure PRIVATE HishaFramework::Core)

add_test(NAME kepler_negative_host_failure COMMAND kepler_negative_host_failure)
set_tests_properties(kepler_negative_host_failure PROPERTIES TIMEOUT 60)

# ── T1: positive SDK integration (application execution) ─────────────────
# The application checks every SDK result internally, prints its success
# marker only after all checks pass, and exits non-zero on any failure.
add_test(NAME kepler_positive_sdk_integration COMMAND kepler1007)
set_tests_properties(kepler_positive_sdk_integration PROPERTIES
  TIMEOUT 60
  PASS_REGULAR_EXPRESSION "Kepler-1007: HishaFramework Core integration verified")

# ── T3: negative package-discovery check ─────────────────────────────────
# Configuring this project with HishaFramework discovery deliberately
# disabled must fail configuration; REQUIRED discovery cannot be disabled.
# The scratch build tree stays under the Git-ignored build directory.
add_test(NAME kepler_negative_package_discovery
  COMMAND ${CMAKE_COMMAND}
    -S ${CMAKE_SOURCE_DIR}
    -B ${CMAKE_CURRENT_BINARY_DIR}/negative-discovery-build
    -DCMAKE_DISABLE_FIND_PACKAGE_HishaFramework=ON)
set_tests_properties(kepler_negative_package_discovery PROPERTIES
  TIMEOUT 120
  WILL_FAIL TRUE
  PASS_REGULAR_EXPRESSION "A REQUIRED package cannot be disabled")

# ── T4: negative database configuration (deterministic, no database) ─────
# Exercises database validation/rejection paths only: invalid module
# configuration is rejected at initialize() with no connection produced, the
# zero-argument connect() on an unconfigured provider factory is rejected,
# and the provider version contract is checked. No network I/O and no
# environment dependency.
add_executable(kepler_negative_database_configuration
  negative_database_configuration.cpp)
target_compile_features(kepler_negative_database_configuration PRIVATE cxx_std_20)
target_link_libraries(kepler_negative_database_configuration PRIVATE
  HishaFramework::DatabaseHost
  HishaFramework::MariaDB)

add_test(NAME kepler_negative_database_configuration
  COMMAND kepler_negative_database_configuration)
set_tests_properties(kepler_negative_database_configuration PROPERTIES TIMEOUT 60)

# ── T6: opt-in live database acceptance (never registered by default) ────
# Runs the kepler1007-db-connect executable against the owner-authorized
# read-only local database. Requires deliberate configuration
# (-DKEPLER_ENABLE_LIVE_DB_TESTS=ON, dedicated build/live-db directory),
# explicit owner authorization, and the operator-sourced KEPLER_DB_*
# environment; the executable itself refuses to run (non-zero exit, before
# any network I/O) when any required variable is missing. Read-only:
# SELECT DATABASE() and the session TLS-cipher status query only.
if(KEPLER_ENABLE_LIVE_DB_TESTS)
  add_test(NAME kepler_live_db_acceptance COMMAND kepler1007-db-connect)
  set_tests_properties(kepler_live_db_acceptance PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "database=kepler1007")
endif()

# ── K1007-003: deterministic validation test (always registered) ──────────
# Orbit-rule validator + migration-runner semantics against an in-memory fake
# connection and the repository's own migration files. No database, no
# network, no environment dependency; the migration/tool path strings are
# supplied at compile time.
add_executable(kepler_validation_orbit_rules
  test_orbit_rules.cpp
  ${CMAKE_SOURCE_DIR}/src/db/migration_runner.cpp
  ${CMAKE_SOURCE_DIR}/src/db/orbit_rules.cpp)
target_compile_features(kepler_validation_orbit_rules PRIVATE cxx_std_20)
target_include_directories(kepler_validation_orbit_rules PRIVATE
  ${CMAKE_SOURCE_DIR}/src)
# HishaFramework::DatabaseHost is linked for the result-cell value types
# (Cell/Bytes/Null) used by the deterministic cell-text regression checks.
# The link is header/type-only: no connection is ever created, so the test
# stays database-free and network-free (same pattern as T4).
target_link_libraries(kepler_validation_orbit_rules PRIVATE
  HishaFramework::DatabaseHost)
target_compile_definitions(kepler_validation_orbit_rules PRIVATE
  KEPLER_MIGRATIONS_DIR="${CMAKE_SOURCE_DIR}/migrations"
  KEPLER_SRC_DIR="${CMAKE_SOURCE_DIR}/src")

add_test(NAME kepler_validation_orbit_rules
  COMMAND kepler_validation_orbit_rules)
set_tests_properties(kepler_validation_orbit_rules PROPERTIES TIMEOUT 60)

# ── K1007-010: deterministic persistence validation test (always registered) ──
# Mapping validation negatives, deterministic identity, the authorization
# gate (refusal before any connection use), the transactional apply engine
# over an in-memory fake ICatalogConnection (happy path, fault injection at
# every write/query boundary, rollback to zero partial state, ledger
# recovery classification) and the protected-table statement audit. NO
# database, NO network, NO environment dependency; no SDK linkage at all
# (importer.hpp's ICatalogConnection is the only database surface used).
add_executable(kepler_validation_persistence
  test_persistence.cpp
  ${CMAKE_SOURCE_DIR}/src/persistence/persistence.cpp
  ${CMAKE_SOURCE_DIR}/src/persistence/apply_engine.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/canonical.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/completion.cpp
  ${CMAKE_SOURCE_DIR}/src/db/orbit_rules.cpp)
target_compile_features(kepler_validation_persistence PRIVATE cxx_std_20)
target_include_directories(kepler_validation_persistence PRIVATE
  ${CMAKE_SOURCE_DIR}/src)

add_test(NAME kepler_validation_persistence
  COMMAND kepler_validation_persistence)
set_tests_properties(kepler_validation_persistence PROPERTIES TIMEOUT 60)

# ── K1007-012: deterministic gated-activation validation test ──────────────
# The owner-gated transactional activation engine over an in-memory fake
# ICatalogConnection (the K1007-010 fake pattern): authorization gate
# refusal before any connection use, strict decisions/manifest artifact
# parsers + gate cross-check (against the retained K1007-012 evidence
# artifacts, supplied as compile-time paths), binding/lifecycle/element
# negatives, idempotent reconciliation, conflict detection, rollback at
# every write/query boundary, and the protected-table statement audit.
# NO database, NO network, NO environment dependency; no SDK linkage at all
# (the engine only uses importer.hpp's ICatalogConnection surface).
add_executable(kepler_validation_activation
  test_activation.cpp
  ${CMAKE_SOURCE_DIR}/src/activation/activation_engine.cpp
  ${CMAKE_SOURCE_DIR}/src/activation/activation_json.cpp)
target_compile_features(kepler_validation_activation PRIVATE cxx_std_20)
target_include_directories(kepler_validation_activation PRIVATE
  ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(kepler_validation_activation PRIVATE
  KEPLER_ACTIVATION_DECISIONS="${CMAKE_SOURCE_DIR}/assignments/K1007-012/evidence/activation-decisions-v1.json"
  KEPLER_ACTIVATION_MANIFEST="${CMAKE_SOURCE_DIR}/assignments/K1007-012/evidence/review-manifest-v1.json")

add_test(NAME kepler_validation_activation
  COMMAND kepler_validation_activation)
set_tests_properties(kepler_validation_activation PROPERTIES TIMEOUT 60)

# ── K1007-012: deterministic review-classification validation test ─────────
# The pure scientific-activation policy module (eligibility gates, warning
# routing, binding/circumbinary rules, rung handling, determinism) and the
# minimal mu-audit pair scanner. NO database, NO network, NO environment
# dependency; the review_policy module has no SDK linkage at all.
add_executable(kepler_validation_review
  test_review.cpp
  ${CMAKE_SOURCE_DIR}/src/review/review_policy.cpp)
target_compile_features(kepler_validation_review PRIVATE cxx_std_20)
target_include_directories(kepler_validation_review PRIVATE
  ${CMAKE_SOURCE_DIR}/src)

add_test(NAME kepler_validation_review
  COMMAND kepler_validation_review)
set_tests_properties(kepler_validation_review PROPERTIES TIMEOUT 60)

# ── K1007-013: deterministic moon-population validation test (always registered) ──
# Pure moon-generation core (src/moons/) over in-memory fixtures: config
# validation + identity sensitivity, injected-constant fail-closed paths,
# every skip reason code with gate precedence, the bounded-retry drop path
# with a positive control, the deterministic trim path, count bounds
# (rocky <= 2, giant <= 20), physical invariants (Roche/Hill/non-crossing/
# mu/period/warning order/designations), NaN-input fail-closed behavior,
# determinism (double run, shuffled inputs, changed seed/spacing/mass),
# and the empty-population golden batch hash. NO database, NO network, NO
# environment dependency; pure sources only (no SDK links needed).
add_executable(kepler_validation_moons
  test_moons.cpp
  ${CMAKE_SOURCE_DIR}/src/moons/moon_plan.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/canonical.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/completion.cpp
  ${CMAKE_SOURCE_DIR}/src/db/orbit_rules.cpp)
target_compile_features(kepler_validation_moons PRIVATE cxx_std_20)
target_include_directories(kepler_validation_moons PRIVATE
  ${CMAKE_SOURCE_DIR}/src)

add_test(NAME kepler_validation_moons
  COMMAND kepler_validation_moons)
set_tests_properties(kepler_validation_moons PROPERTIES TIMEOUT 60)

# K1007-013 Phase 2: transactional moon-apply engine over an in-memory
# fake ICatalogConnection (REQ-013-005 offline subset, REQ-013-007):
# authorization gate (zero statements before refusal), happy-path row
# shapes, idempotent reapply, conflict refusal (never overwrite),
# fail-closed parent resolution, fault injection at every query/execute/
# commit boundary with rollback to zero partial state, statement audit
# (INSERT/SELECT-only write surface; protected tables never named), and
# the documented warning severity mapping. NO database, NO network, NO
# SDK, NO environment dependency.
add_executable(kepler_validation_moon_apply
  test_moon_apply.cpp
  ${CMAKE_SOURCE_DIR}/src/moons/moon_apply_engine.cpp
  ${CMAKE_SOURCE_DIR}/src/moons/moon_plan.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/canonical.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/completion.cpp
  ${CMAKE_SOURCE_DIR}/src/db/orbit_rules.cpp)
target_compile_features(kepler_validation_moon_apply PRIVATE cxx_std_20)
target_include_directories(kepler_validation_moon_apply PRIVATE
  ${CMAKE_SOURCE_DIR}/src)

add_test(NAME kepler_validation_moon_apply
  COMMAND kepler_validation_moon_apply)
set_tests_properties(kepler_validation_moon_apply PROPERTIES TIMEOUT 60)

# K1007-014A: pure progressive scalability and identity contract. Exercises
# 10k generation with batch sizes 1/7/64 and collision-checks through 100k;
# memory retained by the generator is asserted to the configured batch size.
add_executable(kepler_validation_universe_scalability
  test_universe_scalability.cpp
  ${CMAKE_SOURCE_DIR}/src/universe_generation/universe_generation.cpp)
target_compile_features(kepler_validation_universe_scalability PRIVATE cxx_std_20)
target_include_directories(kepler_validation_universe_scalability PRIVATE
  ${CMAKE_SOURCE_DIR}/src)
add_test(NAME kepler_validation_universe_scalability
  COMMAND kepler_validation_universe_scalability)
set_tests_properties(kepler_validation_universe_scalability PROPERTIES TIMEOUT 120)

# K1007-014B Phase 1: pure versioned synthetic stellar/binary/planet model.
# The test validates deterministic canonical outputs, stable S/P binary
# boundaries, barycentric propagation, zero/maximum populations, physical
# ranges, and invalid inputs with no DB/SDK dependency.
add_executable(kepler_validation_synthetic_population
  test_synthetic_population.cpp
  ${CMAKE_SOURCE_DIR}/src/universe_generation/population.cpp
  ${CMAKE_SOURCE_DIR}/src/universe_generation/universe_generation.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/canonical.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/completion.cpp
  ${CMAKE_SOURCE_DIR}/src/db/orbit_rules.cpp
  ${CMAKE_SOURCE_DIR}/src/sim/kepler_propagation.cpp)
target_compile_features(kepler_validation_synthetic_population PRIVATE cxx_std_20)
target_include_directories(kepler_validation_synthetic_population PRIVATE
  ${CMAKE_SOURCE_DIR}/src)
add_test(NAME kepler_validation_synthetic_population
  COMMAND kepler_validation_synthetic_population)
set_tests_properties(kepler_validation_synthetic_population PROPERTIES TIMEOUT 120)

add_executable(kepler_validation_synthetic_population_scale
  test_synthetic_population_scale.cpp
  ${CMAKE_SOURCE_DIR}/src/universe_generation/population.cpp
  ${CMAKE_SOURCE_DIR}/src/universe_generation/universe_generation.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/canonical.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/completion.cpp
  ${CMAKE_SOURCE_DIR}/src/db/orbit_rules.cpp)
target_compile_features(kepler_validation_synthetic_population_scale PRIVATE cxx_std_20)
target_include_directories(kepler_validation_synthetic_population_scale PRIVATE
  ${CMAKE_SOURCE_DIR}/src)
add_test(NAME kepler_validation_synthetic_population_scale
  COMMAND kepler_validation_synthetic_population_scale)
set_tests_properties(kepler_validation_synthetic_population_scale
  PROPERTIES TIMEOUT 600)

add_test(NAME kepler_synthetic_population_cli_acceptance
  COMMAND ${CMAKE_COMMAND}
    -DKEPLER_SYNTHETIC_POPULATE_TOOL=$<TARGET_FILE:kepler1007-synthetic-populate>
    -P ${CMAKE_CURRENT_SOURCE_DIR}/synthetic_population_cli_acceptance.cmake)
set_tests_properties(kepler_synthetic_population_cli_acceptance
  PROPERTIES TIMEOUT 30)

add_test(NAME kepler_synthetic_moon_cli_acceptance
  COMMAND ${CMAKE_COMMAND}
    -DKEPLER_SYNTHETIC_MOONS_TOOL=$<TARGET_FILE:kepler1007-synthetic-moons>
    -P ${CMAKE_CURRENT_SOURCE_DIR}/synthetic_moon_cli_acceptance.cmake)
set_tests_properties(kepler_synthetic_moon_cli_acceptance
  PROPERTIES TIMEOUT 30)

# K1007-014 Phase 1: pure, deterministic asteroid-field/resource/node
# generation. No SDK, database, network, or wall clock dependency.
add_executable(kepler_validation_asteroid_generation
  test_asteroid_generation.cpp
  ${CMAKE_SOURCE_DIR}/src/asteroids/asteroid_generation.cpp
  ${CMAKE_SOURCE_DIR}/src/asteroids/position_projection.cpp
  ${CMAKE_SOURCE_DIR}/src/sim/kepler_propagation.cpp
  ${CMAKE_SOURCE_DIR}/src/sim/hierarchical_positions.cpp
  ${CMAKE_SOURCE_DIR}/src/universe_generation/population.cpp
  ${CMAKE_SOURCE_DIR}/src/universe_generation/universe_generation.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/canonical.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/completion.cpp
  ${CMAKE_SOURCE_DIR}/src/db/orbit_rules.cpp)
target_compile_features(kepler_validation_asteroid_generation PRIVATE cxx_std_20)
target_include_directories(kepler_validation_asteroid_generation PRIVATE
  ${CMAKE_SOURCE_DIR}/src)
add_test(NAME kepler_validation_asteroid_generation
  COMMAND kepler_validation_asteroid_generation)
set_tests_properties(kepler_validation_asteroid_generation PROPERTIES TIMEOUT 120)

add_executable(kepler_validation_asteroid_scale
  test_asteroid_scale.cpp
  ${CMAKE_SOURCE_DIR}/src/asteroids/asteroid_generation.cpp
  ${CMAKE_SOURCE_DIR}/src/asteroids/position_projection.cpp
  ${CMAKE_SOURCE_DIR}/src/sim/kepler_propagation.cpp
  ${CMAKE_SOURCE_DIR}/src/sim/hierarchical_positions.cpp
  ${CMAKE_SOURCE_DIR}/src/universe_generation/population.cpp
  ${CMAKE_SOURCE_DIR}/src/universe_generation/universe_generation.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/canonical.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/completion.cpp
  ${CMAKE_SOURCE_DIR}/src/db/orbit_rules.cpp)
target_compile_features(kepler_validation_asteroid_scale PRIVATE cxx_std_20)
target_include_directories(kepler_validation_asteroid_scale PRIVATE
  ${CMAKE_SOURCE_DIR}/src)
add_test(NAME kepler_validation_asteroid_scale
  COMMAND kepler_validation_asteroid_scale)
set_tests_properties(kepler_validation_asteroid_scale PROPERTIES TIMEOUT 300)

add_executable(kepler_validation_asteroid_mining_state
  test_asteroid_mining_state.cpp
  ${CMAKE_SOURCE_DIR}/src/asteroids/mining_state.cpp)
target_compile_features(kepler_validation_asteroid_mining_state PRIVATE cxx_std_20)
target_include_directories(kepler_validation_asteroid_mining_state PRIVATE
  ${CMAKE_SOURCE_DIR}/src)
add_test(NAME kepler_validation_asteroid_mining_state
  COMMAND kepler_validation_asteroid_mining_state)
set_tests_properties(kepler_validation_asteroid_mining_state PROPERTIES TIMEOUT 60)

# ── K1007-014 opt-in real MariaDB apply/runtime acceptance ─────────────────
# This intentionally mutates only asteroid tables in the authorized local DB.
# It requires a freshly migrated V012 database with no asteroid run; the
# wrapper verifies target identity and has an explicit process timeout.
if(KEPLER_ENABLE_ASTEROID_DB_TESTS)
  add_executable(kepler_validation_asteroid_live
    test_asteroid_live_acceptance.cpp
    ${CMAKE_SOURCE_DIR}/src/asteroids/asteroid_apply.cpp
    ${CMAKE_SOURCE_DIR}/src/asteroids/asteroid_generation.cpp
    ${CMAKE_SOURCE_DIR}/src/asteroids/mining_state.cpp
    ${CMAKE_SOURCE_DIR}/src/asteroids/position_projection.cpp
    ${CMAKE_SOURCE_DIR}/src/catalog/sdk_connection.cpp
    ${CMAKE_SOURCE_DIR}/src/universe_generation/population.cpp
    ${CMAKE_SOURCE_DIR}/src/universe_generation/population_apply.cpp
    ${CMAKE_SOURCE_DIR}/src/universe_generation/universe_generation.cpp
    ${CMAKE_SOURCE_DIR}/src/universe_generation/moon_apply.cpp
    ${CMAKE_SOURCE_DIR}/src/moons/moon_plan.cpp
    ${CMAKE_SOURCE_DIR}/src/generation/canonical.cpp
    ${CMAKE_SOURCE_DIR}/src/generation/completion.cpp
    ${CMAKE_SOURCE_DIR}/src/db/orbit_rules.cpp
    ${CMAKE_SOURCE_DIR}/src/sim/kepler_propagation.cpp
    ${CMAKE_SOURCE_DIR}/src/sim/hierarchical_positions.cpp)
  target_compile_features(kepler_validation_asteroid_live PRIVATE cxx_std_20)
  target_include_directories(kepler_validation_asteroid_live PRIVATE
    ${CMAKE_SOURCE_DIR}/src)
  target_link_libraries(kepler_validation_asteroid_live PRIVATE
    HishaFramework::DatabaseHost
    HishaFramework::MariaDB)
  add_test(NAME kepler_validation_asteroid_live
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/asteroid-live-acceptance.sh
      $<TARGET_FILE:kepler_validation_asteroid_live>)
  set_tests_properties(kepler_validation_asteroid_live PROPERTIES
    TIMEOUT 610
    LABELS "live-db;mutating;asteroid")
endif()

# ── K1007-004: deterministic catalog validation test (always registered) ──
# TST1–TST7 from the assignment: SHA-256 NIST vectors, strict CSV/snapshot
# contract, TAP query/URL pinning, selection reproducibility + rejection
# rules, normalization bounds/conversions, importer idempotency + conflict
# policy + fault injection, and provider-compliance fetch semantics
# (backoff bounds, Retry-After, 403 stop, size cap) — all against in-memory
# fakes and committed fixtures. No database, no network, no environment
# dependency (the fake connection replaces the SDK path; sdk_connection.cpp
# is compiled here for type-checking only and never connects, same pattern
# as kepler_validation_orbit_rules).
add_executable(kepler_validation_catalog
  test_catalog.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/csv_parser.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/http_fetch.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/importer.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/manifest.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/normalize.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/sdk_connection.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/selection.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/snapshot.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/tap_query.cpp
  ${CMAKE_SOURCE_DIR}/src/db/migration_runner.cpp)
target_compile_features(kepler_validation_catalog PRIVATE cxx_std_20)
target_include_directories(kepler_validation_catalog PRIVATE
  ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kepler_validation_catalog PRIVATE
  HishaFramework::DatabaseHost
  CURL::libcurl)

add_test(NAME kepler_validation_catalog
  COMMAND kepler_validation_catalog)
set_tests_properties(kepler_validation_catalog PROPERTIES TIMEOUT 60)

# ── K1007-005: deterministic server-core validation test (always registered) ──
# Fixed-step runtime semantics (ManualClock), universe loader + startup
# validation over a fake read-only query source, and typed configuration
# (defaults, required keys, constraints, cross-validator, overrides,
# provenance). No database, no network, no environment dependency: the fake
# query source replaces the SDK path entirely, and sdk_query_source.cpp is
# NOT compiled here (the production adapter is exercised only by the live
# acceptance runs).
add_executable(kepler_validation_server
  test_server_core.cpp
  ${CMAKE_SOURCE_DIR}/src/server/server_config.cpp
  ${CMAKE_SOURCE_DIR}/src/server/db_startup.cpp
  ${CMAKE_SOURCE_DIR}/src/server/universe_loader.cpp
  ${CMAKE_SOURCE_DIR}/src/sim/fixed_step_runtime.cpp)
target_compile_features(kepler_validation_server PRIVATE cxx_std_20)
target_include_directories(kepler_validation_server PRIVATE
  ${CMAKE_SOURCE_DIR}/src)
# HishaFramework::RuntimeConfig provides load_and_validate/Schema for the
# deterministic configuration checks (header/library only: no Runtime, no
# signals, no database — same header-only-link pattern as the tests above).
target_link_libraries(kepler_validation_server PRIVATE
  HishaFramework::RuntimeConfig)

add_test(NAME kepler_validation_server
  COMMAND kepler_validation_server)
set_tests_properties(kepler_validation_server PROPERTIES TIMEOUT 60)

# ── K1007-012 Phase 3: active-orbit read path + Keplerian propagation (always registered) ──
# Deterministic validation of the dedicated-server loader's orbits read path
# (zero/partial activation, parent hierarchy, invalid references, SELECT-only
# audit) and the production two-body propagator (K1007-008 §3 operation
# order), including the named-case golden fixtures and the long-uptime case
# (REQ-012-006; REQ-012-007 "server loading and long-time numerical
# propagation"). K1007-013 Phase 3 extends this suite with the HIER sections:
# hierarchical moon -> planet -> star composition (REQ-013-006), high-
# eccentricity bounds, parent motion, repeatability, zero-moon startup and
# deferred-parent handling. No database, no network, no environment: fake
# query source + compile-time fixtures; sdk_query_source.cpp is NOT compiled
# here.
add_executable(kepler_validation_server_orbits
  test_server_orbits.cpp
  ${CMAKE_SOURCE_DIR}/src/server/universe_loader.cpp
  ${CMAKE_SOURCE_DIR}/src/sim/kepler_propagation.cpp
  ${CMAKE_SOURCE_DIR}/src/sim/hierarchical_positions.cpp)
target_compile_features(kepler_validation_server_orbits PRIVATE cxx_std_20)
target_include_directories(kepler_validation_server_orbits PRIVATE
  ${CMAKE_SOURCE_DIR}/src)

add_test(NAME kepler_validation_server_orbits
  COMMAND kepler_validation_server_orbits)
set_tests_properties(kepler_validation_server_orbits PROPERTIES TIMEOUT 60)

# ── K1007-005: deterministic server startup negative checks (always registered) ──
# Runs the kepler1007-server binary itself and asserts BOTH exit status and
# safe diagnostics for every configuration failure path (R-005-04/18). All
# cases are rejected during configuration loading, before any module
# registration or I/O: no database, no network, no environment dependency.
add_executable(kepler_server_negative_startup
  test_server_negative_startup.cpp)
target_compile_features(kepler_server_negative_startup PRIVATE cxx_std_20)
target_compile_definitions(kepler_server_negative_startup PRIVATE
  KEPLER_SERVER_BINARY="$<TARGET_FILE:kepler1007-server>")

add_test(NAME kepler_server_negative_startup
  COMMAND kepler_server_negative_startup)
set_tests_properties(kepler_server_negative_startup PROPERTIES TIMEOUT 120)

# ── K1007-007: deterministic generation validation test (always registered) ──
# Pure catalog-eligibility + orbital-completion core (src/generation/) over
# in-memory fixtures: golden vectors, config validation, every eligibility
# reason code, adapter value-state mapping, completion provenance/frames/
# phase anchors, fail-closed paths, determinism (double-run + shuffled
# inputs), and the canonical-text contract. No database, no network, no
# environment dependency; pure sources only (no SDK links needed).
add_executable(kepler_validation_generation
  test_generation.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/observations.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/eligibility.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/completion.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/canonical.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/csv_parser.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/normalize.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/selection.cpp
  ${CMAKE_SOURCE_DIR}/src/db/orbit_rules.cpp)
target_compile_features(kepler_validation_generation PRIVATE cxx_std_20)
target_include_directories(kepler_validation_generation PRIVATE
  ${CMAKE_SOURCE_DIR}/src)

add_test(NAME kepler_validation_generation
  COMMAND kepler_validation_generation)
set_tests_properties(kepler_validation_generation PROPERTIES TIMEOUT 60)

# ── K1007-007: snapshot generation acceptance test (always registered) ─────
# Full pure pipeline over the REAL committed K1007-004 snapshot bytes.
# Registered through the CMake script snapshot_generation_acceptance.cmake:
# verifies the compressed-artifact pin, decompresses it into the build tree
# (Git-ignored), verifies the uncompressed pin, then runs the binary (which
# re-verifies the uncompressed pin itself). Offline, read-only, deterministic;
# distinct evidence class from the fixture test above and from any live-DB
# evidence (this assignment produces none).
add_executable(kepler_snapshot_generation_acceptance
  test_snapshot_generation.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/observations.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/eligibility.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/completion.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/canonical.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/csv_parser.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/normalize.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/selection.cpp
  ${CMAKE_SOURCE_DIR}/src/db/orbit_rules.cpp)
target_compile_features(kepler_snapshot_generation_acceptance PRIVATE cxx_std_20)
target_include_directories(kepler_snapshot_generation_acceptance PRIVATE
  ${CMAKE_SOURCE_DIR}/src)

add_test(NAME kepler_snapshot_generation_acceptance
  COMMAND ${CMAKE_COMMAND}
    -DKEPLER_ARTIFACT_GZ=${CMAKE_SOURCE_DIR}/assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz
    -DKEPLER_EXPECTED_GZ_SHA256=6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3
    -DKEPLER_EXPECTED_GZ_BYTES=1085150
    -DKEPLER_EXPECTED_CSV_SHA256=0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c
    -DKEPLER_EXPECTED_CSV_BYTES=15296268
    -DKEPLER_OUTPUT_CSV=${CMAKE_CURRENT_BINARY_DIR}/pscomppars-k1007-004.csv
    -DKEPLER_TEST_BINARY=$<TARGET_FILE:kepler_snapshot_generation_acceptance>
    -P ${CMAKE_CURRENT_SOURCE_DIR}/snapshot_generation_acceptance.cmake)
set_tests_properties(kepler_snapshot_generation_acceptance PROPERTIES
  TIMEOUT 300
  PASS_REGULAR_EXPRESSION "kepler_snapshot_generation_acceptance: PASS")

# ── K1007-008: orbit preview acceptance test (always registered) ───────────
# Drives the kepler1007-orbit-preview CLI as a subprocess over the REAL
# committed K1007-004 snapshot bytes (preview-contract §9): pin re-verify,
# help, summary golden values, schema/key-order, determinism, output safety,
# golden orbital values, mu cross-check pinning vs the in-process core, time
# round-trip, usage/input error paths, offline fixtures (8-class positive,
# reversed rows, non-ASCII, malformed values) and identifier resolution.
# Registered through the CMake script orbit_preview_acceptance.cmake:
# verifies the compressed-artifact pin, decompresses it into the build tree
# (Git-ignored), verifies the uncompressed pin, then runs the binary with
# the decompressed CSV and a per-test work directory. Offline, read-only,
# deterministic; pure sources only (no SDK links needed).
add_executable(kepler_orbit_preview_acceptance
  test_orbit_preview.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/csv_parser.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/normalize.cpp
  ${CMAKE_SOURCE_DIR}/src/catalog/selection.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/observations.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/eligibility.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/completion.cpp
  ${CMAKE_SOURCE_DIR}/src/generation/canonical.cpp
  ${CMAKE_SOURCE_DIR}/src/db/orbit_rules.cpp)
target_compile_features(kepler_orbit_preview_acceptance PRIVATE cxx_std_20)
target_include_directories(kepler_orbit_preview_acceptance PRIVATE
  ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(kepler_orbit_preview_acceptance PRIVATE
  KEPLER_ORBIT_PREVIEW_BINARY="$<TARGET_FILE:kepler1007-orbit-preview>")

add_test(NAME kepler_orbit_preview_acceptance
  COMMAND ${CMAKE_COMMAND}
    -DKEPLER_ARTIFACT_GZ=${CMAKE_SOURCE_DIR}/assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz
    -DKEPLER_EXPECTED_GZ_SHA256=6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3
    -DKEPLER_EXPECTED_GZ_BYTES=1085150
    -DKEPLER_EXPECTED_CSV_SHA256=0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c
    -DKEPLER_EXPECTED_CSV_BYTES=15296268
    -DKEPLER_OUTPUT_CSV=${CMAKE_CURRENT_BINARY_DIR}/pscomppars-k1007-004-preview.csv
    -DKEPLER_WORKDIR=${CMAKE_CURRENT_BINARY_DIR}/orbit-preview-work
    -DKEPLER_TEST_BINARY=$<TARGET_FILE:kepler_orbit_preview_acceptance>
    -P ${CMAKE_CURRENT_SOURCE_DIR}/orbit_preview_acceptance.cmake)
set_tests_properties(kepler_orbit_preview_acceptance PROPERTIES
  TIMEOUT 300
  PASS_REGULAR_EXPRESSION "kepler_orbit_preview_acceptance: PASS")

# ── K1007-003: opt-in live schema integration test (never registered by default) ──
# Applies V001–V003 (idempotent: skips when already applied with verified
# checksums) and exercises the full schema/store surface against the
# owner-authorized development database `kepler1007`. Requires deliberate
# configuration (-DKEPLER_ENABLE_SCHEMA_TESTS=ON, dedicated build directory),
# labeled "schema-live", and the KEPLER_DB_* environment at runtime; the
# binary refuses to run (non-zero exit, before any I/O) when any required
# variable is missing or when the configured/connected database is anything
# other than `kepler1007` (hard guards; owner correction 2026-12-14).
if(KEPLER_ENABLE_SCHEMA_TESTS)
  add_executable(kepler_schema_live_integration
    test_schema_live.cpp
    ${CMAKE_SOURCE_DIR}/src/db/migration_runner.cpp
    ${CMAKE_SOURCE_DIR}/src/db/orbit_rules.cpp
    ${CMAKE_SOURCE_DIR}/src/db/universe_store.cpp)
  target_compile_features(kepler_schema_live_integration PRIVATE cxx_std_20)
  target_include_directories(kepler_schema_live_integration PRIVATE
    ${CMAKE_SOURCE_DIR}/src)
  target_compile_definitions(kepler_schema_live_integration PRIVATE
    KEPLER_MIGRATIONS_DIR="${CMAKE_SOURCE_DIR}/migrations"
    KEPLER_SRC_DIR="${CMAKE_SOURCE_DIR}/src")
  target_link_libraries(kepler_schema_live_integration PRIVATE
    HishaFramework::DatabaseHost
    HishaFramework::MariaDB)

  add_test(NAME kepler_schema_live_integration
    COMMAND kepler_schema_live_integration)
  set_tests_properties(kepler_schema_live_integration PROPERTIES
    TIMEOUT 300
    LABELS "schema-live")
endif()
