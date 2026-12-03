// Pure core: decides whether keystrokes may reach the buffer.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <textlib/textlib.hpp>

#include "text_buffer.hpp"

namespace textlib::core {

// Capture is denied while the focused process is on the denylist, is unknown, or
// has not been reported yet. All keystroke input goes through here.
class CaptureGate {
 public:
  // Both must outlive the gate.
  CaptureGate(TextBuffer& buffer, const ProcessDenylist& denylist);

  // Focus moved. Returns the reset to report: DeniedProcess on entering a denied
  // process, FocusChange on focusing an allowed one, nullopt while staying denied.
  std::optional<ResetReason> focus_changed(std::optional<std::u32string> process);

  // The denylist was edited: re-check the focused process. Returns DeniedProcess
  // if it just became denied.
  std::optional<ResetReason> denylist_changed();

  bool denied() const;

  Status append(std::u32string_view text);  // Paused while denied
  // Paused while denied. A failed backspace also invalidates the buffer.
  Status backspace();
  Status check_edit(std::uint64_t planned_against) const;  // Paused or StaleEdit

 private:
  bool is_denied_process() const;

  TextBuffer& buffer_;
  const ProcessDenylist& denylist_;
  std::optional<std::u32string> process_;
  std::optional<bool> denied_;  // nullopt until the first focus_changed()
};

}  // namespace textlib::core
