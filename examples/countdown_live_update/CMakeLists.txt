foreach(version RANGE 1 4)
  add_library(symod_counter_v${version} MODULE service.cpp)
  target_link_libraries(symod_counter_v${version} PRIVATE SyMod::symod)
  target_compile_definitions(symod_counter_v${version} PRIVATE DEMO_VERSION=${version})
  set_target_properties(symod_counter_v${version} PROPERTIES PREFIX "")
endforeach()
find_package(Threads REQUIRED)
add_executable(symod_counter_live_update main.cpp)
target_link_libraries(symod_counter_live_update PRIVATE SyMod::symod Threads::Threads ${CMAKE_DL_LIBS})
if(SYMOD_BUILD_TESTS)
  foreach(seed IN ITEMS 1 42 100)
    add_test(NAME "counter live update countdown seed ${seed}"
      COMMAND ${CMAKE_COMMAND}
        -DEXAMPLE=$<TARGET_FILE:symod_counter_live_update>
        -DV1=$<TARGET_FILE:symod_counter_v1> -DV2=$<TARGET_FILE:symod_counter_v2>
        -DV3=$<TARGET_FILE:symod_counter_v3> -DV4=$<TARGET_FILE:symod_counter_v4>
        -DSEED=${seed} -P ${CMAKE_CURRENT_SOURCE_DIR}/verify.cmake)
    set_tests_properties("counter live update countdown seed ${seed}" PROPERTIES TIMEOUT 20)
  endforeach()
endif()
