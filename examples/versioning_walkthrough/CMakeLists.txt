add_library(symod_versioning_v23_plugin MODULE plugins/versioned_v23_plugin.cpp)
target_link_libraries(symod_versioning_v23_plugin PRIVATE SyMod::symod)
set_target_properties(symod_versioning_v23_plugin PROPERTIES PREFIX "")

add_library(symod_versioning_v24_plugin MODULE plugins/versioned_v24_plugin.cpp)
target_link_libraries(symod_versioning_v24_plugin PRIVATE SyMod::symod)
set_target_properties(symod_versioning_v24_plugin PROPERTIES PREFIX "")

add_library(symod_versioning_v25_plugin MODULE plugins/versioned_v25_plugin.cpp)
target_link_libraries(symod_versioning_v25_plugin PRIVATE SyMod::symod)
set_target_properties(symod_versioning_v25_plugin PROPERTIES PREFIX "")

add_executable(symod_versioning_walkthrough main.cpp)
target_link_libraries(symod_versioning_walkthrough PRIVATE SyMod::symod)
target_compile_options(symod_versioning_walkthrough PRIVATE -Wall -Wextra -Wpedantic)

if(SYMOD_BUILD_TESTS)
  add_test(
    NAME "immersive versioning example demonstrates directed upgrades multi-hop downgrade and rejection"
    COMMAND ${CMAKE_COMMAND}
      -DEXAMPLE=$<TARGET_FILE:symod_versioning_walkthrough>
      -DPLUGIN_V23=$<TARGET_FILE:symod_versioning_v23_plugin>
      -DPLUGIN_V24=$<TARGET_FILE:symod_versioning_v24_plugin>
      -DPLUGIN_V25=$<TARGET_FILE:symod_versioning_v25_plugin>
      -P ${CMAKE_CURRENT_SOURCE_DIR}/verify_output.cmake)
endif()
