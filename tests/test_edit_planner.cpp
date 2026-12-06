#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "core/capture_gate.hpp"
#include "core/edit_planner.hpp"
#include "test_support.hpp"

using namespace testsupport;
using textlib::Edit;
using textlib::ErrorCode;
using textlib::ProcessDenylist;
using textlib::core::CaptureGate;
using textlib::core::commit_plan;
using textlib::core::EditPlan;
using textlib::core::plan_edit;

namespace {

const std::u32string kGrinText(1, kGrin);

// An edit based on the buffer's current version.
Edit now(const TextBuffer& b, std::size_t start, std::size_t length,
         std::u32string replacement) {
  return Edit{start, length, std::move(replacement), b.version()};
}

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
  TextBuffer b(64);
  b.append(c.buffer);
  const auto r = plan_edit(b, now(b, c.start, c.length, c.replacement));
  REQUIRE(r.status.ok());
  REQUIRE(r.plan.backspaces == c.backspaces);
  REQUIRE((r.plan.text == c.text));
  REQUIRE(r.plan.start == c.start);
  REQUIRE(r.plan.version == b.version());
}

ErrorCode code(const TextBuffer& b, std::size_t start, std::size_t length,
               std::u32string replacement) {
  return plan_edit(b, now(b, start, length, std::move(replacement))).status.code;
}

}  // namespace

TEST_CASE("planner: backspaces, replacement and retyped tail", "[planner]") {
  const std::vector<PlanCase> cases{
      {"replace in the middle", U"hello wrld foo", 6, 4, U"world", 8, U"world foo"},
      {"replace at the end", U"hello wrld", 6, 4, U"world", 4, U"world"},
      {"replace at the start", U"teh cat", 0, 3, U"the", 7, U"the cat"},
      {"insert in the middle", U"abcd", 2, 0, U"XY", 2, U"XYcd"},
      {"insert at the caret", U"abcd", 4, 0, U"XY", 0, U"XY"},
      {"delete keeps the tail", U"abcdef", 1, 2, U"", 5, U"def"},
      {"delete the last characters", U"abcdef", 4, 2, U"", 2, U""},
      {"replace the whole buffer", U"abc", 0, 3, U"xyz", 3, U"xyz"},
      {"no-op in the middle plans nothing", U"abc", 1, 0, U"", 0, U""},
      {"identical replacement is retyped", U"abcd", 1, 2, U"bc", 3, U"bcd"},
      {"insert into an empty buffer", U"", 0, 0, U"x", 0, U"x"},
  };
  for (const auto& c : cases) {
    DYNAMIC_SECTION(c.name) { check(c); }
  }
}

TEST_CASE("planner: offsets and backspaces count code points", "[planner][unicode]") {
  const std::u32string mixed = U"a" + kGrinText + U"b" + kGrinText + U"c";

  SECTION("non-BMP characters around the span") {
    check({"", mixed, 2, 1, U"B", 3, U"B" + kGrinText + U"c"});
  }
  SECTION("non-BMP characters inside the span") {
    check({"", mixed, 1, 3, U"-", 4, U"-c"});
  }
  SECTION("non-BMP characters in the replacement") {
    check({"", U"ab", 0, 1, kGrinText, 2, kGrinText + U"b"});
  }
  SECTION("emoji sequences count every code point") {
    const std::vector<std::u32string> sequences{
        kFamily,
        U"\U0001F1FA\U0001F1F8",  // flag
        U"\U0001F44D\U0001F3FD",  // skin tone
        U"1️⃣"};        // keycap
    for (const auto& s : sequences) check({"", s + U"z", 0, s.size(), U"k", s.size() + 1, U"kz"});
  }
  SECTION("an edit starting inside a sequence is accepted") {
    check({"", kFamily, 2, 1, U"Q", 3, U"Q" + kFamily.substr(3)});
  }
}

