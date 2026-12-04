#include "lock_state.hpp"

namespace textlib::core {

std::optional<EventKind> LockState::set_session_locked(bool value) {
  return change(session_locked_, value);
}

std::optional<EventKind> LockState::set_asleep(bool value) {
  return change(asleep_, value);
}

bool LockState::locked() const { return session_locked_ || asleep_; }

std::optional<EventKind> LockState::change(bool& flag, bool value) {
  const bool before = locked();
  flag = value;
  if (locked() == before) return std::nullopt;
  return before ? EventKind::SessionUnlocked : EventKind::SessionLocked;
}

}  // namespace textlib::core
