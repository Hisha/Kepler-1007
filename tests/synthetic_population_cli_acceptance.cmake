if(NOT DEFINED KEPLER_SYNTHETIC_POPULATE_TOOL)
  message(FATAL_ERROR "KEPLER_SYNTHETIC_POPULATE_TOOL is required")
endif()

execute_process(
  COMMAND "${KEPLER_SYNTHETIC_POPULATE_TOOL}" --help
  RESULT_VARIABLE help_result
  OUTPUT_VARIABLE help_output
  ERROR_VARIABLE help_error)
if(NOT help_result EQUAL 0 OR
   NOT help_output MATCHES "usage: kepler1007-synthetic-populate" OR
   help_error MATCHES "error")
  message(FATAL_ERROR
    "help case failed (exit ${help_result}):\n${help_output}${help_error}")
endif()

execute_process(
  COMMAND "${KEPLER_SYNTHETIC_POPULATE_TOOL}" --apply
  RESULT_VARIABLE missing_approval_result
  OUTPUT_VARIABLE missing_approval_output
  ERROR_VARIABLE missing_approval_error)
if(NOT missing_approval_result EQUAL 2 OR
   NOT missing_approval_error MATCHES "--apply requires --approved-batch")
  message(FATAL_ERROR
    "missing approval case failed (exit ${missing_approval_result}):\n"
    "${missing_approval_output}${missing_approval_error}")
endif()

execute_process(
  COMMAND "${KEPLER_SYNTHETIC_POPULATE_TOOL}" --target-system-count=1000001
  RESULT_VARIABLE target_result
  OUTPUT_VARIABLE target_output
  ERROR_VARIABLE target_error)
if(NOT target_result EQUAL 2 OR
   NOT target_error MATCHES "target_system_count")
  message(FATAL_ERROR
    "target boundary case failed (exit ${target_result}):\n"
    "${target_output}${target_error}")
endif()

execute_process(
  COMMAND "${KEPLER_SYNTHETIC_POPULATE_TOOL}" --binary-fraction=nan
  RESULT_VARIABLE nan_result
  OUTPUT_VARIABLE nan_output
  ERROR_VARIABLE nan_error)
if(NOT nan_result EQUAL 2 OR
   NOT nan_error MATCHES "configuration contains an invalid finite range")
  message(FATAL_ERROR
    "NaN policy case failed (exit ${nan_result}):\n${nan_output}${nan_error}")
endif()

execute_process(
  COMMAND "${KEPLER_SYNTHETIC_POPULATE_TOOL}" --batch-size=0
  RESULT_VARIABLE batch_result
  OUTPUT_VARIABLE batch_output
  ERROR_VARIABLE batch_error)
if(NOT batch_result EQUAL 2 OR
   NOT batch_error MATCHES "batch_size is outside")
  message(FATAL_ERROR
    "batch boundary case failed (exit ${batch_result}):\n"
    "${batch_output}${batch_error}")
endif()

message(STATUS "synthetic population CLI positive/negative cases passed")
