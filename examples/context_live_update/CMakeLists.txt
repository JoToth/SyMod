foreach(version RANGE 1 3)
  add_library(symod_context_v${version} MODULE plugin.cpp)
  target_link_libraries(symod_context_v${version} PRIVATE SyMod::symod)
  target_compile_definitions(symod_context_v${version} PRIVATE DEMO_VERSION=${version})
  set_target_properties(symod_context_v${version} PROPERTIES PREFIX "")
endforeach()
add_executable(symod_context_live_update main.cpp)
target_link_libraries(symod_context_live_update PRIVATE SyMod::symod ${CMAKE_DL_LIBS})
if(SYMOD_BUILD_TESTS)
  add_test(NAME "context evolution rollback and downgrade"
    COMMAND symod_context_live_update $<TARGET_FILE:symod_context_v1>
      $<TARGET_FILE:symod_context_v2> $<TARGET_FILE:symod_context_v3>)
  set_tests_properties("context evolution rollback and downgrade" PROPERTIES TIMEOUT 20)
endif()
