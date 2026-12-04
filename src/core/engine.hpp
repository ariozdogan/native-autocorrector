// Pure core: one iteration of the worker loop. Owns no thread.
#pragma once

#include <cstdint>
#include <optional>

#include "event_processor.hpp"
#include "hook_watchdog.hpp"
#include "interfaces.hpp"
#include "spsc_queue.hpp"

namespace textlib::core {

using InputQueue = SpscQueue<InputEvent, 1024>;

class Engine {
 public:
  static constexpr std::uint32_t kCheckIntervalMs = 1000;
  static constexpr std::uint32_t kFirstBackoffMs = 2000;
  static constexpr std::uint32_t kMaxBackoffMs = 60000;

  // The references must outlive the engine.
  Engine(EventProcessor& processor, InputQueue& queue, SystemState& system,
         HookControl& hooks);

  // Drains the queue, then runs the watchdog if it is due. `now_ms` is a
  // wrapping millisecond tick count.
  void step(std::uint32_t now_ms, Notifications& out);

  // Processes everything queued.
  void drain(Notifications& out);

  std::uint64_t reinstalls() const;

 private:
  void watch(std::uint32_t now_ms, Notifications& out);

  EventProcessor& processor_;
  InputQueue& queue_;
  SystemState& system_;
  HookControl& hooks_;
  HookWatchdog watchdog_;
  std::optional<std::uint32_t> last_check_ms_;
  std::uint32_t reinstalled_at_ms_ = 0;
  std::uint32_t hook_time_after_reinstall_ = 0;
  std::uint32_t backoff_ms_ = 0;  // 0: may reinstall at once
  std::uint64_t reinstalls_ = 0;
};

}  // namespace textlib::core
