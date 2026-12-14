# Kepler-1007 tests (approved Phase A proposal, Q3: three CTest tests).
#
# T1 (kepler_positive_sdk_integration) runs the application binary itself.
# T2 (kepler_negative_host_failure) exercises a meaningful SDK failure path.
# T3 (kepler_negative_package_discovery) proves that deliberately disabled
# HishaFramework package discovery fails configuration.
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
