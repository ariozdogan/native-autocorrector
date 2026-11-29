#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <vector>

#include "test_support.hpp"

using namespace testsupport;
using textlib::Edit;
using textlib::ErrorCode;
using textlib::ResetReason;
using textlib::core::EditPlan;
using textlib::core::Outcome;
using textlib::core::plan_edit;

namespace {

struct PlanCase {
  const char* name;
  std::u32string buffer;
  std::size_t start;
  std::size_t length;
  std::u32string replacement;
  std::size_t backspaces;
  std::u32string text;
};

void check(const PlanCase& c) {
  const auto b = make(64, c.buffer);
  const auto r = plan_edit(b, Edit{c.start, c.length, c.replacement});
  REQUIRE(r.status.ok());
  REQUIRE(r.plan.backspaces == c.backspaces);
  REQUIRE(r.plan.text == c.text);
  REQUIRE(r.plan.start == c.start);
  REQUIRE(r.plan.version == b.version());
}

std::u32string cat(std::initializer_list<std::u32string_view> parts) {
  std::u32string s;
  for (auto p : parts) s += p;
  return s;
}

}  // namespace

TEST_CASE("planner: backspaces then replacement then retyped tail", "[planner]") {
  const std::vector<PlanCase> cases{
      {"replace in the middle", U"hello wrld foo", 6, 4, U"world", 8, U"world foo"},
      {"replace at the caret end (no tail)", U"hello wrld", 6, 4, U"world", 4, U"world"},
      {"replace at the very start", U"teh cat", 0, 3, U"the", 7, U"the cat"},
      {"pure insertion in the middle", U"abcd", 2, 0, U"XY", 2, U"XYcd"},
      {"pure insertion at the caret", U"abcd", 4, 0, U"XY", 0, U"XY"},
      {"pure deletion keeps the tail", U"abcdef", 1, 2, U"", 5, U"def"},
      {"deletion of the last chars", U"abcdef", 4, 2, U"", 2, U""},
      {"replace the whole buffer", U"abc", 0, 3, U"xyz", 3, U"xyz"},
      {"no-op at the end", U"abc", 3, 0, U"", 0, U""},
      {"no-op in the middle plans nothing", U"abc", 1, 0, U"", 0, U""},
      // Pinned: no common-prefix trimming (a prefix cut can land inside a cluster).
      {"identical replacement is not trimmed", U"abcd", 1, 2, U"bc", 3, U"bcd"},
  };
  for (const auto& c : cases) {
    DYNAMIC_SECTION(c.name) { check(c); }
  }
}

TEST_CASE("planner: non-BMP characters and emoji sequences", "[planner][unicode]") {
  const std::u32string mixed = cat({U"a", std::u32string(1, kGrin), U"b",
                                    std::u32string(1, kGrin), U"c"});  // 5 cp

  SECTION("offsets and backspaces count code points, not UTF-16 units") {
    // span = "b"; backspaces cover b, grin, c = 3
    check({"", mixed, 2, 1, U"B", 3, cat({U"B", std::u32string(1, kGrin), U"c"})});
  }

  SECTION("span covering a non-BMP character") {
    // span = grin b grin (3 cp); tail = "c"
    check({"", mixed, 1, 3, U"-", 4, U"-c"});
  }

  SECTION("replacement containing non-BMP characters stays code points") {
    const auto r = plan_edit(make(16, U"ab"), Edit{0, 1, std::u32string(1, kGrin)});
    REQUIRE(r.status.ok());
    REQUIRE(r.plan.backspaces == 2);
    REQUIRE(r.plan.text == cat({std::u32string(1, kGrin), U"b"}));
    REQUIRE(r.plan.text.size() == 2);  // UTF-16 splitting is the injector's job
  }

  SECTION("sequences: every code point counts (documented limitation)") {
    struct Row {
      const char* name;
      const std::u32string* seq;
    };
    const std::vector<Row> rows{{"zwj family", &kFamily},
                                {"flag", &kFlag},
                                {"skin tone", &kThumbsTone},
                                {"keycap", &kKeycap}};
    for (const auto& r : rows) {
      DYNAMIC_SECTION(r.name) {
        const auto len = r.seq->size();
        // Replacing the sequence followed by "z": len + 1 backspaces.
        check({"", *r.seq + U"z", 0, len, U"k", len + 1, U"kz"});
      }
    }
  }

  SECTION("edit starting inside a cluster is accepted (caller owns grapheme logic)") {
    const auto b = make(16, kFamily + U"x");
    const auto r = plan_edit(b, Edit{2, 1, U"Q"});
    REQUIRE(r.status.ok());
    REQUIRE(r.plan.backspaces == b.size() - 2);
  }
}

