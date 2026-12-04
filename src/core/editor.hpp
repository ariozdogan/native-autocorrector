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
// Results: Ok; Paused, StaleEdit, InvalidEdit, EditTooLong or KeysHeld with
// nothing sent; Interrupted if the user's input or a focus change got in first;
// InjectionFailed if the input was refused or never seen to arrive. The last two
// reset the buffer.
//
// Detects interference but cannot prevent it: input arriving between the last
// check and the send lands before the edit.
class Editor {
 public:
  struct Config {
    std::size_t max_backspaces = 64;
    std::uint32_t timeout_ms = 500;
  };

  // The references must outlive the editor.
  Editor(Config config, Engine& engine, EventProcessor& processor, InputQueue& queue,
         SystemState& system, Injector& injector);

  Status apply(const Edit& edit, Notifications& out);

 private:
  Status await(std::uint8_t id, Notifications& out);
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
