#include <catch2/catch_test_macros.hpp>

#include "core/window_rules.hpp"

using namespace textlib::core;

namespace {
constexpr std::uint32_t kPassword = 0x20;
}

TEST_CASE("window rules: console class", "[window]") {
  REQUIRE(is_console_class(U"ConsoleWindowClass"));
  REQUIRE(is_console_class(U"consolewindowclass"));
  REQUIRE_FALSE(is_console_class(U"ConsoleWindowClassX"));
  REQUIRE_FALSE(is_console_class(U"Notepad"));
  REQUIRE_FALSE(is_console_class(U""));
}

TEST_CASE("window rules: password controls", "[window]") {
  SECTION("edit-style classes with the password style") {
    for (const char32_t* name :
         {U"Edit", U"EDIT", U"RichEdit", U"RichEdit20W", U"RICHEDIT50W", U"TEdit",
          U"WindowsForms10.EDIT.app.0.141b42a_r8_ad1",
          U"WindowsForms10.RichEdit20W.app.0.141b42a_r8_ad1"}) {
      REQUIRE(is_password_control(name, kPassword));
      REQUIRE(is_password_control(name, kPassword | 0x50010080));
      REQUIRE_FALSE(is_password_control(name, 0x50010080));
    }
  }
  SECTION("the style bit on other classes means something else") {
    for (const char32_t* name : {U"Button", U"Static", U"Notepad", U"Editor",
                                 U"WindowsForms10.BUTTON.app.0.1", U""})
      REQUIRE_FALSE(is_password_control(name, kPassword));
  }
}

TEST_CASE("window rules: Store app host", "[window]") {
  REQUIRE(is_store_host(U"ApplicationFrameHost.exe"));
  REQUIRE(is_store_host(U"applicationframehost.EXE"));
  REQUIRE(is_store_host(U"C:\\Windows\\System32\\ApplicationFrameHost.exe"));
  REQUIRE_FALSE(is_store_host(U"notepad.exe"));
  REQUIRE_FALSE(is_store_host(U"MyApplicationFrameHost.exe"));
  REQUIRE_FALSE(is_store_host(U""));
}
