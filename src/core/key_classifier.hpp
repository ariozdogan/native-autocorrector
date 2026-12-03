// Pure core: what an input event means for the buffer.
#pragma once

#include <textlib/textlib.hpp>

#include "input_event.hpp"
#include "modifiers.hpp"

namespace textlib::core {

struct KeyAction {
  enum Type { Ignore, Text, Backspace, Reset };
  Type type = Ignore;
  ResetReason reason = ResetReason::Manual;  // meaningful only for Reset
};

// `modifiers` is the state after the tracker has seen `event`. Unlisted keys
// reset. A Text key may still produce no text (e.g. Ctrl+Alt shortcuts); key
// translation has to reset in that case.
KeyAction classify(const InputEvent& event, const ModifierState& modifiers);

}  // namespace textlib::core
