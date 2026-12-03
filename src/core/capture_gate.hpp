// Pure core: decides whether keystrokes may reach the buffer.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <textlib/textlib.hpp>

#include "edit_planner.hpp"
#include "text_buffer.hpp"

namespace textlib::core {

// All keystroke input goes through here. Capture is paused while any of these
// holds: the focused process is denied (listed, unknown or not yet reported), a
// password field has focus, or the user paused manually.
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

  bool denied() const;  // by the denylist only
  bool paused() const;  // for any reason

  // Clears the buffer and pauses until focus_changed().
  void password_field_focused();
  void pause();   // manual; clears the buffer
  void resume();  // lifts only the manual pause
  // Clears the buffer. PasswordField also pauses, as above.
  void reset(ResetReason reason);

  Status append(std::u32string_view text);  // Paused while paused
  // Paused while paused. A failed backspace also invalidates the buffer.
  Status backspace();
  Status check_edit(std::uint64_t planned_against) const;  // Paused or StaleEdit
  // plan_edit() and commit_plan(), returning Paused while paused.
  PlanResult plan(const Edit& edit) const;
  Status commit(const EditPlan& plan);

 private:
  bool is_denied_process() const;

  TextBuffer& buffer_;
  const ProcessDenylist& denylist_;
  std::optional<std::u32string> process_;
  std::optional<bool> denied_;  // nullopt until the first focus_changed()
  bool password_pause_ = false;
  bool manual_pause_ = false;
};

}  // namespace textlib::core
