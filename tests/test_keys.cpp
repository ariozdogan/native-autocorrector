#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <initializer_list>

#include "core/hook_watchdog.hpp"
#include "core/key_classifier.hpp"
#include "core/modifiers.hpp"

using textlib::ResetReason;
using namespace textlib::core;

namespace {

InputEvent down(std::uint16_t key, Origin origin = Origin::User) {
  InputEvent e;
  e.vk = key;
  e.origin = origin;
  return e;
}

InputEvent up(std::uint16_t key, Origin origin = Origin::User) {
  InputEvent e = down(key, origin);
  e.kind = EventKind::KeyUp;
  return e;
}

// Classifies pressing `key` while `held` are down.
KeyAction press(std::uint16_t key, std::initializer_list<std::uint16_t> held = {},
                Origin origin = Origin::User) {
  ModifierTracker t;
  for (auto m : held) t.update(down(m));
  const auto e = down(key, origin);
  t.update(e);
  return classify(e, t.state());
}

bool resets(const KeyAction& a, ResetReason reason) {
  return a.type == KeyAction::Reset && a.reason == reason;
}

}  // namespace

TEST_CASE("modifiers: tracking", "[modifiers]") {
  ModifierTracker t;

  SECTION("left and right keys are separate") {
    t.update(down(vk::LShift));
    t.update(down(vk::RShift));
    t.update(up(vk::LShift));
    REQUIRE_FALSE(t.state().left_shift);
    REQUIRE(t.state().right_shift);
    REQUIRE(t.state().shift());
    t.update(down(vk::RControl));
    t.update(down(vk::LMenu));
    t.update(down(vk::RWin));
    REQUIRE(t.state().right_ctrl);
    REQUIRE_FALSE(t.state().left_ctrl);
    REQUIRE(t.state().left_alt);
    REQUIRE(t.state().right_win);
  }

  SECTION("auto-repeat does not disturb state") {
    for (int i = 0; i < 3; ++i) t.update(down(vk::LControl));
    REQUIRE(t.state().ctrl());
    t.update(up(vk::LControl));
    REQUIRE_FALSE(t.state().ctrl());
  }

  SECTION("caps lock toggles once per physical press") {
    t.update(down(vk::Capital));
    t.update(down(vk::Capital));
    REQUIRE(t.state().caps_lock);
    t.update(up(vk::Capital));
    REQUIRE(t.state().caps_lock);
    t.update(down(vk::Capital));
    REQUIRE_FALSE(t.state().caps_lock);
  }

  SECTION("AltGr reads as Ctrl+Alt") {
    auto fake_ctrl = down(vk::LControl);
    fake_ctrl.scan = 0x21D;
    t.update(fake_ctrl);
    auto alt = down(vk::RMenu);
    alt.extended = true;
    t.update(alt);
    REQUIRE(t.state().ctrl());
    REQUIRE(t.state().alt());
  }

  SECTION("generic modifier codes are understood") {
    t.update(down(vk::Shift));
    t.update(down(vk::Control));
    t.update(down(vk::Menu));
    REQUIRE(t.state().shift());
    REQUIRE(t.state().ctrl());
    REQUIRE(t.state().alt());
  }

  SECTION("resync replaces a stuck state") {
    t.update(down(vk::LControl));
    ModifierState s;
    s.caps_lock = true;
    t.resync(s);
    REQUIRE_FALSE(t.state().ctrl());
    REQUIRE(t.state().caps_lock);
  }

  SECTION("other programs' modifiers count, our own do not") {
    t.update(down(vk::LControl, Origin::Self));
    REQUIRE_FALSE(t.state().ctrl());
    t.update(down(vk::LControl, Origin::OtherProgram));
    REQUIRE(t.state().ctrl());
  }
}

TEST_CASE("classify: text keys", "[classify]") {
  for (std::uint16_t key : {vk::A, vk::Z, vk::Digit0, vk::Digit9, vk::Space, vk::Oem1,
                            vk::Oem3, vk::Oem4, vk::Oem8, vk::Oem102, vk::AbntC1,
                            vk::Numpad0, vk::Divide}) {
    REQUIRE(press(key).type == KeyAction::Text);
    REQUIRE(press(key, {vk::LShift}).type == KeyAction::Text);
  }
}

TEST_CASE("classify: every Ctrl or Alt combination resets", "[classify]") {
  for (std::uint16_t ctrl : {vk::LControl, vk::RControl})
    for (std::uint16_t alt : {vk::LMenu, vk::RMenu}) {
      REQUIRE(resets(press(vk::A, {ctrl, alt}), ResetReason::Shortcut));  // AltGr too
      REQUIRE(resets(press(alt, {ctrl}), ResetReason::Shortcut));
    }
  REQUIRE(resets(press(vk::A, {vk::RControl}), ResetReason::Shortcut));
  REQUIRE(resets(press(vk::A, {vk::RMenu}), ResetReason::Shortcut));
}

TEST_CASE("classify: backspace", "[classify]") {
  REQUIRE(press(vk::Back).type == KeyAction::Backspace);
  REQUIRE(press(vk::Back, {vk::RShift}).type == KeyAction::Backspace);
  REQUIRE(resets(press(vk::Back, {vk::LControl}), ResetReason::Shortcut));
  REQUIRE(resets(press(vk::Back, {vk::LMenu}), ResetReason::Shortcut));
}

