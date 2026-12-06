cmake_minimum_required(VERSION 3.25)
project(textlib VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(TEXTLIB_BUILD_TESTS "Build unit tests" ON)
option(TEXTLIB_BUILD_EXAMPLES "Build examples" ON)
option(TEXTLIB_BUILD_AUTOCORRECT "Build the autocorrect program" ON)

# Shared warning/encoding flags, applied per target via textlib_set_options().
function(textlib_set_options target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endfunction()

# Embed config/denylist.ini so a build always carries the default denylist.
set(denylist_file "${CMAKE_CURRENT_SOURCE_DIR}/config/denylist.ini")
set(generated_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${denylist_file}")
file(READ "${denylist_file}" denylist_hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "'\\\\x\\1'," denylist_bytes "${denylist_hex}")
file(CONFIGURE OUTPUT "${generated_dir}/default_denylist.inc"
     CONTENT "@denylist_bytes@\n" @ONLY)

# Static library. Public headers must never include <windows.h>.
add_library(textlib STATIC
  src/textlib.cpp
  src/core/capture_gate.cpp
  src/core/denylist.cpp
  src/core/denylist_store.cpp
  src/core/edit_planner.cpp
  src/core/editor.cpp
  src/core/engine.cpp
  src/core/event_processor.cpp
  src/core/hook_watchdog.cpp
  src/core/injection_tag.cpp
  src/core/input_event.cpp
  src/core/key_classifier.cpp
  src/core/key_hold.cpp
  src/core/key_sequence.cpp
  src/core/lock_state.cpp
  src/core/modifiers.cpp
  src/core/text_buffer.cpp
  src/core/translation.cpp
  src/core/utf.cpp
  src/core/window_rules.cpp
  src/win32/hook_thread.cpp
  src/win32/injector.cpp
  src/win32/key_translator.cpp
  src/win32/session.cpp
  src/win32/uia_probe.cpp
  src/win32/win32_system.cpp)
target_include_directories(textlib PRIVATE "${generated_dir}" "${CMAKE_CURRENT_SOURCE_DIR}/src")
# Win32 settings stay private to the library; consumers never see windows.h.
target_compile_definitions(textlib PRIVATE
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
target_link_libraries(textlib PRIVATE user32 wtsapi32 ole32 oleaut32 uuid)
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

if(TEXTLIB_BUILD_AUTOCORRECT)
  add_subdirectory(autocorrect)
endif()
