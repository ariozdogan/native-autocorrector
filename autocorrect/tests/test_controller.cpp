#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "app/controller.hpp"

using namespace autocorrect;
using textlib::Edit;
using textlib::ErrorCode;
using textlib::ResetReason;

namespace {

// Behaves like the library's buffer, with synthetic text.
struct FakeTyping : Typing {
  std::u32string text;
  std::uint64_t version = 1;
  ErrorCode result = ErrorCode::Ok;
  std::u32string slips_in;  // typed just before our edit
  std::vector<Edit> edits;

  textlib::Status apply(const Edit& edit) override {
    edits.push_back(edit);
    if (result != ErrorCode::Ok) return {result};
    text += slips_in;
    version += slips_in.size();
    slips_in.clear();
    text.replace(edit.start, edit.length, edit.replacement);
    ++version;
    return {};
  }
  textlib::Snapshot snapshot() const override { return {text, version}; }
};

struct Rig {
  TypoList list;
  FakeTyping typing;
  Controller controller{list, typing};

  // The text starts with a space: a word at the very start is never corrected.
  Rig() {
    list.load("teh -> the\nalot -> a lot\n");
    typing.text = U" ";
  }

  void type(std::u32string_view s) {
    for (char32_t c : s) {
      typing.text += c;
      ++typing.version;
      const std::u32string copy = typing.text;
      controller.on_text(std::u32string_view(&c, 1), copy, typing.version);
    }
  }
  void backspace() {
    if (!typing.text.empty()) typing.text.pop_back();
    ++typing.version;
    const std::u32string copy = typing.text;
    controller.on_text({}, copy, typing.version);
  }
  void reset(std::u32string_view left = U" ") {
    typing.text = left;
    controller.on_reset(ResetReason::MouseClick, ++typing.version);
  }
  bool shows(std::u32string_view expected) const {  // after the leading space
    return typing.text == U" " + std::u32string(expected);
  }
};

}  // namespace

TEST_CASE("controller: corrects a finished word", "[controller]") {
  Rig r;
  r.type(U"in teh");
  REQUIRE(r.typing.edits.empty());
  r.type(U" ");
  REQUIRE(r.shows(U"in the "));
  REQUIRE(r.typing.edits.size() == 1);
  REQUIRE(r.typing.edits[0].start == 4);
  REQUIRE(r.typing.edits[0].length == 3);
  REQUIRE(r.controller.counts().corrected == 1);
  r.type(U"Alot, ");
  REQUIRE(r.shows(U"in the A lot, "));
}

TEST_CASE("controller: nothing to do", "[controller]") {
  Rig r;
  SECTION("unlisted words") { r.type(U"hello there "); }
  SECTION("backspace back onto a typo and a space") {
    r.typing.text = U"teh x";
    r.backspace();
  }
  SECTION("a notice with no text") {
    r.controller.on_text({}, U"teh ", 100);
  }
  REQUIRE(r.typing.edits.empty());
}

TEST_CASE("controller: the first word after a reset is left alone", "[controller]") {
  Rig r;
  r.reset(U"");
  r.type(U"teh ");
  REQUIRE(r.typing.edits.empty());
  r.type(U"teh ");
  REQUIRE(r.typing.text == U"teh the ");
}

TEST_CASE("controller: refused edits are dropped", "[controller]") {
  Rig r;
  for (auto code : {ErrorCode::StaleEdit, ErrorCode::KeysHeld, ErrorCode::Interrupted,
                    ErrorCode::Paused}) {
    r.reset();
    r.typing.result = code;
    r.type(U"teh ");
    r.backspace();  // nothing to undo
  }
  REQUIRE(r.typing.edits.size() == 4);
  REQUIRE(r.controller.counts().failed == 4);
  REQUIRE(r.controller.counts().corrected == 0);
}

TEST_CASE("controller: notices older than our edit are ignored", "[controller]") {
  Rig r;
  r.type(U"teh ");
  const auto edits = r.typing.edits.size();
  // Delivered late: describes the buffer before the correction.
  r.controller.on_text(U" ", U"teh ", r.typing.version - 1);
  r.controller.on_reset(ResetReason::Navigation, r.typing.version - 1);
  REQUIRE(r.typing.edits.size() == edits);
  r.backspace();  // undo is still available
  REQUIRE(r.shows(U"teh"));
}

