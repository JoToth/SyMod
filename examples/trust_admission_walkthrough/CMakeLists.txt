if(NOT TARGET SyMod::openssl_trust_backend)
  message(STATUS "Skipping trust_admission_walkthrough: OpenSSL trust backend is disabled")
  return()
endif()

add_executable(symod_trust_admission_walkthrough main.cpp)
target_link_libraries(symod_trust_admission_walkthrough PRIVATE SyMod::openssl_trust_backend)
target_compile_options(symod_trust_admission_walkthrough PRIVATE -Wall -Wextra -Wpedantic)
