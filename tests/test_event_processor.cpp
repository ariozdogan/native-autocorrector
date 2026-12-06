#include <catch2/catch_test_macros.hpp>

#include <algorithm>

#include "fake_platform.hpp"

using namespace testsupport;
using textlib::ErrorCode;

TEST_CASE("processor: text keys", "[processor]") {
  Rig r;

  SECTION("a translated key appends and notifies") {
    r.type(U"x");
    REQUIRE(r.buffer_is(U"x"));
    REQUIRE(r.one_text(U"x", U"x"));
    REQUIRE(r.processor.stats().text_keys == 1);
  }

  SECTION("an unsupported key resets") {
    r.type(U"x");
    r.press(Translation::Kind::Unsupported);
    REQUIRE(r.buffer_is(U""));
    REQUIRE(r.one_reset(ResetReason::UnsupportedInput));
    r.type(U"y");
    REQUIRE(r.buffer_is(U"y"));
  }

  SECTION("overflow keeps the recent text and reports it as typing") {
    Rig small({4, true});
    for (const char32_t* c : {U"a", U"b", U"c", U"d", U"e"}) small.type(c);
    REQUIRE(small.buffer_is(U"de"));
    REQUIRE(small.one_text(U"e", U"de"));
  }

  SECTION("key releases and our own input are ignored") {
    r.send(key(vk::A, kEditor, EventKind::KeyUp));
    auto own = key(vk::A);
    own.origin = Origin::Self;
    r.send(own);
    REQUIRE(r.out.empty());
    REQUIRE(r.platform.translations == 0);
  }
}

TEST_CASE("processor: backspace", "[processor]") {
  Rig r;

  SECTION("removes a code point and notifies") {
    r.type(U"xy");
    r.send(key(vk::Back));
    REQUIRE(r.one_text(U"", U"x"));
  }

  SECTION("on an empty buffer invalidates and still reports the version") {
    const auto v = r.processor.buffer().version();
    r.send(key(vk::Back));
    REQUIRE(r.processor.buffer().version() > v);
    REQUIRE(r.one_text(U"", U""));
  }
}

TEST_CASE("processor: dead keys", "[processor][dead]") {
  using Kind = Translation::Kind;
  Rig r;
  r.type(U"x");
  r.press(Kind::DeadKey);
  REQUIRE(r.one_reset(ResetReason::UnsupportedInput));
  REQUIRE(r.buffer_is(U""));
  const int translated = r.platform.translations;

  SECTION("the next character resets without being translated") {
    r.type(U"e");
    REQUIRE(r.one_reset(ResetReason::UnsupportedInput));
    REQUIRE(r.buffer_is(U""));
    REQUIRE(r.platform.translations == translated);
    r.type(U"y");
    REQUIRE(r.buffer_is(U"y"));
  }

  SECTION("the next Backspace resets") {
    r.send(key(vk::Back));
    REQUIRE(r.one_reset(ResetReason::UnsupportedInput));
    r.send(key(vk::Back));
    REQUIRE(r.one_text(U"", U""));
  }

  SECTION("a second dead key completes the first") {
    r.press(Kind::DeadKey);
    REQUIRE(r.one_reset(ResetReason::UnsupportedInput));
    r.type(U"y");
    REQUIRE(r.buffer_is(U"y"));
  }

  SECTION("it stays pending across other resets and Shift") {
    r.send(of_kind(EventKind::MouseDown));
    r.send(key(vk::LShift));
    r.type(U"e");
    REQUIRE(r.one_reset(ResetReason::UnsupportedInput));
    REQUIRE(r.buffer_is(U""));
  }
}

TEST_CASE("processor: resets", "[processor]") {
  Rig r;
  r.type(U"x");

  SECTION("navigation") {
    r.send(key(vk::Left));
    REQUIRE(r.one_reset(ResetReason::Navigation));
  }
  SECTION("mouse") {
    r.send(of_kind(EventKind::MouseDown));
    REQUIRE(r.one_reset(ResetReason::MouseClick));
  }
  SECTION("input from another program") {
    auto e = key(vk::A);
    e.origin = Origin::OtherProgram;
    r.send(e);
    REQUIRE(r.one_reset(ResetReason::InjectedInput));
    REQUIRE(r.platform.translations == 1);  // only the typed "x"
  }
  REQUIRE(r.buffer_is(U""));
}

TEST_CASE("processor: focus", "[processor][focus]") {
  Rig r;
  r.type(U"x");

  SECTION("a new window is checked before the key is handled") {
    r.platform.next = {Translation::Kind::Text, U"y"};
    r.send(key(vk::A, kOther));
    REQUIRE(r.out.size() == 2);
    REQUIRE(r.out[0].reason == ResetReason::FocusChange);
    REQUIRE(r.buffer_is(U"y"));
  }

  SECTION("a new control in the same window is a focus change") {
    r.platform.controls[kEditor] = 11;
    r.send(of_kind(EventKind::FocusChanged));
    REQUIRE(r.one_reset(ResetReason::FocusChange));
    REQUIRE(r.buffer_is(U""));
  }

  SECTION("the same window and control cause no reset") {
    r.send(of_kind(EventKind::FocusChanged));
    REQUIRE(r.out.empty());
    r.type(U"y");
    REQUIRE(r.buffer_is(U"xy"));
  }

  SECTION("a denied process stores nothing and reports once") {
    r.platform.next = {Translation::Kind::Text, U"secret"};
    r.send(key(vk::A, kTerminal));
    REQUIRE(r.one_reset(ResetReason::DeniedProcess));
    r.send(key(vk::A, kTerminal));
    REQUIRE(r.out.empty());
    REQUIRE(r.buffer_is(U""));
    REQUIRE(r.platform.translations == 1);  // not translated while denied
  }

  SECTION("an unknown window is denied") {
    r.send(key(vk::A, 999));
    REQUIRE(r.one_reset(ResetReason::DeniedProcess));
  }
}

