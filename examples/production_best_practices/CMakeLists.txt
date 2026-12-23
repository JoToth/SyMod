add_library(symod_best_practices_v1_plugin MODULE plugins/stateful_v1_plugin.cpp)
target_link_libraries(symod_best_practices_v1_plugin PRIVATE SyMod::symod)
set_target_properties(symod_best_practices_v1_plugin PROPERTIES PREFIX "")

add_library(symod_best_practices_v2_plugin MODULE plugins/stateful_v2_plugin.cpp)
target_link_libraries(symod_best_practices_v2_plugin PRIVATE SyMod::symod)
set_target_properties(symod_best_practices_v2_plugin PROPERTIES PREFIX "")

add_executable(symod_production_best_practices main.cpp)
target_link_libraries(symod_production_best_practices PRIVATE SyMod::symod)
target_compile_options(symod_production_best_practices PRIVATE -Wall -Wextra -Wpedantic)

if(SYMOD_BUILD_TESTS)
  add_test(
    NAME "immersive production best practices example demonstrates safe quiescence reload and shutdown"
    COMMAND ${CMAKE_COMMAND}
      -DEXAMPLE=$<TARGET_FILE:symod_production_best_practices>
      -DPLUGIN_V1=$<TARGET_FILE:symod_best_practices_v1_plugin>
      -DPLUGIN_V2=$<TARGET_FILE:symod_best_practices_v2_plugin>
      -P ${CMAKE_CURRENT_SOURCE_DIR}/verify_output.cmake)
endif()