TEST_CASE("planner: invalid edits", "[planner][invalid]") {
  TextBuffer b(32);

  SECTION("out of range, including on an empty buffer") {
    REQUIRE(code(b, 0, 1, U"x") == ErrorCode::InvalidEdit);
    REQUIRE(code(b, 1, 0, U"x") == ErrorCode::InvalidEdit);
    b.append(U"abc");
    REQUIRE(code(b, 3, 0, U"x") == ErrorCode::Ok);
    REQUIRE(code(b, 0, 3, U"x") == ErrorCode::Ok);
    REQUIRE(code(b, 4, 0, U"x") == ErrorCode::InvalidEdit);
    REQUIRE(code(b, 2, 2, U"x") == ErrorCode::InvalidEdit);
  }

  SECTION("huge values do not wrap around") {
    b.append(U"abc");
    REQUIRE(code(b, 1, SIZE_MAX, U"x") == ErrorCode::InvalidEdit);
    REQUIRE(code(b, SIZE_MAX, 1, U"x") == ErrorCode::InvalidEdit);
    REQUIRE(code(b, SIZE_MAX, SIZE_MAX, U"") == ErrorCode::InvalidEdit);
  }

  SECTION("non-scalar values in the replacement") {
    for (char32_t c : {char32_t(0xD800), char32_t(0xDFFF), char32_t(0x110000)})
      REQUIRE(code(b, 0, 0, std::u32string(1, c)) == ErrorCode::InvalidEdit);
  }

  SECTION("control characters and line breaks are never typed") {
    const std::u32string bad{U'\0',        U'\b',        U'\t',
                             U'\n',        U'\r',        char32_t(0x1B),
                             char32_t(0x7F), char32_t(0x85), char32_t(0x2028),
                             char32_t(0x2029)};
    for (char32_t c : bad) {
      REQUIRE(code(b, 0, 0, std::u32string(1, c)) == ErrorCode::InvalidEdit);
      TextBuffer tail(8);
      tail.append(U"ab" + std::u32string(1, c));
      REQUIRE(code(tail, 0, 1, U"x") == ErrorCode::InvalidEdit);
    }
  }

  SECTION("a control character before the span does not block the edit") {
    check({"", U"a\nbcd", 2, 1, U"B", 3, U"Bcd"});
  }

  SECTION("a rejected edit leaves the buffer and version unchanged") {
    b.append(U"abc");
    const auto v = b.version();
    plan_edit(b, now(b, 9, 9, U"x"));
    REQUIRE(b.version() == v);
    REQUIRE(is(b, U"abc"));
  }
}

TEST_CASE("planner: stale edits", "[planner][stale]") {
  TextBuffer b(16);
  b.append(U"abc");
  const Edit edit = now(b, 0, 1, U"x");

  SECTION("a current edit is accepted") { REQUIRE(plan_edit(b, edit).status.ok()); }

  SECTION("text added since is retyped after the replacement") {
    const std::size_t size = b.size();
    b.append(U"d");
    const auto r = plan_edit(b, edit);
    REQUIRE(r.status.ok());
    REQUIRE(r.plan.version == b.version());
    REQUIRE(r.plan.backspaces == size + 1 - edit.start);
    REQUIRE(r.plan.text.back() == U'd');
    REQUIRE(commit_plan(b, r.plan).ok());
  }

  SECTION("a rewrite followed by added text is still stale") {
    b.backspace();
    b.append(U"d");
    REQUIRE(plan_edit(b, edit).status.code == ErrorCode::StaleEdit);
  }

  SECTION("any other later change makes it stale") {
    SECTION("backspace") { b.backspace(); }
    SECTION("clear") { b.clear(); }
    SECTION("invalidate") { b.invalidate(); }
    REQUIRE(plan_edit(b, edit).status.code == ErrorCode::StaleEdit);
  }

  SECTION("an edit without a version is stale once the buffer has changed") {
    REQUIRE(plan_edit(b, Edit{0, 1, U"x"}).status.code == ErrorCode::StaleEdit);
  }

  SECTION("stale is reported before invalid") {
    b.invalidate();
    REQUIRE(plan_edit(b, Edit{99, 99, U"\n", edit.buffer_version}).status.code ==
            ErrorCode::StaleEdit);
  }
}

