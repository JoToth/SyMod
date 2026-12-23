find_package(Threads REQUIRED)
add_executable(symod_concurrent_live_update main.cpp)
target_link_libraries(symod_concurrent_live_update PRIVATE SyMod::symod Threads::Threads)
if(SYMOD_BUILD_TESTS)
  add_test(NAME "concurrent service calls survive upgrade and rollback"
    COMMAND symod_concurrent_live_update $<TARGET_FILE:symod_live_demo_v1>
      $<TARGET_FILE:symod_live_demo_v2> $<TARGET_FILE:symod_live_demo_v3>)
  set_tests_properties("concurrent service calls survive upgrade and rollback" PROPERTIES TIMEOUT 40)
endif()
