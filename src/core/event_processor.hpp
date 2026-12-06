// Pure core: turns queued events into buffer changes and notifications.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <textlib/textlib.hpp>

#include "capture_gate.hpp"
#include "interfaces.hpp"
#include "modifiers.hpp"
#include "text_buffer.hpp"

namespace textlib::core {

// A pending Listener call. Collected rather than called directly, so the caller
// can deliver it without holding locks. Holds typed text: move-only, zeroes.
struct Notification {
  enum class Type { Text, Reset };

  Notification() = default;
  ~Notification();
  Notification(Notification&& other) noexcept;
  Notification& operator=(Notification&& other) noexcept;
  Notification(const Notification&) = delete;
  Notification& operator=(const Notification&) = delete;

  void wipe() noexcept;  // zeroes the strings, keeping their lengths

  Type type = Type::Text;
  ResetReason reason = ResetReason::Manual;  // for Reset
  std::u32string appended;                   // for Text; empty after backspace
  std::u32string buffer;                     // for Text
  std::uint64_t version = 0;
};

using Notifications = std::vector<Notification>;

struct ProcessorStats {
  std::uint64_t events = 0;     // key and mouse events seen
  std::uint64_t text_keys = 0;  // while not paused
  std::uint64_t backspaces = 0;
  std::uint64_t resets = 0;     // reset notifications produced
};

// Not thread-safe; the owner serialises access.
//
// While paused, text and routine resets produce no notifications. The start of a
// denylist or password pause, and a session lock, are always reported.
class EventProcessor {
 public:
  struct Config {
    std::size_t max_buffer = 256;
    bool skip_password_fields = true;
  };

  // The references must outlive the processor.
  EventProcessor(Config config, const ProcessDenylist& denylist,
                 ForegroundProcess& processes, FocusProbe& focus,
                 KeyTranslator& translator, SystemState& system, FieldProbe& fields);

  // Reads modifiers, lock state and focus. Call once before the first event.
  void initialize(Notifications& out);
  void process(const InputEvent& event, Notifications& out);
  // The queue overflowed or the hooks were reinstalled.
  void events_lost(Notifications& out);
  // Rechecks the foreground window now, without waiting for an event.
  void refresh_focus(Notifications& out);
  // Asks about the focused field, unless capture is paused anyway or password
  // fields are not skipped. Done for every captured key, and before an edit.
  void check_field(Notifications& out);

  void pause(Notifications& out);
  void resume();
  void clear(ResetReason reason, Notifications& out);
  void denylist_changed(Notifications& out);

  PlanResult plan(const Edit& edit) const;
  Status commit(const EditPlan& plan);

  const TextBuffer& buffer() const;
  bool paused() const;
  bool locked() const;
  const ProcessorStats& stats() const;

 private:
  void check_focus(WindowId window, Notifications& out);
  void report_reset(ResetReason reason, Notifications& out);
  void report_text(std::u32string_view appended, Notifications& out);
  void handle_key(const InputEvent& event, Notifications& out);
  // If a dead key is pending, consumes it, resets and returns true.
  bool finish_dead_key(Notifications& out);
  void reset_unsupported(Notifications& out);

  Config config_;
  ForegroundProcess& processes_;
  FocusProbe& focus_probe_;
  KeyTranslator& translator_;
  SystemState& system_;
  FieldProbe& fields_;
  TextBuffer buffer_;
  CaptureGate gate_;
  ModifierTracker modifiers_;
  std::optional<std::pair<WindowId, WindowId>> focus_;  // window, control
  bool locked_ = false;
  bool dead_key_pending_ = false;
  ProcessorStats stats_;
};

}  // namespace textlib::core
