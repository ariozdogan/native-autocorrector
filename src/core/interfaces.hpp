// What the core needs from a platform backend. No Win32 here.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "input_event.hpp"
#include "key_sequence.hpp"
#include "modifiers.hpp"

namespace textlib::core {

using WindowId = std::uintptr_t;  // opaque; 0 means none

class ForegroundProcess {
 public:
  virtual ~ForegroundProcess() = default;
  // File name (or full path) of the process owning `window`; nullopt if unknown.
  virtual std::optional<std::u32string> process_name(WindowId window) = 0;
};

class FocusProbe {
 public:
  virtual ~FocusProbe() = default;
  virtual WindowId foreground() = 0;
  virtual WindowId focused_control(WindowId window) = 0;
  virtual bool is_password(WindowId control) = 0;
};

enum class FieldKind {
  Password,
  Other,
  Unknown,  // no answer: treated as carefully as a password
};

// Asks the program with focus about the field being typed in. May take a while,
// but must give up and say Unknown rather than block for long.
class FieldProbe {
 public:
  virtual ~FieldProbe() = default;
  virtual FieldKind focused_field() = 0;
};

// What a key produced. Holds typed text.
struct Translation {
  enum class Kind {
    Text,         // `text` was typed
    DeadKey,      // an accent waiting to combine with the next key
    Unsupported,  // nothing usable, so the buffer cannot be trusted
  };
  Kind kind = Kind::Unsupported;
  std::u32string text;  // only for Text
};

class KeyTranslator {
 public:
  virtual ~KeyTranslator() = default;
  virtual Translation translate(const InputEvent& event,
                                const ModifierState& modifiers) = 0;
};

class SystemState {
 public:
  virtual ~SystemState() = default;
  virtual ModifierState modifiers() = 0;
  virtual bool session_locked() = 0;
  virtual std::uint32_t last_input_ms() = 0;
};

class HookControl {
 public:
  virtual ~HookControl() = default;
  virtual std::uint32_t last_hook_event_ms() = 0;
  // Afterwards last_hook_event_ms() reports the time of reinstalling.
  virtual void reinstall() = 0;
};

class Injector {
 public:
  virtual ~Injector() = default;
  // Asks for the user's keys to be held. An EditStarted event with `edit_id` is
  // queued once they are; keys queued before it reached the program.
  virtual void begin_hold(std::uint8_t edit_id) = 0;
  // Replays held keys and stops holding. Does not wait.
  virtual void release_hold(std::uint8_t edit_id) = 0;
  // Sends all strokes as one batch, so no other input can land inside it. The
  // stroke marked `last` carries `edit_id`, and an EditDone event with that
  // number is queued when it arrives. False if not every stroke was accepted.
  virtual bool send(std::span<const KeyStroke> strokes, std::uint8_t edit_id) = 0;
  // Returns when a marker event may have been queued, or after `timeout_ms`.
  virtual void wait_for_input(std::uint32_t timeout_ms) = 0;
  virtual std::uint32_t now_ms() = 0;  // wrapping tick count
};

}  // namespace textlib::core