TEST_CASE("classify: navigation keys reset", "[classify]") {
  for (std::uint16_t key : {vk::Left, vk::Right, vk::Up, vk::Down, vk::Home, vk::End,
                            vk::Prior, vk::Next, vk::Insert, vk::Delete, vk::Return,
                            vk::Tab, vk::Escape}) {
    REQUIRE(resets(press(key), ResetReason::Navigation));
    REQUIRE(resets(press(key, {vk::LShift}), ResetReason::Navigation));
  }
}

TEST_CASE("classify: shortcuts reset", "[classify]") {
  REQUIRE(resets(press(vk::A, {vk::LControl}), ResetReason::Shortcut));
  REQUIRE(resets(press(vk::A, {vk::LMenu}), ResetReason::Shortcut));
  REQUIRE(resets(press(vk::A, {vk::LWin}), ResetReason::Shortcut));
  REQUIRE(resets(press(vk::Numpad0, {vk::LMenu}), ResetReason::Shortcut));
  REQUIRE(resets(press(vk::LMenu), ResetReason::Shortcut));
  REQUIRE(resets(press(vk::RMenu), ResetReason::Shortcut));  // no AltGr layout
  REQUIRE(resets(press(vk::LWin), ResetReason::Shortcut));
  REQUIRE(resets(press(vk::F1), ResetReason::Shortcut));
  REQUIRE(resets(press(vk::F24), ResetReason::Shortcut));
}

TEST_CASE("classify: ignored keys", "[classify]") {
  for (std::uint16_t key : {vk::LShift, vk::RShift, vk::Shift, vk::LControl,
                            vk::RControl, vk::Control, vk::Capital, vk::VolumeMute,
                            vk::VolumeUp}) {
    REQUIRE(press(key).type == KeyAction::Ignore);
  }
  for (std::uint16_t key : {vk::A, vk::Back, vk::Return, vk::LWin, vk::LMenu}) {
    REQUIRE(classify(up(key), {}).type == KeyAction::Ignore);
    REQUIRE(classify(up(key, Origin::OtherProgram), {}).type == KeyAction::Ignore);
  }
}

TEST_CASE("classify: IME, mouse and unlisted keys", "[classify]") {
  REQUIRE(resets(press(vk::ProcessKey), ResetReason::Ime));

  InputEvent click;
  click.kind = EventKind::MouseDown;
  REQUIRE(resets(classify(click, {}), ResetReason::MouseClick));

  for (std::uint16_t key : {std::uint16_t(0), std::uint16_t(0x0C), std::uint16_t(0x5D),
                            std::uint16_t(0x90), std::uint16_t(0xFF)}) {
    REQUIRE(resets(press(key), ResetReason::Shortcut));
  }
}

TEST_CASE("classify: injected input", "[classify][privacy]") {
  for (std::uint16_t key : {vk::A, vk::Back, vk::LShift, vk::Packet}) {
    REQUIRE(resets(press(key, {}, Origin::OtherProgram), ResetReason::InjectedInput));
    REQUIRE(press(key, {}, Origin::Self).type == KeyAction::Ignore);
  }
  REQUIRE(resets(press(vk::Packet), ResetReason::InjectedInput));

  InputEvent click;
  click.kind = EventKind::MouseDown;
  click.origin = Origin::OtherProgram;
  REQUIRE(resets(classify(click, {}), ResetReason::InjectedInput));
  click.origin = Origin::Self;
  REQUIRE(classify(click, {}).type == KeyAction::Ignore);
}

TEST_CASE("watchdog", "[watchdog]") {
  HookWatchdog w(1000);

  SECTION("matching times or an idle system do not trigger") {
    for (int i = 0; i < 5; ++i) REQUIRE_FALSE(w.check(5000, 5000));
    for (int i = 0; i < 5; ++i) REQUIRE_FALSE(w.check(5000, 90000));
    for (int i = 0; i < 5; ++i) REQUIRE_FALSE(w.check(6000, 5000));  // at threshold
  }

  SECTION("behind on two checks in a row triggers, then starts over") {
    REQUIRE_FALSE(w.check(9000, 5000));
    REQUIRE(w.check(9500, 5000));
    REQUIRE_FALSE(w.check(9600, 5000));
  }

  SECTION("catching up in between resets the count") {
    REQUIRE_FALSE(w.check(9000, 5000));
    REQUIRE_FALSE(w.check(9100, 9100));
    REQUIRE_FALSE(w.check(20000, 9100));
  }

  SECTION("the tick counter wrapping around") {
    // The hook event is slightly newer than the input, across the wrap.
    for (int i = 0; i < 3; ++i) REQUIRE_FALSE(w.check(0xFFFFFFF0u, 0x00000010u));
    // The system really is ahead, across the wrap.
    REQUIRE_FALSE(w.check(0x00002000u, 0xFFFFFF00u));
    REQUIRE(w.check(0x00002000u, 0xFFFFFF00u));
  }
}
