if(NOT DEFINED SYMOD_SOURCE_DIR)
  message(FATAL_ERROR "SYMOD_SOURCE_DIR is required")
endif()

if(NOT DEFINED SYMOD_BINARY_DIR)
  message(FATAL_ERROR "SYMOD_BINARY_DIR is required")
endif()

file(REMOVE_RECURSE "${SYMOD_BINARY_DIR}")
file(MAKE_DIRECTORY "${SYMOD_BINARY_DIR}/bin")
set(log_path "${SYMOD_BINARY_DIR}/commands.log")

file(WRITE "${SYMOD_BINARY_DIR}/bin/cmake" [=[#!/usr/bin/env bash
set -euo pipefail
printf 'cmake %s\n' "$*" >> "$SYMOD_VERIFY_CONTRACT_LOG"
exit 0
]=])
file(WRITE "${SYMOD_BINARY_DIR}/bin/ctest" [=[#!/usr/bin/env bash
set -euo pipefail
printf 'ctest %s\n' "$*" >> "$SYMOD_VERIFY_CONTRACT_LOG"
exit 0
]=])
file(WRITE "${SYMOD_BINARY_DIR}/bin/nproc" [=[#!/usr/bin/env bash
printf '2\n'
]=])
execute_process(COMMAND chmod +x
  "${SYMOD_BINARY_DIR}/bin/cmake"
  "${SYMOD_BINARY_DIR}/bin/ctest"
  "${SYMOD_BINARY_DIR}/bin/nproc")

execute_process(
  COMMAND "${CMAKE_COMMAND}" -E env
    "PATH=${SYMOD_BINARY_DIR}/bin:$ENV{PATH}"
    "SYMOD_VERIFY_CONTRACT_LOG=${log_path}"
    "SYMOD_VERIFY_BUILD_ROOT=${SYMOD_BINARY_DIR}/build-root"
    bash "${SYMOD_SOURCE_DIR}/scripts/verify.sh" stress
  WORKING_DIRECTORY "${SYMOD_SOURCE_DIR}"
  RESULT_VARIABLE verify_result
  OUTPUT_VARIABLE verify_stdout
  ERROR_VARIABLE verify_stderr
)

if(NOT verify_result EQUAL 0)
  message(FATAL_ERROR
    "RED #15: scripts/verify.sh does not expose a working dedicated stress-gate mode.\n"
    "stdout:\n${verify_stdout}\n"
    "stderr:\n${verify_stderr}")
endif()

if(NOT EXISTS "${log_path}")
  message(FATAL_ERROR "RED #15: stress verification mode did not invoke build/test commands")
endif()

file(READ "${log_path}" commands)
foreach(required IN ITEMS
    "-DSYMOD_BUILD_TESTS=ON"
    "-DSYMOD_ENABLE_COVERAGE=OFF"
    "ctest --test-dir"
    "--output-on-failure"
    "--repeat until-fail:20"
    "-R plugin manager survives repeated call-handle and unload-load races")
  string(FIND "${commands}" "${required}" found)
  if(found EQUAL -1)
    message(FATAL_ERROR
      "RED #15: stress verification mode is missing required evidence '${required}'.\n"
      "Commands:\n${commands}")
  endif()
endforeach()
