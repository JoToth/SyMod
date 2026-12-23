if(NOT DEFINED SYMOD_SOURCE_DIR)
  message(FATAL_ERROR "SYMOD_SOURCE_DIR is required")
endif()

if(NOT DEFINED SYMOD_BINARY_DIR)
  message(FATAL_ERROR "SYMOD_BINARY_DIR is required")
endif()

file(REMOVE_RECURSE "${SYMOD_BINARY_DIR}")

execute_process(
  COMMAND "${CMAKE_COMMAND}"
    -S "${SYMOD_SOURCE_DIR}"
    -B "${SYMOD_BINARY_DIR}"
    -DSYMOD_BUILD_TESTS=OFF
    -DSYMOD_ENABLE_COVERAGE=OFF
    -DSYMOD_ENABLE_TSAN=ON
  RESULT_VARIABLE configure_result
  OUTPUT_VARIABLE configure_stdout
  ERROR_VARIABLE configure_stderr
)

if(NOT configure_result EQUAL 0)
  message(FATAL_ERROR
    "TSan-enabled project configuration must succeed.\n"
    "stdout:\n${configure_stdout}\n"
    "stderr:\n${configure_stderr}")
endif()
