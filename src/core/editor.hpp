// Pure core: applies one edit to the focused program. Owns no thread.
#pragma once

#include <cstddef>
#include <cstdint>

#include <textlib/textlib.hpp>

#include "engine.hpp"
#include "event_processor.hpp"
#include "interfaces.hpp"

namespace textlib::core {

// The caller must hold whatever serialises access to the engine and processor
// for the whole of apply(), which consumes the queue.
//
// The user's keys are held from just before the edit is sent until just after:
// those that got in first are included in it, later ones are replayed behind it.
//
// Results: Ok; Paused, StaleEdit, InvalidEdit, EditTooLong or KeysHeld with
// nothing sent; Interrupted if a click, focus change or the like got in ahead of
// the edit, or holding had to end early; InjectionFailed if input was refused or
// never seen to arrive. The last two reset the buffer.
//
// The mouse is not held, so interference is still possible, and only detected.
class Editor {
 public:
  struct Config {
    std::size_t max_backspaces = 64;
    std::uint32_t timeout_ms = 500;
    // The keys are held only briefly. If preparing the edit takes this long once
    // they are, it is abandoned.
    std::uint32_t hold_budget_ms = 150;
  };

  // The references must outlive the editor.
  Editor(Config config, Engine& engine, EventProcessor& processor, InputQueue& queue,
         SystemState& system, Injector& injector);

  Status apply(const Edit& edit, Notifications& out);

 private:
  // Refusals that send nothing. Fills `planned`.
  Status check(const Edit& edit, PlanResult& planned) const;
  Status wait_until_holding(std::uint8_t id, Notifications& out);
  Status wait_until_typed(std::uint8_t id, Notifications& out);

  struct Arrival {
    bool arrived = false;  // false: timed out, or events were lost
    bool lost = false;     // events were lost or holding ended early
    bool touched = false;  // input or a change that could have moved the text
  };
  // Processes events into `seen` until the `wanted` marker of edit `id`.
  Arrival await(EventKind wanted, std::uint8_t id, Notifications& seen);
  void abandon(Notifications& out);

  Config config_;
  Engine& engine_;
  EventProcessor& processor_;
  InputQueue& queue_;
  SystemState& system_;
  Injector& injector_;
  std::uint8_t next_id_ = 0;
};

}  // namespace textlib::core
