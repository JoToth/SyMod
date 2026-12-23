execute_process(
  COMMAND "${EXAMPLE}" "${HEALTHY_PLUGIN}" "${FAILING_PLUGIN}"
  RESULT_VARIABLE result
  OUTPUT_VARIABLE output
  ERROR_VARIABLE error_output)

if(NOT result EQUAL 0)
  message(FATAL_ERROR "observability example exited with ${result}: ${error_output}")
endif()

function(require_text needle)
  string(FIND "${output}" "${needle}" position)
  if(position EQUAL -1)
    message(FATAL_ERROR "missing immersive timeline evidence: '${needle}'\nOutput:\n${output}")
  endif()
endfunction()

function(require_correlated_pair started_prefix completed_prefix)
  string(REGEX MATCH "${started_prefix} operation_id=([0-9]+)" started_match "${output}")
  if(NOT started_match)
    message(FATAL_ERROR "missing started operation evidence: '${started_prefix}'\nOutput:\n${output}")
  endif()
  set(operation_id "${CMAKE_MATCH_1}")
  require_text("${completed_prefix} operation_id=${operation_id}")
endfunction()

require_correlated_pair(
  "lifecycle load started plugin=symod.example.healthy"
  "lifecycle load succeeded plugin=symod.example.healthy")
require_correlated_pair(
  "lifecycle start started plugin=symod.example.healthy"
  "lifecycle start succeeded plugin=symod.example.healthy")
require_correlated_pair(
  "lifecycle start started plugin=symod.example.failing-start"
  "lifecycle start failed plugin=symod.example.failing-start")
require_text("failure category=exception detail=plugin start callback failed")
require_correlated_pair(
  "lifecycle unload started plugin=symod.example.failing-start"
  "lifecycle unload succeeded plugin=symod.example.failing-start")
require_text("recovery unload succeeded plugin=symod.example.failing-start")
require_correlated_pair(
  "state_migration execute started"
  "state_migration execute succeeded")
require_correlated_pair(
  "live_change apply started"
  "live_change apply succeeded")

string(FIND "${output}" "lifecycle start failed plugin=symod.example.failing-start" failure_position)
string(FIND "${output}" "recovery unload succeeded plugin=symod.example.failing-start" recovery_position)
if(failure_position EQUAL -1 OR recovery_position EQUAL -1 OR recovery_position LESS failure_position)
  message(FATAL_ERROR "recovery evidence must occur after the failed start\nOutput:\n${output}")
endif()
