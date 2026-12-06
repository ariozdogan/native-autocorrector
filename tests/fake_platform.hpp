// Fake platform for processor and engine tests. All text is synthetic.
#pragma once

#include <map>
#include <optional>
#include <set>
#include <string>

#include "core/event_processor.hpp"
#include "core/interfaces.hpp"

namespace testsupport {

using namespace textlib::core;
using textlib::ResetReason;

constexpr WindowId kEditor = 10, kOther = 20, kTerminal = 30;

struct FakePlatform : ForegroundProcess, FocusProbe, KeyTranslator, SystemState,
                      HookControl, FieldProbe {
  std::map<WindowId, std::u32string> names{
      {kEditor, U"notepad.exe"}, {kOther, U"wordpad.exe"}, {kTerminal, U"cmd.exe"}};
  WindowId current = kEditor;
  std::map<WindowId, WindowId> controls;  // default: control == window
  std::set<WindowId> passwords;
  int password_checks = 0;
  Translation next{Translation::Kind::Text, U"a"};
  int translations = 0;
  ModifierState held;
  bool locked_now = false;
  std::uint32_t input_ms = 0;
  std::uint32_t hook_ms = 0;
  std::uint32_t now = 0;  // used by reinstall()
  int reinstall_calls = 0;

  std::optional<std::u32string> process_name(WindowId w) override {
    const auto it = names.find(w);
    if (it == names.end()) return std::nullopt;
    return it->second;
  }
  WindowId foreground() override { return current; }
  WindowId focused_control(WindowId w) override {
    const auto it = controls.find(w);
    return it == controls.end() ? w : it->second;
  }
  bool is_password(WindowId c) override {
    ++password_checks;
    return passwords.count(c) != 0;
  }
  Translation translate(const InputEvent&, const ModifierState&) override {
    ++translations;
    return next;
  }
  ModifierState modifiers() override { return held; }
  bool session_locked() override { return locked_now; }
  std::uint32_t last_input_ms() override { return input_ms; }
  FieldKind field = FieldKind::Other;
  int field_questions = 0;
  FieldKind focused_field() override {
    ++field_questions;
    return field;
  }
  std::uint32_t last_hook_event_ms() override { return hook_ms; }
  void reinstall() override {
    ++reinstall_calls;
    hook_ms = now;
  }
};

inline InputEvent key(std::uint16_t code, WindowId window = kEditor,
                      EventKind kind = EventKind::KeyDown) {
  InputEvent e;
  e.kind = kind;
  e.vk = code;
  e.window = window;
  return e;
}

inline InputEvent of_kind(EventKind kind, WindowId window = kEditor) {
  return key(0, window, kind);
}

struct Rig {
  FakePlatform platform;
  textlib::ProcessDenylist list;
  EventProcessor processor;
  Notifications out;

  explicit Rig(EventProcessor::Config config = {})
      : processor(config, with_cmd(list), platform, platform, platform, platform,
                  platform) {
    processor.initialize(out);
    out.clear();
  }

  void send(const InputEvent& e) {
    out.clear();
    processor.process(e, out);
  }
  void type(std::u32string text, WindowId window = kEditor) {
    platform.next = {Translation::Kind::Text, std::move(text)};
    send(key(vk::A, window));
  }
  // Presses a text key that translates to `kind`.
  void press(Translation::Kind kind) {
    platform.next = {kind, {}};
    send(key(vk::A));
  }
  bool buffer_is(std::u32string_view expected) const {
    return processor.buffer().view() == expected;
  }
  bool one_reset(ResetReason reason) const {
    return out.size() == 1 && out[0].type == Notification::Type::Reset &&
           out[0].reason == reason && out[0].version == processor.buffer().version();
  }
  bool one_text(std::u32string_view appended, std::u32string_view buffer) const {
    return out.size() == 1 && out[0].type == Notification::Type::Text &&
           out[0].appended == appended && out[0].buffer == buffer &&
           out[0].version == processor.buffer().version();
  }

 private:
  static const textlib::ProcessDenylist& with_cmd(textlib::ProcessDenylist& l) {
    l.add(U"cmd.exe");
    return l;
  }
};

}  // namespace testsupport
