#include <catch2/catch_test_macros.hpp>

#include <string>

#include "test_support.hpp"

using namespace testsupport;
using textlib::ErrorCode;

TEST_CASE("buffer: a new buffer is empty at version 0", "[buffer]") {
  const TextBuffer b(16);
  REQUIRE(b.empty());
  REQUIRE(b.size() == 0);
  REQUIRE(b.version() == 0);
  REQUIRE(b.max_size() == 16);
}

TEST_CASE("buffer: append", "[buffer][append]") {
  TextBuffer b(16);

  SECTION("stores the text and bumps the version") {
    REQUIRE(b.append(U"ab").ok());
    REQUIRE(is(b, U"ab"));
    REQUIRE(b.size() == 2);
    REQUIRE(b.version() > 0);
  }

  SECTION("successive appends accumulate and each bumps the version") {
    b.append(U"ab");
    const auto v = b.version();
    b.append(U"cd");
    REQUIRE(is(b, U"abcd"));
    REQUIRE(b.version() > v);
  }

  SECTION("an empty append succeeds and changes nothing") {
    b.append(U"a");
    const auto v = b.version();
    REQUIRE(b.append(U"").ok());
    REQUIRE(is(b, U"a"));
    REQUIRE(b.version() == v);
  }

  SECTION("a code point outside the BMP counts as one") {
    REQUIRE(b.append(std::u32string(1, kGrin)).ok());
    REQUIRE(b.size() == 1);
  }
}

TEST_CASE("buffer: backspace", "[buffer][backspace]") {
  TextBuffer b(16);

  SECTION("removes one code point and bumps the version") {
    b.append(U"abc");
    const auto v = b.version();
    REQUIRE(b.backspace().ok());
    REQUIRE(is(b, U"ab"));
    REQUIRE(b.version() > v);
  }

  SECTION("removes a whole non-BMP character") {
    b.append(U"a" + std::u32string(1, kGrin));
    b.backspace();
    REQUIRE(is(b, U"a"));
  }

  SECTION("removes only the last code point of a ZWJ sequence") {
    b.append(kFamily);
    b.backspace();
    REQUIRE(b.size() == kFamily.size() - 1);  // apps may differ (limitation)
  }

  SECTION("on empty returns BufferEmpty and leaves the version unchanged") {
    REQUIRE(b.backspace().code == ErrorCode::BufferEmpty);
    REQUIRE(b.version() == 0);
    REQUIRE(b.empty());
  }

  SECTION("succeeds until empty, then fails without bumping the version") {
    b.append(U"ab");
    REQUIRE(b.backspace().ok());
    REQUIRE(b.backspace().ok());
    const auto v = b.version();
    REQUIRE(b.backspace().code == ErrorCode::BufferEmpty);
    REQUIRE(b.version() == v);
  }
}

TEST_CASE("buffer: clear", "[buffer][clear]") {
  TextBuffer b(16);

  SECTION("empties the buffer and bumps the version") {
    b.append(U"abc");
    const auto v = b.version();
    REQUIRE(b.clear().ok());
    REQUIRE(b.empty());
    REQUIRE(b.version() > v);
  }

  SECTION("bumps the version even when already empty") {
    b.clear();
    REQUIRE(b.version() > 0);
  }

  SECTION("the buffer accepts text again afterwards") {
    b.append(U"abc");
    b.clear();
    REQUIRE(b.append(U"x").ok());
    REQUIRE(is(b, U"x"));
  }
}

TEST_CASE("buffer: invalidate and stale edits", "[buffer][version]") {
  TextBuffer b(16);

  SECTION("invalidate bumps the version and keeps the contents") {
    b.append(U"abc");
    const auto v = b.version();
    b.invalidate();
    REQUIRE(b.version() > v);
    REQUIRE(is(b, U"abc"));
  }

  SECTION("invalidate bumps the version of an empty buffer") {
    b.invalidate();
    REQUIRE(b.version() > 0);
    REQUIRE(b.empty());
  }

  SECTION("an edit planned against the current version is accepted") {
    b.append(U"abc");
    REQUIRE(b.check_version(b.version()).ok());
  }

  SECTION("an edit is rejected as stale after invalidate") {
    b.append(U"abc");
    const auto planned = b.version();
    b.invalidate();
    REQUIRE(b.check_version(planned).code == ErrorCode::StaleEdit);
  }

  SECTION("a failed backspace followed by invalidate rejects a pending edit") {
    const auto planned = b.version();
    REQUIRE(b.backspace().code == ErrorCode::BufferEmpty);
    REQUIRE(b.check_version(planned).ok());
    b.invalidate();
    REQUIRE(b.check_version(planned).code == ErrorCode::StaleEdit);
  }
}

