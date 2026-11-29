#include <catch2/catch_test_macros.hpp>

#include <textlib/textlib.hpp>

// Placeholder: proves the build, Catch2 and the public header all work.
// Replace with real buffer/planner tests when the core is implemented.
TEST_CASE("public header compiles and exposes basic types", "[placeholder]") {
  textlib::Edit e{0, 0, U""};
  REQUIRE(e.length == 0);
  REQUIRE(textlib::Status{}.ok());
}
