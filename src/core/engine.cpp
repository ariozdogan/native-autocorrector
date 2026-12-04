#include "engine.hpp"

#include <algorithm>

namespace textlib::core {

Engine::Engine(EventProcessor& processor, InputQueue& queue, SystemState& system,
               HookControl& hooks)
    : processor_(processor), queue_(queue), system_(system), hooks_(hooks) {}

void Engine::step(std::uint32_t now_ms, Notifications& out) {
  drain(out);
  watch(now_ms, out);
}

std::uint64_t Engine::reinstalls() const { return reinstalls_; }

void Engine::drain(Notifications& out) {
  for (;;) {
    if (queue_.discard_if_lost()) {
      processor_.events_lost(out);
      continue;
    }
    InputEvent event;
    if (!queue_.pop(event)) return;
    processor_.process(event, out);
    event = {};
  }
}

void Engine::watch(std::uint32_t now_ms, Notifications& out) {
  // Unsigned differences, so the tick count may wrap.
  if (last_check_ms_ && now_ms - *last_check_ms_ < kCheckIntervalMs) return;
  last_check_ms_ = now_ms;

  // Input on the lock screen never reaches the hooks.
  if (processor_.locked()) {
    watchdog_ = HookWatchdog{};
    return;
  }

  const auto hook_time = hooks_.last_hook_event_ms();
  if (backoff_ms_ != 0 && hook_time != hook_time_after_reinstall_)
    backoff_ms_ = 0;  // the hooks delivered something, so they work

  if (!watchdog_.check(system_.last_input_ms(), hook_time)) return;
  if (backoff_ms_ != 0 && now_ms - reinstalled_at_ms_ < backoff_ms_) return;

  hooks_.reinstall();
  ++reinstalls_;
  reinstalled_at_ms_ = now_ms;
  hook_time_after_reinstall_ = hooks_.last_hook_event_ms();
  backoff_ms_ =
      backoff_ms_ == 0 ? kFirstBackoffMs : std::min(backoff_ms_ * 2, kMaxBackoffMs);
  processor_.events_lost(out);
}

}  // namespace textlib::core
