#include <catch2/catch_test_macros.hpp>

#include <array>

#include "test_support.hpp"

using namespace testsupport;
using textlib::ResetReason;
using textlib::core::Outcome;

TEST_CASE("buffer: append", "[buffer][append]") {
  TextBuffer b(16);

  SECTION("starts empty at version 0") {
    REQUIRE(b.empty());
    REQUIRE(b.size() == 0);
    REQUIRE(b.max_size() == 16);
    REQUIRE(b.raw_storage().size() == 16);
    REQUIRE_FALSE(b.paused());
  }

  SECTION("appends accumulate in order") {
    REQUIRE(b.append(U"ab") == Outcome::Applied);
    REQUIRE(b.append(U"cd") == Outcome::Applied);
    REQUIRE(is(b, U"abcd"));
    REQUIRE(b.size() == 4);
  }

  SECTION("empty append is a no-op and keeps the version") {
    b.append(U"a");
    const auto v = b.version();
    REQUIRE(b.append(U"") == Outcome::Unchanged);
    REQUIRE(b.version() == v);
    REQUIRE(is(b, U"a"));
  }

  SECTION("each real append bumps the version") {
    const auto v0 = b.version();
    b.append(U"a");
    const auto v1 = b.version();
    b.append(U"b");
    REQUIRE(v1 > v0);
    REQUIRE(b.version() > v1);
  }

  SECTION("non-BMP characters count as one code point") {
    std::u32string s = U"a";
    s += kGrin;
    s += kMathA;
    s += kMaxCp;
    b.append(s);
    REQUIRE(b.size() == 4);
    REQUIRE(is(b, s));
  }

  SECTION("emoji sequences count every code point") {
    struct Row {
      const char* name;
      const std::u32string* seq;
      std::size_t cps;
    };
    const std::array<Row, 4> rows{{{"zwj family", &kFamily, 5},
                                   {"flag", &kFlag, 2},
                                   {"skin tone", &kThumbsTone, 2},
                                   {"keycap", &kKeycap, 3}}};
    for (const auto& r : rows) {
      DYNAMIC_SECTION(r.name) {
        b.append(*r.seq);
        REQUIRE(b.size() == r.cps);
        REQUIRE(is(b, *r.seq));
      }
    }
  }
}

TEST_CASE("buffer: backspace", "[buffer][backspace]") {
  TextBuffer b(16);

  SECTION("on an empty buffer is Unchanged and keeps the version") {
    const auto v = b.version();
    REQUIRE(b.backspace() == Outcome::Unchanged);
    REQUIRE(b.empty());
    REQUIRE(b.version() == v);
  }

  SECTION("removes exactly the last code point and bumps the version") {
    b.append(U"abc");
    const auto v = b.version();
    REQUIRE(b.backspace() == Outcome::Applied);
    REQUIRE(is(b, U"ab"));
    REQUIRE(b.version() > v);
  }

  SECTION("one backspace removes a whole non-BMP character") {
    std::u32string s = U"a";
    s += kGrin;
    b.append(s);
    b.backspace();
    REQUIRE(is(b, U"a"));
  }

  SECTION("is code-point granular inside an emoji sequence (documented limitation)") {
    b.append(kFamily);
    b.backspace();
    REQUIRE(b.size() == 4);  // a real app may drop the whole cluster instead
  }

  SECTION("zeroes the vacated slot") {
    b.append(U"abc");
    b.backspace();
    REQUIRE(vacated_zeroed(b));
  }
}

