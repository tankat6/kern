# Prefer an installed GoogleTest (e.g. `apt install libgtest-dev`), otherwise
# fetch a pinned release. Set KERN_FETCH_GTEST=ON to always fetch.
option(KERN_FETCH_GTEST "Always download GoogleTest instead of using an installed copy" OFF)

if(NOT KERN_FETCH_GTEST)
  find_package(GTest 1.12 CONFIG QUIET)
endif()

if(GTest_FOUND)
  message(STATUS "kern: using installed GoogleTest ${GTest_VERSION}")
else()
  message(STATUS "kern: fetching GoogleTest v1.15.2")
  include(FetchContent)
  FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.15.2
    GIT_SHALLOW    TRUE
  )
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
endif()

add_executable(kern_tests
  distance_test.cpp
  vector_index_test.cpp
  snapshot_test.cpp
  wal_test.cpp
  logged_vector_index_test.cpp
  checkpoint_test.cpp
)
target_link_libraries(kern_tests PRIVATE kern::kern GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(kern_tests)
