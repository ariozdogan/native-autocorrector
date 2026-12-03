#include "hook_watchdog.hpp"

namespace textlib::core {

HookWatchdog::HookWatchdog(std::uint32_t threshold_ms) : threshold_ms_(threshold_ms) {}

bool HookWatchdog::check(std::uint32_t last_system_input_ms,
                         std::uint32_t last_hook_event_ms) {
  // Signed difference of unsigned ticks, so wrap-around works.
  const auto lag = static_cast<std::int32_t>(last_system_input_ms - last_hook_event_ms);
  const bool behind = lag > 0 && static_cast<std::uint32_t>(lag) > threshold_ms_;
  const bool reinstall = behind && was_behind_;
  was_behind_ = behind && !reinstall;
  return reinstall;
}

}  // namespace textlib::core
