// What the core needs from a platform backend. No Win32 here.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "input_event.hpp"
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

class KeyTranslator {
 public:
  virtual ~KeyTranslator() = default;
  // Empty: no text yet (e.g. a dead key). nullopt: the key produces no text, so
  // the buffer must be reset.
  virtual std::optional<std::u32string> translate(const InputEvent& event,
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

}  // namespace textlib::core
