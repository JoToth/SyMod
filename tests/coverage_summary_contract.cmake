if(NOT DEFINED SYMOD_SOURCE_DIR OR NOT DEFINED SYMOD_BINARY_DIR)
  message(FATAL_ERROR "Source and binary directories are required")
endif()
file(REMOVE_RECURSE "${SYMOD_BINARY_DIR}")
file(MAKE_DIRECTORY "${SYMOD_BINARY_DIR}/src" "${SYMOD_BINARY_DIR}/report/gcov/a" "${SYMOD_BINARY_DIR}/report/gcov/b")
file(WRITE "${SYMOD_BINARY_DIR}/report/gcov/a/a.gcov"
  "-:0:Source:${SYMOD_BINARY_DIR}/src/fake.cpp\n1:1:first();\n#####:2:second();\n")
file(WRITE "${SYMOD_BINARY_DIR}/report/gcov/b/b.gcov"
  "-:0:Source:${SYMOD_BINARY_DIR}/src/fake.cpp\n#####:1:first();\n1*:2:second();\n")
execute_process(COMMAND bash "${SYMOD_SOURCE_DIR}/scripts/coverage-summary.sh"
  "${SYMOD_BINARY_DIR}" "${SYMOD_BINARY_DIR}/report" RESULT_VARIABLE result)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "Coverage from separate objects was not combined")
endif()
file(APPEND "${SYMOD_BINARY_DIR}/report/gcov/b/b.gcov" "=====:3:third();\n")
execute_process(COMMAND bash "${SYMOD_SOURCE_DIR}/scripts/coverage-summary.sh"
  "${SYMOD_BINARY_DIR}" "${SYMOD_BINARY_DIR}/report" RESULT_VARIABLE result
  OUTPUT_QUIET ERROR_QUIET)
if(NOT result EQUAL 1)
  message(FATAL_ERROR "Uncovered source line did not fail the gate")
endif()
execute_process(COMMAND bash "${SYMOD_SOURCE_DIR}/scripts/coverage-summary.sh"
  "${SYMOD_BINARY_DIR}" "${SYMOD_BINARY_DIR}/core-report"
  "${SYMOD_BINARY_DIR}/report/gcov/b" --report-only
  RESULT_VARIABLE result OUTPUT_QUIET ERROR_QUIET)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "Per-configuration report failed on uncovered lines")
endif()
file(READ "${SYMOD_BINARY_DIR}/core-report/COVERAGE.md" report)
string(FIND "${report}" "| Uncovered lines | 2 |" missing_count)
if(missing_count EQUAL -1)
  message(FATAL_ERROR "Per-configuration report lost uncovered lines")
endif()
