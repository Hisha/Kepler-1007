# Kepler-1007 tests (approved K1007-002 Phase A proposal: T1–T4 always,
# T6 opt-in live acceptance).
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
