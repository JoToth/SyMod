cmake_minimum_required(VERSION 3.25)
project(SyModDownstreamConsumer LANGUAGES CXX)

set(SYMOD_REQUIRED_VERSION "" CACHE STRING "Optional SyMod package version requested by this consumer")
option(SYMOD_REQUIRE_EXACT_VERSION "Require an exact SyMod package version" OFF)

if(SYMOD_REQUIRED_VERSION)
  if(SYMOD_REQUIRE_EXACT_VERSION)
    find_package(SyMod ${SYMOD_REQUIRED_VERSION} EXACT CONFIG REQUIRED OPTIONAL_COMPONENTS openssl_trust_backend)
  else()
    find_package(SyMod ${SYMOD_REQUIRED_VERSION} CONFIG REQUIRED OPTIONAL_COMPONENTS openssl_trust_backend)
  endif()
else()
  find_package(SyMod CONFIG REQUIRED OPTIONAL_COMPONENTS openssl_trust_backend)
endif()

add_executable(symod_downstream_consumer main.cpp)
target_link_libraries(symod_downstream_consumer PRIVATE SyMod::symod)

if(TARGET SyMod::openssl_trust_backend)
  add_executable(symod_downstream_trust_consumer trust_backend.cpp)
  target_link_libraries(symod_downstream_trust_consumer PRIVATE SyMod::openssl_trust_backend)
endif()
