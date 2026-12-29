cmake_minimum_required(VERSION 3.20)
project(kern VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(KERN_BUILD_TESTS "Build unit tests" ON)
option(KERN_WERROR "Treat compiler warnings as errors" OFF)
set(KERN_SANITIZE "" CACHE STRING
    "Comma-separated sanitizers to enable, e.g. address,undefined or thread")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

# Applied to every target (library and tests) so instrumentation is consistent.
if(KERN_SANITIZE)
  message(STATUS "kern: enabling sanitizers: ${KERN_SANITIZE}")
  add_compile_options(-fsanitize=${KERN_SANITIZE} -fno-omit-frame-pointer -fno-sanitize-recover=all)
  add_link_options(-fsanitize=${KERN_SANITIZE})
endif()

# Library ------------------------------------------------------------------
add_library(kern
  src/distance.cpp
  src/vector_index.cpp
  src/snapshot.cpp
  src/wal.cpp
  src/logged_vector_index.cpp
  src/checkpoint.cpp
)
add_library(kern::kern ALIAS kern)

target_include_directories(kern PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_compile_options(kern PRIVATE
  $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic -Wconversion -Wshadow>
  $<$<AND:$<BOOL:${KERN_WERROR}>,$<CXX_COMPILER_ID:GNU,Clang,AppleClang>>:-Werror>
)

# Tests --------------------------------------------------------------------
if(KERN_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
