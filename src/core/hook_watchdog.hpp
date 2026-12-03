// Pure core: notices that Windows has silently removed the hooks.
//
// Heuristic: the system saw input well after the last event our hooks saw. If
// only one hook is removed while the other still receives events, this may not
// notice. Input the hooks cannot see (elevated windows) can trigger it falsely.
#pragma once

#include <cstdint>

namespace textlib::core {

class HookWatchdog {
 public:
  explicit HookWatchdog(std::uint32_t threshold_ms = 1000);

  // Call periodically with millisecond tick counts (they may wrap). True when
  // the hooks should be reinstalled: behind on two checks in a row. After
  // reinstalling, the caller should treat "now" as the last hook event.
  bool check(std::uint32_t last_system_input_ms, std::uint32_t last_hook_event_ms);

 private:
  std::uint32_t threshold_ms_;
  bool was_behind_ = false;
};

}  // namespace textlib::core
