#include <catch2/catch_test_macros.hpp>

#include "fake_platform.hpp"

using namespace testsupport;

namespace {

int resets(const Notifications& out, ResetReason reason) {
  int n = 0;
  for (const auto& note : out)
    if (note.type == Notification::Type::Reset && note.reason == reason) ++n;
  return n;
}

struct Protected {
  FieldKind kind;
  ResetReason reason;
};
const Protected kProtected[] = {{FieldKind::Password, ResetReason::PasswordField},
                                {FieldKind::Unknown, ResetReason::UnverifiedField}};

}  // namespace

TEST_CASE("field: a password field, or no answer, stops capture", "[field]") {
  for (const auto& p : kProtected) {
    Rig r;
    r.type(U"ab");
    r.platform.field = p.kind;
    const int translated = r.platform.translations;

    r.type(U"s");
    REQUIRE(r.buffer_is(U""));
    REQUIRE(r.platform.translations == translated);  // never even translated
    REQUIRE(r.out.size() == 1);
    REQUIRE(resets(r.out, p.reason) == 1);

    r.type(U"t");
    REQUIRE(r.out.empty());  // reported once
    r.send(key(vk::Back));
    REQUIRE(r.out.empty());

    r.platform.field = FieldKind::Other;
    r.type(U"c");
    REQUIRE(r.buffer_is(U"c"));  // starts empty
    REQUIRE(r.one_text(U"c", U"c"));
  }
}

TEST_CASE("field: the answer changing between the two is reported", "[field]") {
  Rig r;
  r.platform.field = FieldKind::Password;
  r.type(U"a");
  r.platform.field = FieldKind::Unknown;
  r.type(U"b");
  REQUIRE(resets(r.out, ResetReason::UnverifiedField) == 1);
}

TEST_CASE("field: a late answer wipes what was captured before it", "[field]") {
  Rig r;
  r.type(U"x");  // the program still reported the old field
  r.platform.field = FieldKind::Password;
  r.type(U"y");
  REQUIRE(r.buffer_is(U""));
  const auto storage = r.processor.buffer().view();
  REQUIRE(storage.empty());
}

TEST_CASE("field: Backspace asks too", "[field]") {
  Rig r;
  r.type(U"ab");
  r.platform.field = FieldKind::Password;
  r.send(key(vk::Back));
  REQUIRE(r.buffer_is(U""));
  REQUIRE(resets(r.out, ResetReason::PasswordField) == 1);
}

TEST_CASE("field: a focus change starts afresh", "[field]") {
  Rig r;
  r.platform.field = FieldKind::Password;
  r.type(U"a");
  r.platform.current = kOther;
  r.type(U"b", kOther);
  REQUIRE(resets(r.out, ResetReason::FocusChange) == 1);
  REQUIRE(resets(r.out, ResetReason::PasswordField) == 1);
}

TEST_CASE("field: not asked when there is no need", "[field]") {
  Rig r;
  SECTION("in a denied program") {
    r.platform.current = kTerminal;
    r.type(U"a", kTerminal);
  }
  SECTION("paused by the user") {
    r.processor.pause(r.out);
    r.type(U"a");
  }
  SECTION("locked") {
    r.send(of_kind(EventKind::SessionLocked));
    r.type(U"a");
  }
  SECTION("in a window already known to be a password box") {
    r.platform.controls[kEditor] = 11;
    r.platform.passwords.insert(11);
    r.type(U"a");
  }
  SECTION("for keys that type nothing") {
    r.send(of_kind(EventKind::MouseDown));
    r.send(key(vk::Tab));
    r.send(key(vk::Left));
    r.send(key(vk::A, kEditor, EventKind::KeyUp));
  }
  REQUIRE(r.platform.field_questions == 0);
}

TEST_CASE("field: the option turns the question off", "[field]") {
  Rig r({256, false});
  r.platform.field = FieldKind::Password;
  r.type(U"a");
  REQUIRE(r.buffer_is(U"a"));
  REQUIRE(r.platform.field_questions == 0);
}
