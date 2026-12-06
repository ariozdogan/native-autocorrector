include(FetchContent)

# Catch2 v3, pinned. Requires network on first configure.
FetchContent_Declare(
  Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG        v3.7.1
  GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(Catch2)

add_executable(textlib_tests
  test_placeholder.cpp
  test_capture_gate.cpp
  test_denylist.cpp
  test_edit_planner.cpp
  test_editor.cpp
  test_key_sequence.cpp
  test_key_hold.cpp
  test_denylist_store.cpp
  test_engine.cpp
  test_event_processor.cpp
  test_field_check.cpp
  test_input_queue.cpp
  test_keys.cpp
  test_lock_state.cpp
  test_session.cpp
  test_window_rules.cpp
  test_text_buffer.cpp
  test_translation.cpp
  test_utf.cpp)
target_compile_definitions(textlib_tests PRIVATE
  TEXTLIB_DEFAULT_DENYLIST_PATH="${PROJECT_SOURCE_DIR}/config/denylist.ini")
target_link_libraries(textlib_tests PRIVATE textlib::textlib Catch2::Catch2WithMain)
# Core tests include internal headers such as "core/text_buffer.hpp".
target_include_directories(textlib_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
textlib_set_options(textlib_tests)

include(Catch)
catch_discover_tests(textlib_tests)