TEST_CASE("planner: commit", "[planner][commit]") {
  TextBuffer b(16);
  b.append(U"hello wrld foo");

  SECTION("the buffer becomes prefix + replacement + tail") {
    const auto r = plan_edit(b, now(b, 6, 4, U"world"));
    const auto v = b.version();
    REQUIRE(commit_plan(b, r.plan).ok());
    REQUIRE(is(b, U"hello world foo"));
    REQUIRE(b.version() > v);
  }

  SECTION("a stale plan or a second commit changes nothing") {
    const auto r = plan_edit(b, now(b, 6, 4, U"world"));
    REQUIRE(commit_plan(b, r.plan).ok());
    REQUIRE(commit_plan(b, r.plan).code == ErrorCode::StaleEdit);
    REQUIRE(is(b, U"hello world foo"));
  }

  SECTION("committing a no-op keeps the version") {
    const auto r = plan_edit(b, now(b, 3, 0, U""));
    const auto v = b.version();
    REQUIRE(commit_plan(b, r.plan).ok());
    REQUIRE(b.version() == v);
  }

  SECTION("a result of exactly the maximum size fits") {
    REQUIRE(commit_plan(b, plan_edit(b, now(b, 14, 0, U"!!")).plan).ok());
    REQUIRE(b.size() == 16);
  }

  SECTION("a larger result drops the oldest text") {
    const auto r = plan_edit(b, now(b, 14, 0, U"!!!"));
    REQUIRE(r.status.ok());
    std::u32string whole(b.view());
    whole.insert(14, U"!!!");
    REQUIRE(commit_plan(b, r.plan).code == ErrorCode::Overflow);
    REQUIRE(b.view() == std::u32string_view(whole).substr(whole.size() - 8));
    REQUIRE(vacated_zeroed(b));
  }

  SECTION("shrinking zeroes the vacated slots") {
    REQUIRE(commit_plan(b, plan_edit(b, now(b, 0, 10, U"x")).plan).ok());
    REQUIRE(is(b, U"x foo"));
    REQUIRE(vacated_zeroed(b));
  }
}

TEST_CASE("planner: wiping a plan zeroes its text", "[planner][privacy]") {
  TextBuffer b(16);
  b.append(U"abcdefgh");
  auto r = plan_edit(b, now(b, 0, 1, U"x"));
  REQUIRE(r.plan.text.size() == 8);
  r.plan.wipe();
  REQUIRE(r.plan.text.size() == 8);
  REQUIRE(std::all_of(r.plan.text.begin(), r.plan.text.end(),
                      [](char32_t c) { return c == 0; }));
}

TEST_CASE("planner: the capture gate pauses edits", "[planner][gate]") {
  TextBuffer b(16);
  ProcessDenylist list;
  list.add(U"cmd.exe");
  CaptureGate gate(b, list);
  gate.focus_changed(U"notepad.exe");
  gate.append(U"abc");

  SECTION("allowed: plan and commit work") {
    const auto r = gate.plan(now(b, 0, 1, U"x"));
    REQUIRE(r.status.ok());
    REQUIRE(r.plan.backspaces == 3);
    REQUIRE(gate.commit(r.plan).ok());
    REQUIRE(is(b, U"xbc"));
  }

  SECTION("denied: Paused comes before stale and invalid") {
    const auto r = gate.plan(now(b, 0, 1, U"x"));
    gate.focus_changed(U"cmd.exe");
    REQUIRE(gate.plan(Edit{99, 99, U"\n", 12345}).status.code == ErrorCode::Paused);
    REQUIRE(gate.commit(r.plan).code == ErrorCode::Paused);
    REQUIRE(b.empty());
  }
}
