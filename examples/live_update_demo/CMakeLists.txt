find_package(Threads REQUIRED)
foreach(version RANGE 1 3)
  add_library(symod_live_demo_v${version} MODULE service.cpp)
  target_link_libraries(symod_live_demo_v${version} PRIVATE SyMod::symod)
  target_compile_definitions(symod_live_demo_v${version} PRIVATE DEMO_VERSION=${version})
  target_compile_features(symod_live_demo_v${version} PRIVATE cxx_std_20)
  set_target_properties(symod_live_demo_v${version} PROPERTIES PREFIX "")
endforeach()
add_executable(symod_live_update_demo main.cpp)
target_link_libraries(symod_live_update_demo PRIVATE SyMod::symod Threads::Threads ${CMAKE_DL_LIBS})
if(SYMOD_BUILD_TESTS)
  add_test(NAME "live update demo serves requests across upgrade and rollback"
    COMMAND ${CMAKE_COMMAND}
      -DEXAMPLE=$<TARGET_FILE:symod_live_update_demo>
      -DV1=$<TARGET_FILE:symod_live_demo_v1>
      -DV2=$<TARGET_FILE:symod_live_demo_v2>
      -DV3=$<TARGET_FILE:symod_live_demo_v3>
      -P ${CMAKE_CURRENT_SOURCE_DIR}/verify.cmake)
  set_tests_properties("live update demo serves requests across upgrade and rollback" PROPERTIES TIMEOUT 40)
endif()
