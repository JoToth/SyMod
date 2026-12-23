cppdeps_add(
  NAME Catch2
  PROVIDES Catch2::Catch2 Catch2::Catch2WithMain
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  TAG v3.13.0
  BUILD CMAKE_ADD_SUBDIRECTORY
  CMAKE_OPTIONS
    CATCH_BUILD_TESTING=OFF
    CATCH_INSTALL_DOCS=OFF
    CATCH_INSTALL_EXTRAS=ON
  WHEN SYMOD_BUILD_TESTS AND NOT TARGET Catch2::Catch2WithMain
)

# Workers needs its launcher beside its installed shared library.
cppdeps_add(
    NAME Workers
    PROVIDES Workers::Workers
    GIT_REPOSITORY https://github.com/JoToth/workers.git
    TAG v1.0.0
    ISOLATED
    ARTIFACT lib/libWorkers.so
    INCLUDE_DIRS include
    CMAKE_OPTIONS
      CMAKE_INSTALL_LIBDIR=lib
      CMAKE_DISABLE_FIND_PACKAGE_SyError=ON
      WORKERS_ENABLE_PROCESS_RUNTIME=ON
      WORKERS_BUILD_TESTS=OFF
      WORKERS_BUILD_PROCESS_TESTS=OFF
      WORKERS_BUILD_EXAMPLES=OFF
      WORKERS_FETCH_CPPDEPS=ON
      WORKERS_CPPDEPS_TAG=v1.2.1
    WHEN SYMOD_ENABLE_WORKERS_ISOLATION AND NOT TARGET Workers::Workers
)
