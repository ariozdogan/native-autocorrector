include(FetchContent)

# Catch2 v3, pinned. Requires network on first configure.
FetchContent_Declare(
  Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG        v3.7.1
  GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(Catch2)

add_executable(textlib_tests test_placeholder.cpp)
target_link_libraries(textlib_tests PRIVATE textlib::textlib Catch2::Catch2WithMain)
textlib_set_options(textlib_tests)

include(Catch)
catch_discover_tests(textlib_tests)
