add_library(symod_observability_healthy_example_plugin MODULE plugins/healthy_plugin.cpp)
target_link_libraries(symod_observability_healthy_example_plugin PRIVATE SyMod::symod)
set_target_properties(symod_observability_healthy_example_plugin PROPERTIES PREFIX "")

add_library(symod_observability_failing_start_example_plugin MODULE plugins/failing_start_plugin.cpp)
target_link_libraries(symod_observability_failing_start_example_plugin PRIVATE SyMod::symod)
set_target_properties(symod_observability_failing_start_example_plugin PROPERTIES PREFIX "")

add_executable(symod_observability_timeline main.cpp)
target_link_libraries(symod_observability_timeline PRIVATE SyMod::symod)
target_compile_options(symod_observability_timeline PRIVATE -Wall -Wextra -Wpedantic)

if(SYMOD_BUILD_TESTS)
  add_test(
    NAME "immersive observability timeline example demonstrates success failure and recovery"
    COMMAND ${CMAKE_COMMAND}
      -DEXAMPLE=$<TARGET_FILE:symod_observability_timeline>
      -DHEALTHY_PLUGIN=$<TARGET_FILE:symod_observability_healthy_example_plugin>
      -DFAILING_PLUGIN=$<TARGET_FILE:symod_observability_failing_start_example_plugin>
      -P ${CMAKE_CURRENT_SOURCE_DIR}/verify_output.cmake)
endif()