TEST_CASE("processor: password fields", "[processor][password]") {
  SECTION("pauses until focus moves") {
    Rig r;
    r.type(U"x");
    r.platform.passwords.insert(11);
    r.platform.controls[kEditor] = 11;
    r.send(key(vk::A));
    REQUIRE(r.one_reset(ResetReason::PasswordField));
    REQUIRE(r.processor.paused());
    REQUIRE(r.buffer_is(U""));
    REQUIRE(r.platform.translations == 1);
    r.platform.controls[kEditor] = 12;
    r.send(of_kind(EventKind::FocusChanged));
    REQUIRE(r.one_reset(ResetReason::FocusChange));
    REQUIRE_FALSE(r.processor.paused());
  }

  SECTION("not checked when the option is off") {
    Rig r({256, false});
    r.platform.passwords.insert(11);
    r.platform.controls[kEditor] = 11;
    r.type(U"x");
    REQUIRE(r.platform.password_checks == 0);
    REQUIRE(r.buffer_is(U"x"));
  }
}

TEST_CASE("processor: manual pause", "[processor][pause]") {
  Rig r;
  r.type(U"x");
  r.out.clear();
  r.processor.pause(r.out);
  REQUIRE(r.one_reset(ResetReason::Manual));

  SECTION("text and routine resets are silent") {
    r.type(U"y");
    REQUIRE(r.out.empty());
    r.send(of_kind(EventKind::MouseDown));
    REQUIRE(r.out.empty());
    r.send(key(vk::Left));
    REQUIRE(r.out.empty());
    r.send(key(vk::A, kOther));
    REQUIRE(r.out.empty());
    REQUIRE(r.buffer_is(U""));
  }

  SECTION("the start of a denylist pause is still reported") {
    r.send(key(vk::A, kTerminal));
    REQUIRE(r.one_reset(ResetReason::DeniedProcess));
  }

  SECTION("modifiers stay tracked while paused") {
    r.send(key(vk::LControl));
    r.processor.resume();
    r.send(key(vk::A));
    REQUIRE(r.one_reset(ResetReason::Shortcut));
  }
}

TEST_CASE("processor: denylist edits and explicit clear", "[processor]") {
  Rig r;
  r.type(U"x");
  r.out.clear();

  SECTION("denying the focused program takes effect") {
    r.list.add(U"notepad.exe");
    r.processor.denylist_changed(r.out);
    REQUIRE(r.one_reset(ResetReason::DeniedProcess));
    REQUIRE(r.processor.paused());
  }

  SECTION("clear reports its reason") {
    r.processor.clear(ResetReason::Manual, r.out);
    REQUIRE(r.one_reset(ResetReason::Manual));
    REQUIRE(r.buffer_is(U""));
  }

  SECTION("edits can be planned and committed") {
    const auto p = r.processor.plan(textlib::Edit{0, 1, U"z", r.processor.buffer().version()});
    REQUIRE(p.status.ok());
    REQUIRE(r.processor.commit(p.plan).ok());
    REQUIRE(r.buffer_is(U"z"));
  }
}

TEST_CASE("processor: session lock", "[processor][lock]") {
  Rig r;
  r.type(U"x");
  r.send(of_kind(EventKind::SessionLocked));
  REQUIRE(r.one_reset(ResetReason::SessionLock));
  REQUIRE(r.processor.paused());

  SECTION("input is dropped and edits are paused") {
    r.type(U"secret");
    REQUIRE(r.out.empty());
    REQUIRE(r.buffer_is(U""));
    REQUIRE(r.processor.plan(textlib::Edit{0, 0, U"y", r.processor.buffer().version()})
                .status.code == ErrorCode::Paused);
  }

  SECTION("unlock resyncs modifiers and rechecks focus") {
    r.platform.held.left_ctrl = true;
    r.platform.current = kTerminal;
    r.send(of_kind(EventKind::SessionUnlocked));
    REQUIRE(r.one_reset(ResetReason::DeniedProcess));
    r.send(key(vk::A, kEditor));
    REQUIRE(r.out.back().reason == ResetReason::Shortcut);  // Ctrl is held
  }
}

TEST_CASE("processor: lost events", "[processor][lost]") {
  Rig r;
  r.type(U"x");
  r.out.clear();

  SECTION("reset and resync modifiers") {
    r.platform.held.left_ctrl = true;
    r.processor.events_lost(r.out);
    REQUIRE_FALSE(r.out.empty());
    REQUIRE(r.out[0].reason == ResetReason::EventsLost);
    REQUIRE(r.buffer_is(U""));
    r.send(key(vk::A));
    REQUIRE(r.one_reset(ResetReason::Shortcut));
  }

  SECTION("reread the lock state, in both directions") {
    r.platform.locked_now = true;
    r.processor.events_lost(r.out);
    REQUIRE(r.processor.locked());
    r.platform.locked_now = false;
    r.processor.events_lost(r.out);
    REQUIRE_FALSE(r.processor.locked());
  }
}

TEST_CASE("processor: notifications zero their text", "[processor][privacy]") {
  Rig r;
  r.type(U"abc");
  REQUIRE(r.out.size() == 1);
  r.out[0].wipe();
  const auto zero = [](const std::u32string& s) {
    return s.size() == 3 && std::all_of(s.begin(), s.end(), [](char32_t c) { return c == 0; });
  };
  REQUIRE(zero(r.out[0].appended));
  REQUIRE(zero(r.out[0].buffer));
}
