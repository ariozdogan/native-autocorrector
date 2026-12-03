#include <catch2/catch_test_macros.hpp>

#include <string>

#include <textlib/textlib.hpp>

#include "core/utf.hpp"

using namespace textlib;

TEST_CASE("utf: round trips", "[utf]") {
  // 1, 2, 3 and 4 byte UTF-8; the last two need surrogate pairs in UTF-16.
  const std::u32string u32 = U"aé€\U0001F600\U0010FFFF";
  const std::string u8 = "a\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80\xF4\x8F\xBF\xBF";
  const std::u16string u16 = u"aé€\U0001F600\U0010FFFF";

  REQUIRE((from_utf8(u8) == u32));
  REQUIRE((to_utf8(u32) == u8));
  REQUIRE((from_utf16(u16) == u32));
  REQUIRE((to_utf16(u32) == u16));
  REQUIRE(from_utf8("").empty());
}

TEST_CASE("utf: malformed input becomes U+FFFD", "[utf]") {
  SECTION("bad UTF-8") {
    REQUIRE((from_utf8("a\x80z") == U"a�z"));              // stray continuation
    REQUIRE((from_utf8("a\xE2\x82") == U"a�"));            // truncated
    REQUIRE((from_utf8("\xC0\xAF") == U"��"));        // overlong
    REQUIRE((from_utf8("\xED\xA0\x80") == U"���"));  // surrogate
    REQUIRE((from_utf8("\xFFz") == U"�z"));
  }

  SECTION("unpaired UTF-16 surrogates") {
    const std::u16string high{u'a', char16_t(0xD800), u'z'};
    const std::u16string low{char16_t(0xDC00)};
    REQUIRE((from_utf16(high) == U"a�z"));
    REQUIRE((from_utf16(low) == U"�"));
  }

  SECTION("invalid code points on the way out") {
    const std::u32string bad{char32_t(0xD800), char32_t(0x110000)};
    REQUIRE((to_utf8(bad) == "\xEF\xBF\xBD\xEF\xBF\xBD"));
    REQUIRE((to_utf16(bad) == u"��"));
  }

  SECTION("strict decoding reports failure but accepts a real U+FFFD") {
    std::u32string out;
    REQUIRE_FALSE(core::decode_utf8("\x80", out));
    REQUIRE(core::decode_utf8("\xEF\xBF\xBD", out));
    REQUIRE((out == U"�"));
  }
}
