#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

#include "core/injection_tag.hpp"
#include "core/key_sequence.hpp"

using namespace textlib::core;

namespace {

constexpr std::uint16_t kBack = 0x08;

EditPlan plan(std::size_t backspaces, std::u32string text) {
  EditPlan p;
  p.backspaces = backspaces;
  p.text = std::move(text);
  return p;
}

bool is(const KeyStroke& k, std::uint16_t vk, char16_t unit, bool down) {
  return k.vk == vk && k.unit == unit && k.down == down;
}

std::size_t marked(const KeySequence& s) {
  return static_cast<std::size_t>(std::count_if(
      s.strokes.begin(), s.strokes.end(), [](const KeyStroke& k) { return k.last; }));
}

}  // namespace

TEST_CASE("keys: backspaces then text, each pressed and released", "[keys]") {
  const auto s = build_keys(plan(2, U"ab"));
  REQUIRE(s.strokes.size() == 8);
  for (std::size_t i = 0; i < 4; ++i) REQUIRE(is(s.strokes[i], kBack, 0, i % 2 == 0));
  REQUIRE(is(s.strokes[4], 0, u'a', true));
  REQUIRE(is(s.strokes[5], 0, u'a', false));
  REQUIRE(is(s.strokes[6], 0, u'b', true));
  REQUIRE(is(s.strokes[7], 0, u'b', false));
  REQUIRE(marked(s) == 1);
  REQUIRE(s.strokes.back().last);
}

TEST_CASE("keys: a character outside the BMP is two units", "[keys]") {
  const auto s = build_keys(plan(0, U"\U0001F600"));
  REQUIRE(s.strokes.size() == 4);
  REQUIRE(is(s.strokes[0], 0, char16_t(0xD83D), true));
  REQUIRE(is(s.strokes[1], 0, char16_t(0xD83D), false));
  REQUIRE(is(s.strokes[2], 0, char16_t(0xDE00), true));
  REQUIRE(is(s.strokes[3], 0, char16_t(0xDE00), false));
}

TEST_CASE("keys: deletion only, and nothing", "[keys]") {
  const auto s = build_keys(plan(1, U""));
  REQUIRE(s.strokes.size() == 2);
  REQUIRE(s.strokes.back().last);
  REQUIRE(build_keys(plan(0, U"")).strokes.empty());
}

TEST_CASE("keys: wiping zeroes the strokes", "[keys][privacy]") {
  auto s = build_keys(plan(1, U"abc"));
  s.wipe();
  REQUIRE(s.strokes.size() == 8);
  REQUIRE(std::all_of(s.strokes.begin(), s.strokes.end(), [](const KeyStroke& k) {
    return k.vk == 0 && k.unit == 0;
  }));
}

TEST_CASE("tags: our own injected input", "[tags]") {
  for (std::uintptr_t random : {std::uintptr_t(0), std::uintptr_t(0xFFF),
                                std::uintptr_t(0x12345678)}) {
    const auto base = make_tag_base(random);
    REQUIRE(base != 0);
    REQUIRE((base & 0xFFF) == 0);
  }

  const auto base = make_tag_base(0xABCDE000);

  SECTION("body and replay events") {
    REQUIRE(make_tag(base, TagKind::Body) == base);
    for (auto kind : {TagKind::Body, TagKind::Replay}) {
      const auto t = read_tag(true, make_tag(base, kind), base);
      REQUIRE(t.ours);
      REQUIRE(t.kind == kind);
    }
  }
  SECTION("markers carry the edit number") {
    for (auto kind : {TagKind::EditStart, TagKind::EditEnd, TagKind::Release})
      for (int id : {0, 1, 255}) {
        const auto t =
            read_tag(true, make_tag(base, kind, static_cast<std::uint8_t>(id)), base);
        REQUIRE(t.ours);
        REQUIRE(t.kind == kind);
        REQUIRE(t.edit_id == id);
      }
  }
  SECTION("anything else is not ours") {
    REQUIRE_FALSE(read_tag(true, 0, base).ours);
    REQUIRE_FALSE(read_tag(true, base + 0x1000, base).ours);
    REQUIRE_FALSE(read_tag(true, base | 1, base).ours);      // numbered body
    REQUIRE_FALSE(read_tag(true, base | 0x900, base).ours);  // unknown kind
    REQUIRE_FALSE(read_tag(false, base, base).ours);         // not injected
  }
}
