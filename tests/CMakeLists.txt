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
