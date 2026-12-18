if(NOT DEFINED KEPLER_SYNTHETIC_MOONS_TOOL)
  message(FATAL_ERROR "KEPLER_SYNTHETIC_MOONS_TOOL is required")
endif()

execute_process(
  COMMAND "${KEPLER_SYNTHETIC_MOONS_TOOL}" --help
  RESULT_VARIABLE help_result
  OUTPUT_VARIABLE help_output
  ERROR_VARIABLE help_error)
if(NOT help_result EQUAL 0 OR
   NOT help_output MATCHES "usage: kepler1007-synthetic-moons" OR
   help_error MATCHES "error")
  message(FATAL_ERROR
    "help case failed (exit ${help_result}):\n${help_output}${help_error}")
endif()

execute_process(
  COMMAND "${KEPLER_SYNTHETIC_MOONS_TOOL}" --apply
  RESULT_VARIABLE approval_result
  OUTPUT_VARIABLE approval_output
  ERROR_VARIABLE approval_error)
if(NOT approval_result EQUAL 2 OR
   NOT approval_error MATCHES "--apply requires --approved-batch")
  message(FATAL_ERROR
    "missing approval case failed (exit ${approval_result}):\n"
    "${approval_output}${approval_error}")
endif()

execute_process(
  COMMAND "${KEPLER_SYNTHETIC_MOONS_TOOL}" --target-system-count=1000001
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
  COMMAND "${KEPLER_SYNTHETIC_MOONS_TOOL}" --policy-version="bad value"
  RESULT_VARIABLE policy_result
  OUTPUT_VARIABLE policy_output
  ERROR_VARIABLE policy_error)
if(NOT policy_result EQUAL 2 OR
   NOT policy_error MATCHES "invalid --policy-version token")
  message(FATAL_ERROR
    "policy token case failed (exit ${policy_result}):\n"
    "${policy_output}${policy_error}")
endif()

execute_process(
  COMMAND "${KEPLER_SYNTHETIC_MOONS_TOOL}" --batch-size=0
  RESULT_VARIABLE batch_result
  OUTPUT_VARIABLE batch_output
  ERROR_VARIABLE batch_error)
if(NOT batch_result EQUAL 2 OR
   NOT batch_error MATCHES "batch_size is outside")
  message(FATAL_ERROR
    "batch boundary case failed (exit ${batch_result}):\n"
    "${batch_output}${batch_error}")
endif()

message(STATUS "synthetic moon CLI positive/negative cases passed")