TEST_CASE("controller: undo", "[controller][undo]") {
  Rig r;

  SECTION("Backspace restores what was typed") {
    r.type(U"in Teh ");
    r.backspace();
    REQUIRE(r.shows(U"in Teh"));
    REQUIRE(r.controller.counts().undone == 1);
  }
  SECTION("punctuation is kept") {
    r.type(U"alot, ");
    r.backspace();
    REQUIRE(r.shows(U"alot,"));
  }
  SECTION("the restored word is not corrected again") {
    r.type(U"teh ");
    r.backspace();
    r.type(U" next teh Teh ");
    REQUIRE(r.shows(U"teh next teh Teh "));
    r.type(U"alot ");  // other words still are
    REQUIRE(r.shows(U"teh next teh Teh a lot "));
  }
  SECTION("a second Backspace just deletes") {
    r.type(U"teh ");
    r.backspace();
    r.backspace();
    REQUIRE(r.shows(U"te"));
    REQUIRE(r.controller.counts().undone == 1);
  }
  SECTION("not after more typing") {
    r.type(U"teh x");
    r.backspace();
    REQUIRE(r.shows(U"the "));
    r.backspace();
    REQUIRE(r.shows(U"the"));
    REQUIRE(r.controller.counts().undone == 0);
  }
  SECTION("not after a reset") {
    r.type(U"teh ");
    r.reset();
    r.typing.text = U" the ";
    r.backspace();
    REQUIRE(r.shows(U"the"));
  }
  SECTION("not if typing slipped in ahead of the correction") {
    r.typing.slips_in = U"x";
    r.type(U"teh ");
    REQUIRE(r.shows(U"the x"));
    r.backspace();
    REQUIRE(r.shows(U"the "));
    REQUIRE(r.controller.counts().undone == 0);
  }
}

TEST_CASE("controller: ignoring the last undone word", "[controller][undo]") {
  Rig r;
  REQUIRE_FALSE(r.controller.ignore_last_undone());
  r.type(U"Teh ");
  REQUIRE_FALSE(r.controller.ignore_last_undone());  // corrected, not undone
  r.backspace();
  r.reset();
  REQUIRE(r.controller.ignore_last_undone() == std::u32string(U"teh"));
  REQUIRE_FALSE(r.controller.ignore_last_undone());
  r.type(U"teh ");
  REQUIRE(r.shows(U"teh "));
}

namespace {

Dictionary words() {
  Dictionary d;
  d.load_frequencies("house 5000\nword 4000\n");
  d.load_words("house\nword\n", true);
  return d;
}

struct GuessRig : Rig {
  Dictionary dictionary = words();
  NoisyChannel channel{dictionary};
  Controller guesser{list, typing, &channel};

  void type(std::u32string_view s) {
    for (char32_t c : s) {
      typing.text += c;
      ++typing.version;
      const std::u32string copy = typing.text;
      guesser.on_text(std::u32string_view(&c, 1), copy, typing.version);
    }
  }
  void backspace() {
    typing.text.pop_back();
    ++typing.version;
    const std::u32string copy = typing.text;
    guesser.on_text({}, copy, typing.version);
  }
};

}  // namespace

TEST_CASE("controller: guessing", "[controller][guess]") {
  GuessRig r;
  REQUIRE(r.guesser.guessing());
  REQUIRE_FALSE(r.controller.guessing());  // no dictionary

  SECTION("fixes an unlisted typo") {
    r.type(U"huose teh ");
    REQUIRE(r.shows(U"house the "));
  }
  SECTION("can be switched off, leaving the typo list") {
    r.guesser.set_guessing(false);
    r.type(U"huose teh ");
    REQUIRE(r.shows(U"huose the "));
    r.guesser.set_guessing(true);
    r.type(U"wrod ");
    REQUIRE(r.shows(U"huose the word "));
  }
  SECTION("an undone guess is not made again") {
    r.type(U"huose ");
    r.backspace();
    r.type(U" huose wrod ");
    REQUIRE(r.shows(U"huose huose word "));
    REQUIRE(r.guesser.ignore_last_undone() == std::u32string(U"huose"));
  }
}

TEST_CASE("controller: switching guessing on needs a dictionary", "[controller][guess]") {
  Rig r;
  r.controller.set_guessing(true);
  REQUIRE_FALSE(r.controller.guessing());
}
