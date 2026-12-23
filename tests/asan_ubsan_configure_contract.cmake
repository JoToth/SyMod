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
    -DSYMOD_BUILD_EXAMPLES=OFF
    -DSYMOD_ENABLE_COVERAGE=OFF
    -DSYMOD_ENABLE_TSAN=OFF
    -DSYMOD_ENABLE_ASAN=ON
    -DSYMOD_ENABLE_UBSAN=ON
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  RESULT_VARIABLE configure_result
  OUTPUT_VARIABLE configure_stdout
  ERROR_VARIABLE configure_stderr
)

if(NOT configure_result EQUAL 0)
  message(FATAL_ERROR
    "ASan/UBSan-enabled project configuration must succeed.\n"
    "stdout:\n${configure_stdout}\n"
    "stderr:\n${configure_stderr}")
endif()

set(compile_commands_path "${SYMOD_BINARY_DIR}/compile_commands.json")
if(NOT EXISTS "${compile_commands_path}")
  message(FATAL_ERROR "ASan/UBSan contract requires compile_commands.json")
endif()

file(READ "${compile_commands_path}" compile_commands)

if(NOT compile_commands MATCHES "-fsanitize=address")
  message(FATAL_ERROR
    "RED #1: ASan instrumentation is not propagated to SyMod compilation")
endif()

if(NOT compile_commands MATCHES "-fsanitize=undefined")
  message(FATAL_ERROR
    "RED #1: UBSan instrumentation is not propagated to SyMod compilation")
endif()
