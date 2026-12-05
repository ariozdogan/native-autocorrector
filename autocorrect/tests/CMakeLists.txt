# Catch2 is fetched by the library's tests.
include(FetchContent)
FetchContent_GetProperties(Catch2)
list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")

add_executable(autocorrect_tests
  test_controller.cpp
  test_corrector.cpp
  test_settings.cpp
  test_typo_list.cpp)
target_link_libraries(autocorrect_tests PRIVATE autocorrect_logic Catch2::Catch2WithMain)
textlib_set_options(autocorrect_tests)

include(Catch)
catch_discover_tests(autocorrect_tests)
