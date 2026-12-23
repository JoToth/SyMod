execute_process(
  COMMAND "${EXAMPLE}" "${PLUGIN_V1}" "${PLUGIN_V2}"
  RESULT_VARIABLE result
  OUTPUT_VARIABLE output
  ERROR_VARIABLE error_output)

if(NOT result EQUAL 0)
  message(FATAL_ERROR "production best-practices example failed (${result}):\n${output}\n${error_output}")
endif()

set(required_evidence
  "call handle acquired plugin=symod.example.best-practices"
  "unload blocked while call handle is live"
  "unload completed after call handle release"
  "stateful reload blocked while call handle is live"
  "stateful reload completed after call handle release"
  "post-reload call handle acquired plugin=symod.example.best-practices"
  "shutdown completed cleanly")

set(previous_position -1)
foreach(evidence IN LISTS required_evidence)
  string(FIND "${output}" "${evidence}" position)
  if(position EQUAL -1)
    message(FATAL_ERROR "GREEN #7 regression: missing production best-practice evidence: '${evidence}'\n\nOutput:\n${output}")
  endif()
  if(position LESS_EQUAL previous_position)
    message(FATAL_ERROR "GREEN #7 regression: best-practice evidence is out of order at '${evidence}'\n\nOutput:\n${output}")
  endif()
  set(previous_position ${position})
endforeach()
