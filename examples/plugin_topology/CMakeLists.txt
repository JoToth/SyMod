foreach(role RANGE 1 3)
  add_library(symod_topology_plugin_${role} MODULE plugin.cpp)
  target_link_libraries(symod_topology_plugin_${role} PRIVATE SyMod::symod)
  target_compile_definitions(symod_topology_plugin_${role} PRIVATE DEMO_ROLE=${role})
  set_target_properties(symod_topology_plugin_${role} PROPERTIES PREFIX "")
endforeach()
add_executable(symod_plugin_topology main.cpp)
target_link_libraries(symod_plugin_topology PRIVATE SyMod::symod)
if(SYMOD_BUILD_TESTS)
  add_test(NAME "plugin topology snapshots track dependencies and child ownership"
    COMMAND symod_plugin_topology $<TARGET_FILE:symod_topology_plugin_1>
      $<TARGET_FILE:symod_topology_plugin_2> $<TARGET_FILE:symod_topology_plugin_3>)
endif()
