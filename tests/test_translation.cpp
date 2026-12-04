#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

#include "core/translation.hpp"

using namespace textlib::core;
using Kind = Translation::Kind;

namespace {

constexpr std::size_t kShift = 0x10, kControl = 0x11, kAlt = 0x12, kCaps = 0x14,
                      kLShift = 0xA0, kRShift = 0xA1;

std::size_t set_entries(const KeyState& s) {
  return static_cast<std::size_t>(
      std::count_if(s.begin(), s.end(), [](std::uint8_t v) { return v != 0; }));
}

bool unsupported(const Translation& t) {
  return t.kind == Kind::Unsupported && t.text.empty();
}

bool text(const Translation& t, std::u32string_view expected) {
  return t.kind == Kind::Text && t.text == expected;
}

}  // namespace

TEST_CASE("translation: key state", "[translation]") {
  ModifierState m;
  REQUIRE(set_entries(build_key_state(m)) == 0);

  SECTION("left Shift") {
    m.left_shift = true;
    const auto s = build_key_state(m);
    REQUIRE(s[kShift] == 0x80);
    REQUIRE(s[kLShift] == 0x80);
    REQUIRE(s[kRShift] == 0);
  }
  SECTION("right Shift") {
    m.right_shift = true;
    const auto s = build_key_state(m);
    REQUIRE(s[kShift] == 0x80);
    REQUIRE(s[kRShift] == 0x80);
    REQUIRE(s[kLShift] == 0);
  }
  SECTION("Caps Lock is a toggle, not a held key") {
    m.caps_lock = true;
    const auto s = build_key_state(m);
    REQUIRE(s[kCaps] == 0x01);
    REQUIRE(set_entries(s) == 1);
  }
  SECTION("Caps Lock with Shift") {
    m.caps_lock = true;
    m.left_shift = true;
    const auto s = build_key_state(m);
    REQUIRE(s[kCaps] == 0x01);
    REQUIRE(s[kShift] == 0x80);
  }
  SECTION("Ctrl, Alt and Win are never passed on") {
    m.left_ctrl = m.right_alt = m.left_win = true;
    const auto s = build_key_state(m);
    REQUIRE(s[kControl] == 0);
    REQUIRE(s[kAlt] == 0);
    REQUIRE(set_entries(s) == 0);
  }
}

TEST_CASE("translation: English languages", "[translation]") {
  // US, UK, Australia, Canada, New Zealand, Ireland, South Africa, India.
  for (int id : {0x0409, 0x0809, 0x0C09, 0x1009, 0x1409, 0x1809, 0x1C09, 0x4009})
    REQUIRE(is_english_language(static_cast<std::uint16_t>(id)));
  // None, German, French, Spanish, Russian, Japanese, Chinese, Korean.
  for (int id : {0x0000, 0x0407, 0x040C, 0x0C0A, 0x0419, 0x0411, 0x0804, 0x0412})
    REQUIRE_FALSE(is_english_language(static_cast<std::uint16_t>(id)));
}

TEST_CASE("translation: printable ASCII is accepted", "[translation]") {
  for (char16_t c = 0x20; c <= 0x7E; ++c)
    REQUIRE(text(interpret_translation(1, std::u16string_view(&c, 1)),
                 std::u32string(1, static_cast<char32_t>(c))));
}

TEST_CASE("translation: other characters are rejected", "[translation]") {
  // Controls, DEL, accented letters, currency, curly quote, line separator,
  // a lone surrogate.
  for (char16_t c : {u'\0', u'\b', u'\t', u'\n', u'\r', u'\x1B', u'\x1F', u'\x7F',
                     u'\x85', u'\xA3', u'\xE9', u'\x20AC', u'\x2019', u'\x2028',
                     u'\xD800'})
    REQUIRE(unsupported(interpret_translation(1, std::u16string_view(&c, 1))));
  REQUIRE(unsupported(interpret_translation(2, u"\U0001F600")));
}

TEST_CASE("translation: result counts", "[translation]") {
  SECTION("several characters are accepted only if all are English") {
    REQUIRE(text(interpret_translation(3, u"abc"), U"abc"));
    REQUIRE(unsupported(interpret_translation(3, u"ab\xE9")));
  }
  SECTION("only `result` units are read") {
    REQUIRE(text(interpret_translation(1, u"a\xE9"), U"a"));
  }
  SECTION("nothing, or more than was given") {
    REQUIRE(unsupported(interpret_translation(0, u"a")));
    REQUIRE(unsupported(interpret_translation(2, u"a")));
  }
  SECTION("a dead key") {
    const auto t = interpret_translation(-1, u"'");
    REQUIRE(t.kind == Kind::DeadKey);
    REQUIRE(t.text.empty());
  }
}