TEST_CASE("planner: range validation", "[planner][range]") {
  SECTION("empty buffer") {
    const TextBuffer b(16);
    REQUIRE(plan_edit(b, Edit{0, 0, U"x"}).status.ok());
    REQUIRE(plan_edit(b, Edit{0, 0, U""}).status.ok());
    REQUIRE(plan_edit(b, Edit{0, 1, U"x"}).status.code == ErrorCode::InvalidEdit);
    REQUIRE(plan_edit(b, Edit{1, 0, U"x"}).status.code == ErrorCode::InvalidEdit);
    const auto r = plan_edit(b, Edit{0, 0, U"x"});
    REQUIRE(r.plan.backspaces == 0);
    REQUIRE(r.plan.text == U"x");
  }

  SECTION("boundaries of a non-empty buffer") {
    const auto b = make(16, U"abc");
    REQUIRE(plan_edit(b, Edit{3, 0, U"x"}).status.ok());   // start == size
    REQUIRE(plan_edit(b, Edit{0, 3, U"x"}).status.ok());   // end == size
    REQUIRE(plan_edit(b, Edit{4, 0, U"x"}).status.code == ErrorCode::InvalidEdit);
    REQUIRE(plan_edit(b, Edit{0, 4, U"x"}).status.code == ErrorCode::InvalidEdit);
    REQUIRE(plan_edit(b, Edit{2, 2, U"x"}).status.code == ErrorCode::InvalidEdit);
  }

  SECTION("start + length overflow does not wrap around") {
    const auto b = make(16, U"abc");
    REQUIRE(plan_edit(b, Edit{1, SIZE_MAX, U"x"}).status.code == ErrorCode::InvalidEdit);
    REQUIRE(plan_edit(b, Edit{SIZE_MAX, 1, U"x"}).status.code == ErrorCode::InvalidEdit);
    REQUIRE(plan_edit(b, Edit{SIZE_MAX, SIZE_MAX, U""}).status.code == ErrorCode::InvalidEdit);
  }

  SECTION("a rejected edit leaves the buffer and version untouched") {
    const auto b = make(16, U"abc");
    const auto v = b.version();
    plan_edit(b, Edit{9, 9, U"x"});
    REQUIRE(b.version() == v);
    REQUIRE(is(b, U"abc"));
  }
}

TEST_CASE("planner: version tracking", "[planner][version]") {
  TextBuffer b(16);
  b.append(U"abc");
  const Edit edit{0, 1, U"x"};
  const auto v = b.version();

  SECTION("matching version plans normally") {
    REQUIRE(plan_edit(b, edit, v).status.ok());
  }

  SECTION("no expected version skips the check") {
    b.append(U"d");
    REQUIRE(plan_edit(b, edit, std::nullopt).status.ok());
  }

  SECTION("append, backspace, reset and pause each make the edit stale") {
    SECTION("append") { b.append(U"d"); }
    SECTION("backspace") { b.backspace(); }
    SECTION("reset") { b.reset(ResetReason::MouseClick); }
    SECTION("pause then resume") {
      b.pause();
      b.resume();
    }
    REQUIRE(plan_edit(b, edit, v).status.code == ErrorCode::StaleEdit);
  }

  SECTION("a no-op backspace on an empty buffer does not make edits stale") {
    TextBuffer e(16);
    const auto ev = e.version();
    e.backspace();
    REQUIRE(plan_edit(e, Edit{0, 0, U"x"}, ev).status.ok());
  }

  SECTION("stale is reported before out-of-range") {
    b.append(U"d");
    REQUIRE(plan_edit(b, Edit{99, 99, U"x"}, v).status.code == ErrorCode::StaleEdit);
  }

  SECTION("paused is reported before stale and before out-of-range") {
    b.reset(ResetReason::PasswordField);
    REQUIRE(plan_edit(b, Edit{99, 99, U"x"}, v).status.code == ErrorCode::Paused);
  }

  SECTION("planning does not mutate the buffer") {
    plan_edit(b, edit, v);
    REQUIRE(b.version() == v);
    REQUIRE(is(b, U"abc"));
  }
}