TEST_CASE("buffer: overflow past max_len", "[buffer][overflow]") {
  TextBuffer b(4);

  SECTION("exactly max_len fits") {
    REQUIRE(b.append(U"abcd") == Outcome::Applied);
    REQUIRE(b.size() == 4);
  }

  SECTION("one past max_len clears, zeroes and bumps the version") {
    b.append(U"abc");
    const auto v = b.version();
    REQUIRE(b.append(U"de") == Outcome::Overflow);
    REQUIRE(b.empty());
    REQUIRE(b.version() > v);
    REQUIRE(vacated_zeroed(b));
  }

  SECTION("a single append larger than max_len also overflows") {
    REQUIRE(b.append(U"abcde") == Outcome::Overflow);
    REQUIRE(b.empty());
    REQUIRE(vacated_zeroed(b));
  }

  SECTION("max_len is measured in code points, not UTF-16 units") {
    TextBuffer small(3);
    std::u32string s = U"a";
    s += kGrin;
    s += kGrin;  // 3 cp, 5 UTF-16 units
    REQUIRE(small.append(s) == Outcome::Applied);
    REQUIRE(small.append(U"x") == Outcome::Overflow);
  }

  SECTION("stays usable after an overflow") {
    b.append(U"abcde");
    REQUIRE(b.append(U"x") == Outcome::Applied);
    REQUIRE(is(b, U"x"));
  }
}

TEST_CASE("buffer: reset", "[buffer][reset]") {
  TextBuffer b(16);

  SECTION("every reason clears, zeroes and bumps the version") {
    const std::array<ResetReason, 10> reasons{
        ResetReason::Manual,      ResetReason::MouseClick, ResetReason::FocusChange,
        ResetReason::Navigation,  ResetReason::Shortcut,   ResetReason::PasswordField,
        ResetReason::Ime,         ResetReason::Overflow,   ResetReason::SessionLock,
        ResetReason::Interrupted};
    int i = 0;
    for (auto reason : reasons) {
      DYNAMIC_SECTION("reason index " << i++) {
        std::u32string s = U"abc";
        s += kGrin;
        b.append(s);
        const auto v = b.version();
        b.reset(reason);
        REQUIRE(b.empty());
        REQUIRE(b.version() > v);
        REQUIRE(all_zero(b.raw_storage()));
      }
    }
  }

  SECTION("reset on an empty buffer still bumps the version") {
    const auto v = b.version();
    b.reset(ResetReason::MouseClick);
    REQUIRE(b.version() > v);
  }

  SECTION("buffer is usable again after a non-password reset") {
    b.append(U"abc");
    b.reset(ResetReason::Navigation);
    REQUIRE(b.append(U"x") == Outcome::Applied);
    REQUIRE(is(b, U"x"));
  }
}

TEST_CASE("buffer: pause rules", "[buffer][pause]") {
  TextBuffer b(16);

  SECTION("password field clears and pauses") {
    b.append(U"abc");
    b.reset(ResetReason::PasswordField);
    REQUIRE(b.paused());
    REQUIRE(b.empty());
    REQUIRE(all_zero(b.raw_storage()));
  }

  SECTION("paused buffer ignores and does not store input or bump the version") {
    b.reset(ResetReason::PasswordField);
    const auto v = b.version();
    REQUIRE(b.append(U"secret") == Outcome::Paused);
    REQUIRE(b.backspace() == Outcome::Paused);
    REQUIRE(b.empty());
    REQUIRE(all_zero(b.raw_storage()));
    REQUIRE(b.version() == v);
  }

  SECTION("mouse click does not lift a password pause") {
    b.reset(ResetReason::PasswordField);
    b.reset(ResetReason::MouseClick);
    REQUIRE(b.paused());
  }

  SECTION("focus change lifts a password pause") {
    b.reset(ResetReason::PasswordField);
    b.reset(ResetReason::FocusChange);
    REQUIRE_FALSE(b.paused());
    REQUIRE(b.append(U"a") == Outcome::Applied);
  }

  SECTION("resume() does not lift a password pause") {
    b.reset(ResetReason::PasswordField);
    b.resume();
    REQUIRE(b.paused());
  }

  SECTION("manual pause clears the buffer and ignores input until resume()") {
    b.append(U"abc");
    const auto v = b.version();
    b.pause();
    REQUIRE(b.paused());
    REQUIRE(b.empty());
    REQUIRE(b.version() > v);
    REQUIRE(b.append(U"x") == Outcome::Paused);
    b.resume();
    REQUIRE_FALSE(b.paused());
    REQUIRE(b.append(U"x") == Outcome::Applied);
  }

  SECTION("focus change does not lift a manual pause") {
    b.pause();
    b.reset(ResetReason::FocusChange);
    REQUIRE(b.paused());
  }
}
