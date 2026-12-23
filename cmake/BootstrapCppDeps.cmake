# Load the upstream standalone CppDeps bootstrapper.
set(SYMOD_CPPDEPS_VERSION "1.2.1")
set(SYMOD_CPPDEPS_BOOTSTRAP_SHA256
  "2cff03326e2efad8f6b850bbc5fdc3d8fb24377c62b5e2bbf2194552c4141260")
set(SYMOD_CPPDEPS_BOOTSTRAP_DIR "${CMAKE_BINARY_DIR}/_cppdeps")
set(SYMOD_CPPDEPS_BOOTSTRAP_FILE "${SYMOD_CPPDEPS_BOOTSTRAP_DIR}/cppdeps-bootstrap.cmake")

# CppDeps v1.2.1. Pin the commit so a moved tag cannot change the build.
# The upstream bootstrapper also supports CPPDEPS_BOOTSTRAP_SOURCE_DIR.
set(CPPDEPS_BOOTSTRAP_GIT_TAG "22de6c1f57600ebf112c9a350e3f5f85e47b3518" CACHE STRING
  "CppDeps Git revision used by the upstream bootstrapper")

if(NOT EXISTS "${SYMOD_CPPDEPS_BOOTSTRAP_FILE}")
  file(MAKE_DIRECTORY "${SYMOD_CPPDEPS_BOOTSTRAP_DIR}")
  file(DOWNLOAD
    "https://raw.githubusercontent.com/JoToth/cppdeps/v${SYMOD_CPPDEPS_VERSION}/bootstrap/cppdeps-bootstrap.cmake"
    "${SYMOD_CPPDEPS_BOOTSTRAP_FILE}"
    TLS_VERIFY ON
    STATUS download_status)
  list(GET download_status 0 download_code)
  list(GET download_status 1 download_message)
  if(NOT download_code EQUAL 0)
    file(REMOVE "${SYMOD_CPPDEPS_BOOTSTRAP_FILE}")
    message(FATAL_ERROR "Failed to download the CppDeps bootstrapper: ${download_message}")
  endif()
endif()

file(SHA256 "${SYMOD_CPPDEPS_BOOTSTRAP_FILE}" actual_bootstrap_sha256)
if(NOT actual_bootstrap_sha256 STREQUAL SYMOD_CPPDEPS_BOOTSTRAP_SHA256)
  message(FATAL_ERROR "CppDeps bootstrapper checksum mismatch.")
endif()

include("${SYMOD_CPPDEPS_BOOTSTRAP_FILE}")
if(NOT CPPDEPS_VERSION STREQUAL SYMOD_CPPDEPS_VERSION)
  message(FATAL_ERROR "SyMod expects CppDeps ${SYMOD_CPPDEPS_VERSION}, got ${CPPDEPS_VERSION}.")
endif()
