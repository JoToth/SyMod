foreach(node RANGE 1 3)
  foreach(version RANGE 1 3)
    add_library(symod_tree_${node}_v${version} MODULE plugin.cpp)
    target_link_libraries(symod_tree_${node}_v${version} PRIVATE SyMod::symod)
    target_compile_definitions(symod_tree_${node}_v${version} PRIVATE NODE=${node} VERSION=${version})
    set_target_properties(symod_tree_${node}_v${version} PROPERTIES PREFIX "")
  endforeach()
endforeach()
foreach(fault IN ITEMS CONFLICT_DEP MISSING_DEP FAIL_IMPORT FAIL_RESTORE)
  add_library(symod_tree_${fault} MODULE plugin.cpp)
  target_link_libraries(symod_tree_${fault} PRIVATE SyMod::symod)
  target_compile_definitions(symod_tree_${fault} PRIVATE NODE=3 VERSION=2 ${fault})
  set_target_properties(symod_tree_${fault} PROPERTIES PREFIX "")
endforeach()
add_executable(symod_subtree_demo main.cpp)
target_link_libraries(symod_subtree_demo PRIVATE SyMod::symod ${CMAKE_DL_LIBS})
if(SYMOD_BUILD_TESTS)
  add_test(NAME "subtree state migration rolls back a failed grandchild"
    COMMAND symod_subtree_demo $<TARGET_FILE:symod_tree_1_v1> $<TARGET_FILE:symod_tree_2_v1>
      $<TARGET_FILE:symod_tree_3_v1> $<TARGET_FILE:symod_tree_1_v2> $<TARGET_FILE:symod_tree_2_v2>
      $<TARGET_FILE:symod_tree_3_v2> $<TARGET_FILE:symod_tree_1_v3> $<TARGET_FILE:symod_tree_2_v3>
      $<TARGET_FILE:symod_tree_3_v3> $<TARGET_FILE:symod_tree_CONFLICT_DEP>
      $<TARGET_FILE:symod_tree_MISSING_DEP> $<TARGET_FILE:symod_tree_FAIL_IMPORT>
      $<TARGET_FILE:symod_tree_FAIL_RESTORE>)
  set_tests_properties("subtree state migration rolls back a failed grandchild" PROPERTIES TIMEOUT 20)
endif()
