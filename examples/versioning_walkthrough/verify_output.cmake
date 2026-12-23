execute_process(
  COMMAND "${EXAMPLE}" "${PLUGIN_V23}" "${PLUGIN_V24}" "${PLUGIN_V25}"
  RESULT_VARIABLE result
  OUTPUT_VARIABLE output
  ERROR_VARIABLE error_output)

if(NOT result EQUAL 0)
  message(FATAL_ERROR "versioning walkthrough failed (${result}):\n${output}\n${error_output}")
endif()

set(required_evidence
  "loaded release=2.3.0 schema=1"
  "direct upgrade committed route=2.3.0->2.4.0 schema=1->2"
  "direct upgrade committed route=2.4.0->2.5.0 schema=2->3"
  "multi-hop downgrade committed route=2.5.0->2.4.0->2.3.0 schema=3->2->1"
  "rejected directed transition route=2.3.0->2.5.0"
  "shutdown completed cleanly")

set(previous_position -1)
foreach(evidence IN LISTS required_evidence)
  string(FIND "${output}" "${evidence}" position)
  if(position EQUAL -1)
    message(FATAL_ERROR "RED #7: missing versioning walkthrough evidence: '${evidence}'\n\nOutput:\n${output}")
  endif()
  if(position LESS_EQUAL previous_position)
    message(FATAL_ERROR "RED #7: versioning walkthrough evidence is out of order at '${evidence}'\n\nOutput:\n${output}")
  endif()
  set(previous_position ${position})
endforeach()