TEST_CASE("buffer: maximum size", "[buffer][overflow]") {
  TextBuffer b(4);

  SECTION("filling to exactly the maximum succeeds") {
    REQUIRE(b.append(U"abcd").ok());
    REQUIRE(b.size() == 4);
  }

  SECTION("one past the maximum drops the oldest and keeps the new text") {
    b.append(U"abcd");
    const auto v = b.version();
    REQUIRE(b.append(U"e").code == ErrorCode::Overflow);
    REQUIRE(b.view() == U"de");
    REQUIRE(b.version() > v);
    // Offsets have moved, so nothing planned earlier may apply.
    REQUIRE(b.check_unchanged_since(v).code == ErrorCode::StaleEdit);
    REQUIRE(vacated_zeroed(b));
    REQUIRE(b.append(U"f").ok());
    REQUIRE(b.view() == U"def");
  }

  SECTION("as much of the new text as fits is kept") {
    b.append(U"ab");
    REQUIRE(b.append(U"cde").code == ErrorCode::Overflow);
    REQUIRE(b.view() == U"cde");
  }

  SECTION("a single oversized append keeps its end") {
    REQUIRE(b.append(U"abcde").code == ErrorCode::Overflow);
    REQUIRE(b.view() == U"bcde");
  }

  SECTION("the limit counts code points, not UTF-16 units") {
    REQUIRE(b.append(std::u32string(4, kGrin)).ok());
    REQUIRE(b.size() == 4);
  }

  SECTION("with a maximum of 0 nothing is kept") {
    TextBuffer none(0);
    REQUIRE(none.append(U"").ok());
    REQUIRE(none.append(U"a").code == ErrorCode::Overflow);
    REQUIRE(none.empty());
  }
}

TEST_CASE("buffer: removed text is zeroed", "[buffer][privacy]") {
  TextBuffer b(8);
  b.append(U"abcd");
  REQUIRE(b.raw_storage().size() == 8);

  SECTION("by backspace") {
    b.backspace();
    REQUIRE(vacated_zeroed(b));
  }

  SECTION("by clear") {
    b.clear();
    REQUIRE(all_zero(b.raw_storage()));
  }

  SECTION("by overflow") {
    b.append(U"efghi");
    REQUIRE(b.view() == U"efghi");
    REQUIRE(vacated_zeroed(b));
  }
}

TEST_CASE("buffer: unchanged apart from appends", "[buffer]") {
  TextBuffer b(8);
  b.append(U"ab");
  const auto planned = b.version();
  b.append(U"c");
  b.append(U"d");

  SECTION("appends keep earlier versions usable") {
    REQUIRE(b.check_unchanged_since(planned).ok());
    REQUIRE(b.check_unchanged_since(b.version()).ok());
    REQUIRE(b.check_version(planned).code == ErrorCode::StaleEdit);
  }
  SECTION("any other change does not") {
    SECTION("backspace") { b.backspace(); }
    SECTION("replace") { b.replace_from(1, U"z"); }
    SECTION("clear") { b.clear(); }
    SECTION("invalidate") { b.invalidate(); }
    SECTION("overflow") { b.append(U"123456789"); }
    REQUIRE(b.check_unchanged_since(planned).code == ErrorCode::StaleEdit);
    b.append(U"x");
    REQUIRE(b.check_unchanged_since(planned).code == ErrorCode::StaleEdit);
  }
  SECTION("a version from the future is stale") {
    REQUIRE(b.check_unchanged_since(b.version() + 1).code == ErrorCode::StaleEdit);
  }
  SECTION("version 0 must match exactly") {
    REQUIRE(b.check_unchanged_since(0).code == ErrorCode::StaleEdit);
    REQUIRE(TextBuffer(4).check_unchanged_since(0).ok());
  }
}
