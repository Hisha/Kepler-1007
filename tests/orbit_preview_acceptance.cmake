# K1007-008 orbit preview acceptance registration (CMake script mode).
#
# Runs as the kepler_orbit_preview_acceptance CTest:
#   1. verifies the compressed-artifact pin (sha256 + byte count) of the
#      COMMITTED K1007-004 artifact (read-only);
#   2. decompresses it into the build tree (Git-ignored);
#   3. verifies the uncompressed pin (bytes + sha256) — the acceptance
#      binary re-verifies this itself as defense in depth;
#   4. runs the acceptance binary on the decompressed snapshot (argv[1])
#      with a per-test work directory (argv[2]) and fails the test on any
#      non-zero exit, propagating its output.
#
# No database, no network, no environment dependency. All required inputs
# are passed with -D by tests/CMakeLists.txt.
foreach(required
    KEPLER_ARTIFACT_GZ
    KEPLER_EXPECTED_GZ_SHA256
    KEPLER_EXPECTED_GZ_BYTES
    KEPLER_EXPECTED_CSV_SHA256
    KEPLER_EXPECTED_CSV_BYTES
    KEPLER_OUTPUT_CSV
    KEPLER_WORKDIR
    KEPLER_TEST_BINARY)
  if(NOT DEFINED ${required})
    message(FATAL_ERROR "missing required variable: ${required}")
  endif()
endforeach()

if(NOT EXISTS "${KEPLER_ARTIFACT_GZ}")
  message(FATAL_ERROR "committed artifact not found: ${KEPLER_ARTIFACT_GZ}")
endif()

# 1) Compressed-artifact pin.
execute_process(
  COMMAND ${CMAKE_COMMAND} -E sha256sum "${KEPLER_ARTIFACT_GZ}"
  OUTPUT_VARIABLE gz_sum_output
  RESULT_VARIABLE gz_sum_result)
if(NOT gz_sum_result EQUAL 0)
  message(FATAL_ERROR "sha256sum failed for ${KEPLER_ARTIFACT_GZ}")
endif()
string(REGEX MATCH "^([0-9a-f]+)" gz_sum "${gz_sum_output}")
if(NOT gz_sum STREQUAL "${KEPLER_EXPECTED_GZ_SHA256}")
  message(FATAL_ERROR
    "gz sha256 mismatch: got ${gz_sum}, expected ${KEPLER_EXPECTED_GZ_SHA256}")
endif()
file(SIZE "${KEPLER_ARTIFACT_GZ}" gz_bytes)
if(NOT gz_bytes EQUAL ${KEPLER_EXPECTED_GZ_BYTES})
  message(FATAL_ERROR
    "gz size mismatch: got ${gz_bytes}, expected ${KEPLER_EXPECTED_GZ_BYTES}")
endif()
message(STATUS "artifact gz pin verified: ${gz_sum}")

# 2) Decompress into the build tree (stale output removed first).
find_program(KEPLER_GZIP_program gzip REQUIRED)
file(REMOVE "${KEPLER_OUTPUT_CSV}")
execute_process(
  COMMAND ${KEPLER_GZIP_program} -dc "${KEPLER_ARTIFACT_GZ}"
  OUTPUT_FILE "${KEPLER_OUTPUT_CSV}"
  RESULT_VARIABLE gzip_result)
if(NOT gzip_result EQUAL 0)
  message(FATAL_ERROR "gzip -dc failed with result ${gzip_result}")
endif()

# 3) Uncompressed pin (bytes + sha256).
file(SIZE "${KEPLER_OUTPUT_CSV}" csv_bytes)
if(NOT csv_bytes EQUAL ${KEPLER_EXPECTED_CSV_BYTES})
  message(FATAL_ERROR
    "csv size mismatch: got ${csv_bytes}, expected ${KEPLER_EXPECTED_CSV_BYTES}")
endif()
execute_process(
  COMMAND ${CMAKE_COMMAND} -E sha256sum "${KEPLER_OUTPUT_CSV}"
  OUTPUT_VARIABLE csv_sum_output
  RESULT_VARIABLE csv_sum_result)
if(NOT csv_sum_result EQUAL 0)
  message(FATAL_ERROR "sha256sum failed for ${KEPLER_OUTPUT_CSV}")
endif()
string(REGEX MATCH "^([0-9a-f]+)" csv_sum "${csv_sum_output}")
if(NOT csv_sum STREQUAL "${KEPLER_EXPECTED_CSV_SHA256}")
  message(FATAL_ERROR
    "csv sha256 mismatch: got ${csv_sum}, expected ${KEPLER_EXPECTED_CSV_SHA256}")
endif()
message(STATUS "snapshot uncompressed pin verified: ${csv_sum} (${csv_bytes} bytes)")

# 4) Run the acceptance binary (offline, read-only) with the work directory.
file(MAKE_DIRECTORY "${KEPLER_WORKDIR}")
execute_process(
  COMMAND "${KEPLER_TEST_BINARY}" "${KEPLER_OUTPUT_CSV}" "${KEPLER_WORKDIR}"
  RESULT_VARIABLE test_result
  OUTPUT_VARIABLE test_output
  ERROR_VARIABLE test_error)
if(test_output)
  string(STRIP "${test_output}" test_output_stripped)
  message(STATUS "acceptance output: ${test_output_stripped}")
endif()
if(NOT test_result EQUAL 0)
  message(FATAL_ERROR
    "acceptance binary failed (exit ${test_result}):\n${test_output}${test_error}")
endif()
message(STATUS "kepler_orbit_preview_acceptance: PASS")