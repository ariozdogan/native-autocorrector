// Pure core: modifier keys, tracked from the event stream.
#pragma once

#include "input_event.hpp"

namespace textlib::core {

struct ModifierState {
  bool left_shift = false, right_shift = false;
  bool left_ctrl = false, right_ctrl = false;
  bool left_alt = false, right_alt = false;
  bool left_win = false, right_win = false;
  bool caps_lock = false;  // toggle state

  bool shift() const { return left_shift || right_shift; }
  bool ctrl() const { return left_ctrl || right_ctrl; }
  bool alt() const { return left_alt || right_alt; }
  bool win() const { return left_win || right_win; }
};

class ModifierTracker {
 public:
  // Keys injected by other programs count (a remapper may hold Ctrl); our own
  // injected keys do not.
  void update(const InputEvent& event);
  // Replaces the state, e.g. after events were lost.
  void resync(const ModifierState& state);
  ModifierState state() const;

 private:
  ModifierState state_;
  bool caps_held_ = false;
};

}  // namespace textlib::core
