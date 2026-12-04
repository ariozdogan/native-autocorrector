#include "modifiers.hpp"

namespace textlib::core {

void ModifierTracker::update(const InputEvent& event) {
  if (event.origin == Origin::Self) return;
  if (event.kind != EventKind::KeyDown && event.kind != EventKind::KeyUp) return;
  const bool down = event.kind == EventKind::KeyDown;
  // Hooks report left/right codes; the generic ones can arrive when injected.
  constexpr std::uint16_t right_shift_scan = 0x36;

  switch (event.vk) {
    case vk::LShift: state_.left_shift = down; break;
    case vk::RShift: state_.right_shift = down; break;
    case vk::Shift:
      (event.scan == right_shift_scan ? state_.right_shift : state_.left_shift) = down;
      break;
    case vk::LControl: state_.left_ctrl = down; break;
    case vk::RControl: state_.right_ctrl = down; break;
    case vk::Control: (event.extended ? state_.right_ctrl : state_.left_ctrl) = down; break;
    case vk::LMenu: state_.left_alt = down; break;
    case vk::RMenu: state_.right_alt = down; break;
    case vk::Menu: (event.extended ? state_.right_alt : state_.left_alt) = down; break;
    case vk::LWin: state_.left_win = down; break;
    case vk::RWin: state_.right_win = down; break;
    case vk::Capital:
      if (down && !caps_held_) state_.caps_lock = !state_.caps_lock;
      caps_held_ = down;
      break;
    default: break;
  }
}

void ModifierTracker::resync(const ModifierState& state) {
  state_ = state;
  caps_held_ = false;
}

ModifierState ModifierTracker::state() const { return state_; }

}  // namespace textlib::core
