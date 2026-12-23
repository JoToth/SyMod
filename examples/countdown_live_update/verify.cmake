execute_process(COMMAND "${EXAMPLE}" "${V1}" "${V2}" "${V3}" "${V4}" 5 "${SEED}"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 15)
if(NOT result STREQUAL "0")
  message(FATAL_ERROR "Counter demo failed: ${result}\n${output}\n${errors}")
endif()
set(previous -1)
foreach(marker IN ITEMS "delta=1 version=v1" "UPDATE v1 -> v2 committed"
    "delta=2 version=v2" "UPDATE v2 -> v3 failed; rollback to v2"
    "UPDATE v2 -> v4 committed" "count=0 delta=-1 version=v4" "COUNTDOWN PASS")
  string(FIND "${output}" "${marker}" position)
  if(position LESS_EQUAL previous)
    message(FATAL_ERROR "Missing or unordered marker: ${marker}\n${output}")
  endif()
  set(previous ${position})
endforeach()
