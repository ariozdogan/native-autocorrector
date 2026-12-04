// Pure core: combines session lock and sleep into one locked state.
#pragma once

#include <optional>

#include "input_event.hpp"

namespace textlib::core {

// Sleep counts as a lock. Unlocked only when the session is unlocked and the
// machine is awake.
class LockState {
 public:
  // Each returns SessionLocked or SessionUnlocked if the combined state changed.
  std::optional<EventKind> set_session_locked(bool value);
  std::optional<EventKind> set_asleep(bool value);
  bool locked() const;

 private:
  std::optional<EventKind> change(bool& flag, bool value);

  bool session_locked_ = false;
  bool asleep_ = false;
};

}  // namespace textlib::core
