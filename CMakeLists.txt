cmake_minimum_required(VERSION 3.25)
project(textlib VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(TEXTLIB_BUILD_TESTS "Build unit tests" ON)
option(TEXTLIB_BUILD_EXAMPLES "Build examples" ON)

# Shared warning/encoding flags, applied per target via textlib_set_options().
function(textlib_set_options target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endfunction()

# Static library. Public headers must never include <windows.h>.
add_library(textlib STATIC src/textlib.cpp)
add_library(textlib::textlib ALIAS textlib)
target_include_directories(textlib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(textlib PUBLIC cxx_std_20)
textlib_set_options(textlib)

if(TEXTLIB_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(TEXTLIB_BUILD_EXAMPLES AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/examples/CMakeLists.txt")
  add_subdirectory(examples)
endif()