TEST_CASE("planner: commit applies a plan to the buffer", "[planner][commit]") {
  SECTION("buffer becomes prefix + replacement + tail, version bumps") {
    auto b = make(64, U"hello wrld foo");
    const auto p = plan_edit(b, Edit{6, 4, U"world"}).plan;
    const auto v = b.version();
    REQUIRE(b.commit(p) == Outcome::Applied);
    REQUIRE(is(b, U"hello world foo"));
    REQUIRE(b.version() > v);
  }

  SECTION("works across non-BMP characters") {
    auto b = make(64, cat({U"a", std::u32string(1, kGrin), U"b"}));
    const auto p = plan_edit(b, Edit{1, 1, U"-"}).plan;
    REQUIRE(b.commit(p) == Outcome::Applied);
    REQUIRE(is(b, U"a-b"));
  }

  SECTION("a following backspace removes the last code point of the result") {
    auto b = make(64, U"abc");
    b.commit(plan_edit(b, Edit{0, 1, U"xy"}).plan);
    b.backspace();
    REQUIRE(is(b, U"xyb"));
  }

  SECTION("stale plan is rejected and the buffer is untouched") {
    auto b = make(64, U"abc");
    const auto p = plan_edit(b, Edit{0, 1, U"x"}).plan;
    b.append(U"d");  // user typed after planning
    REQUIRE(b.commit(p) == Outcome::Stale);
    REQUIRE(is(b, U"abcd"));
  }

  SECTION("a plan can be committed only once") {
    auto b = make(64, U"abc");
    const auto p = plan_edit(b, Edit{0, 1, U"x"}).plan;
    REQUIRE(b.commit(p) == Outcome::Applied);
    REQUIRE(b.commit(p) == Outcome::Stale);
  }

  SECTION("no-op plan is Unchanged and keeps the version") {
    auto b = make(64, U"abc");
    const auto v = b.version();
    REQUIRE(b.commit(plan_edit(b, Edit{1, 0, U""}).plan) == Outcome::Unchanged);
    REQUIRE(b.version() == v);
  }

  SECTION("growing past max_len clears and zeroes the buffer") {
    auto b = make(10, U"abcdefgh");
    const auto p = plan_edit(b, Edit{7, 1, U"XXXXX"}).plan;  // 7 + 5 = 12 > 10
    REQUIRE(b.commit(p) == Outcome::Overflow);
    REQUIRE(b.empty());
    REQUIRE(all_zero(b.raw_storage()));
  }

  SECTION("growing to exactly max_len fits") {
    auto b = make(10, U"abcdefgh");
    REQUIRE(b.commit(plan_edit(b, Edit{7, 1, U"XXX"}).plan) == Outcome::Applied);
    REQUIRE(b.size() == 10);
  }

  SECTION("shrinking zeroes the vacated slots") {
    auto b = make(16, U"abcdefgh");
    b.commit(plan_edit(b, Edit{2, 4, U"x"}).plan);
    REQUIRE(is(b, U"abxgh"));
    REQUIRE(vacated_zeroed(b));
  }

  SECTION("commit while paused is ignored") {
    auto b = make(16, U"abc");
    const auto p = plan_edit(b, Edit{0, 1, U"x"}).plan;
    b.reset(ResetReason::PasswordField);
    REQUIRE(b.commit(p) == Outcome::Paused);
    REQUIRE(b.empty());
  }
}
