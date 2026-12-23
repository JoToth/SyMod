if(NOT TARGET SyMod::workers_isolation)
  return()
endif()
add_executable(symod_workers_trust_demo main.cpp)
target_link_libraries(symod_workers_trust_demo PRIVATE SyMod::workers_isolation OpenSSL::Crypto)
add_dependencies(symod_workers_trust_demo symod_trust_verifier symod_topology_plugin_1)
if(SYMOD_BUILD_TESTS)
  # Diagnostic profile is usable on hosts without mount namespace privileges.
  add_test(NAME "Workers trust demo verifies and rejects a tampered signature"
    COMMAND symod_workers_trust_demo $<TARGET_FILE:symod_topology_plugin_1>
      $<TARGET_FILE:symod_trust_verifier> --diagnostic-shared-root)
  set_tests_properties("Workers trust demo verifies and rejects a tampered signature" PROPERTIES TIMEOUT 40)
endif()
