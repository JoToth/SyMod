cmake_minimum_required(VERSION 3.25)
project(SyMod VERSION 1.0.1 LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SYMOD_BUILD_TESTS "Build SyMod tests" ON)
option(SYMOD_BUILD_EXAMPLES "Build SyMod immersive examples" ON)
option(SYMOD_BUILD_DOCS "Enable the Doxygen documentation target" OFF)
option(SYMOD_ENABLE_COVERAGE "Enable gcov coverage instrumentation" OFF)
option(SYMOD_ENABLE_TSAN "Enable ThreadSanitizer instrumentation" OFF)
option(SYMOD_ENABLE_ASAN "Enable AddressSanitizer instrumentation" OFF)
option(SYMOD_ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer instrumentation" OFF)
option(SYMOD_ENABLE_WORKERS_ISOLATION "Build the Workers isolated trust verifier" OFF)
option(SYMOD_BUILD_OPENSSL_TRUST_BACKEND "Build the isolated OpenSSL trust-verification backend component" ON)

if(SYMOD_ENABLE_TSAN AND SYMOD_ENABLE_COVERAGE)
  message(FATAL_ERROR "SYMOD_ENABLE_TSAN and SYMOD_ENABLE_COVERAGE cannot be enabled together")
endif()

if((SYMOD_ENABLE_ASAN OR SYMOD_ENABLE_UBSAN) AND SYMOD_ENABLE_COVERAGE)
  message(FATAL_ERROR "ASan/UBSan instrumentation and coverage cannot be enabled together")
endif()

if(SYMOD_ENABLE_TSAN AND (SYMOD_ENABLE_ASAN OR SYMOD_ENABLE_UBSAN))
  message(FATAL_ERROR "ThreadSanitizer cannot be combined with AddressSanitizer or UndefinedBehaviorSanitizer")
endif()

if(SYMOD_ENABLE_TSAN AND NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  message(FATAL_ERROR "SYMOD_ENABLE_TSAN currently requires GCC or Clang")
endif()

if((SYMOD_ENABLE_ASAN OR SYMOD_ENABLE_UBSAN) AND NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  message(FATAL_ERROR "SYMOD_ENABLE_ASAN/SYMOD_ENABLE_UBSAN currently require GCC or Clang")
endif()

if(SYMOD_BUILD_TESTS)
  find_package(Catch2 3.13 CONFIG QUIET)
endif()
if((SYMOD_BUILD_TESTS AND NOT TARGET Catch2::Catch2WithMain) OR
   (SYMOD_ENABLE_WORKERS_ISOLATION AND NOT TARGET Workers::Workers))
  include(cmake/BootstrapCppDeps.cmake)
  include(deps.cmake)
  cppdeps_install_all(WRITE_LOCKFILE)
endif()

add_library(symod
  src/active_call_gate.cpp
  src/lifecycle_coordinator.cpp
  src/manager_state_coordinator.cpp
  src/attribute.cpp
  src/shared_library.cpp
  src/opened_plugin_artifact.cpp
  src/plugin.cpp
  src/plugin_manager.cpp
  src/plugin_artifact_watcher.cpp
  src/reload_policy.cpp
  src/artifact_migration_planner.cpp
  src/release_compatibility_planner.cpp
  src/release_state_compatibility_planner.cpp
  src/state_migration_planner.cpp
  src/state_migration_executor.cpp
  src/live_change_planner.cpp
  src/live_change_executor.cpp
  src/live_change_host.cpp
  src/live_change_orchestrator.cpp
  src/trust_policy.cpp
  src/trust_manifest.cpp
  src/signed_manifest_codec.cpp
  src/trust_envelope.cpp
  src/certificate_chain_verifier.cpp
  src/signature_verifier.cpp
)
add_library(SyMod::symod ALIAS symod)
target_include_directories(symod PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(symod PRIVATE ${CMAKE_DL_LIBS})

if(SYMOD_ENABLE_WORKERS_ISOLATION AND NOT SYMOD_BUILD_OPENSSL_TRUST_BACKEND)
  message(FATAL_ERROR "Workers isolation requires the OpenSSL trust backend")
endif()

if(SYMOD_BUILD_OPENSSL_TRUST_BACKEND)
  find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
  add_library(symod_openssl_trust_backend STATIC src/openssl_trust_backend.cpp)
  add_library(SyMod::openssl_trust_backend ALIAS symod_openssl_trust_backend)
  target_include_directories(symod_openssl_trust_backend PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
  )
  set_target_properties(symod_openssl_trust_backend PROPERTIES
    EXPORT_NAME openssl_trust_backend
  )
  target_compile_features(symod_openssl_trust_backend PUBLIC cxx_std_20)
  target_compile_options(symod_openssl_trust_backend PRIVATE -Wall -Wextra -Wpedantic)
  target_link_libraries(symod_openssl_trust_backend PRIVATE SyMod::symod OpenSSL::Crypto)
endif()

if(SYMOD_ENABLE_WORKERS_ISOLATION)
  if(NOT TARGET Workers::Workers)
    message(FATAL_ERROR "CppDeps did not provide Workers::Workers")
  endif()
  # Used by the installed-consumer acceptance test. ExternalProject installs
  # the complete Workers package, including its launcher and SyError metadata.
  get_target_property(_workers_library Workers::Workers IMPORTED_LOCATION)
  if(_workers_library)
    # CppDeps publishes the library artifact without upstream usage
    # requirements. Match the options used for the isolated Workers build.
    set_property(TARGET Workers::Workers APPEND PROPERTY
      INTERFACE_COMPILE_DEFINITIONS
      WORKERS_ENABLE_PROCESS_RUNTIME=1 WORKERS_ENABLE_TLS=0
      WORKERS_ENABLE_MULTINODE=1 WORKERS_ENABLE_TCP=1 WORKERS_ENABLE_MQTT=0
      THREADS_PER_CPU_CORE=1)
    set_property(TARGET Workers::Workers APPEND PROPERTY INTERFACE_COMPILE_FEATURES cxx_std_20)
    get_filename_component(_workers_libdir "${_workers_library}" DIRECTORY)
    get_filename_component(_workers_prefix "${_workers_libdir}" DIRECTORY)
    file(WRITE "${CMAKE_BINARY_DIR}/symod-workers-prefix.txt" "${_workers_prefix}\n")
  endif()
  find_package(Threads REQUIRED)
  # A private-root verifier must be self-contained. No host library tree is mounted.
  find_library(SYMOD_CRYPTO_STATIC NAMES libcrypto.a REQUIRED)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SYMOD_CRYPTO_DEPS REQUIRED libcrypto)
  set(_crypto_extra)
  foreach(_lib IN LISTS SYMOD_CRYPTO_DEPS_STATIC_LIBRARIES)
    if(NOT _lib STREQUAL "crypto")
      list(APPEND _crypto_extra "${_lib}")
    endif()
  endforeach()
  add_library(symod_workers_isolation STATIC src/workers_isolated_admission.cpp)
  add_library(SyMod::workers_isolation ALIAS symod_workers_isolation)
  set_target_properties(symod_workers_isolation PROPERTIES EXPORT_NAME workers_isolation)
  target_link_libraries(symod_workers_isolation PUBLIC symod PRIVATE Workers::Workers)
  target_compile_features(symod_workers_isolation PUBLIC cxx_std_20)
  target_compile_options(symod_workers_isolation PRIVATE -Wall -Wextra -Wpedantic)
  add_executable(symod_trust_verifier
    src/workers_trust_verifier.cpp src/openssl_trust_backend.cpp
    src/trust_envelope.cpp src/trust_manifest.cpp src/trust_policy.cpp src/signed_manifest_codec.cpp)
  target_include_directories(symod_trust_verifier PRIVATE include "${OPENSSL_INCLUDE_DIR}")
  target_compile_features(symod_trust_verifier PRIVATE cxx_std_20)
  target_link_options(symod_trust_verifier PRIVATE -static)
  target_link_libraries(symod_trust_verifier PRIVATE "${SYMOD_CRYPTO_STATIC}" ${_crypto_extra} Threads::Threads ${CMAKE_DL_LIBS})
  install(TARGETS symod_workers_isolation EXPORT SyModWorkersTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
  install(TARGETS symod_trust_verifier RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/symod)
endif()

if(SYMOD_ENABLE_TSAN)
  add_library(symod_tsan INTERFACE)
  target_compile_options(symod_tsan INTERFACE -fsanitize=thread -fno-omit-frame-pointer -g)
  target_link_options(symod_tsan INTERFACE -fsanitize=thread)
  target_link_libraries(symod PUBLIC $<BUILD_INTERFACE:symod_tsan>)
endif()

if(SYMOD_ENABLE_ASAN OR SYMOD_ENABLE_UBSAN)
  add_library(symod_sanitizers INTERFACE)
  target_compile_options(symod_sanitizers INTERFACE -fno-omit-frame-pointer -g)

  if(SYMOD_ENABLE_ASAN)
    target_compile_options(symod_sanitizers INTERFACE -fsanitize=address)
    target_link_options(symod_sanitizers INTERFACE -fsanitize=address)
  endif()

  if(SYMOD_ENABLE_UBSAN)
    target_compile_options(symod_sanitizers INTERFACE -fsanitize=undefined)
    target_link_options(symod_sanitizers INTERFACE -fsanitize=undefined)
  endif()

  target_link_libraries(symod PUBLIC $<BUILD_INTERFACE:symod_sanitizers>)
endif()
target_compile_features(symod PUBLIC cxx_std_20)
target_compile_options(symod PRIVATE -Wall -Wextra -Wpedantic)

if(SYMOD_ENABLE_COVERAGE)
  if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    message(FATAL_ERROR "SYMOD_ENABLE_COVERAGE currently requires GCC/gcov")
  endif()
  add_library(symod_coverage INTERFACE)
  target_compile_options(symod_coverage INTERFACE --coverage -O0 -g)
  target_link_options(symod_coverage INTERFACE --coverage)
  target_link_libraries(symod PUBLIC $<BUILD_INTERFACE:symod_coverage>)
  if(TARGET symod_trust_verifier)
    target_link_libraries(symod_trust_verifier PRIVATE symod_coverage)
  endif()
endif()

if(SYMOD_BUILD_TESTS)
  include(CTest)
  enable_testing()
  add_subdirectory(tests)
endif()

if(SYMOD_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()

if(SYMOD_BUILD_DOCS)
  find_package(Doxygen REQUIRED)
  file(GLOB_RECURSE SYMOD_DOXYGEN_MARKDOWN CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/docs/*.md"
    "${CMAKE_CURRENT_SOURCE_DIR}/examples/*.md"
  )
  set(SYMOD_DOXYGEN_MARKDOWN_INPUT "")
  foreach(markdown IN LISTS SYMOD_DOXYGEN_MARKDOWN)
    string(APPEND SYMOD_DOXYGEN_MARKDOWN_INPUT " \"${markdown}\"")
  endforeach()
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/docs/Doxyfile.in"
    "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile"
    @ONLY
  )
  add_custom_target(doxygen
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/docs/doxygen"
    COMMAND Doxygen::doxygen "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/docs/doxygen/html/index.html"
    COMMENT "Generating SyMod API documentation"
    VERBATIM
  )
endif()


install(TARGETS symod
  EXPORT SyModTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

set(SYMOD_PACKAGE_HAS_OPENSSL_TRUST_BACKEND OFF)
if(TARGET symod_openssl_trust_backend)
  set(SYMOD_PACKAGE_HAS_OPENSSL_TRUST_BACKEND ON)
  install(TARGETS symod_openssl_trust_backend
    EXPORT SyModOpenSSLTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
  )
endif()

install(DIRECTORY include/symod
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
  PATTERN "detail" EXCLUDE
  PATTERN "openssl_trust_backend.hpp" EXCLUDE
  PATTERN "workers_isolated_admission.hpp" EXCLUDE
)

if(NOT SYMOD_ENABLE_WORKERS_ISOLATION)
  # The Workers adapter has an optional external dependency.
  install(CODE "message(STATUS \"Workers isolation adapter disabled\")")
else()
  install(FILES include/symod/workers_isolated_admission.hpp
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/symod)
endif()

if(TARGET symod_openssl_trust_backend)
  install(FILES include/symod/openssl_trust_backend.hpp
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/symod
  )
endif()

set(SYMOD_CMAKE_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/SyMod")

configure_package_config_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/SyModConfig.cmake.in"
  "${CMAKE_CURRENT_BINARY_DIR}/SyModConfig.cmake"
  INSTALL_DESTINATION "${SYMOD_CMAKE_INSTALL_DIR}"
)

write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/SyModConfigVersion.cmake"
  VERSION "${PROJECT_VERSION}"
  COMPATIBILITY SameMajorVersion
)

install(EXPORT SyModTargets
  FILE SyModTargets.cmake
  NAMESPACE SyMod::
  DESTINATION "${SYMOD_CMAKE_INSTALL_DIR}"
)
if(TARGET symod_openssl_trust_backend)
  install(EXPORT SyModOpenSSLTargets FILE SyModOpenSSLTargets.cmake
    NAMESPACE SyMod:: DESTINATION "${SYMOD_CMAKE_INSTALL_DIR}")
endif()
if(TARGET symod_workers_isolation)
  install(EXPORT SyModWorkersTargets FILE SyModWorkersTargets.cmake
    NAMESPACE SyMod:: DESTINATION "${SYMOD_CMAKE_INSTALL_DIR}")
endif()

install(FILES
  "${CMAKE_CURRENT_BINARY_DIR}/SyModConfig.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/SyModConfigVersion.cmake"
  DESTINATION "${SYMOD_CMAKE_INSTALL_DIR}"
)
