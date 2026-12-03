#include "capture_gate.hpp"

#include <utility>

namespace textlib::core {

CaptureGate::CaptureGate(TextBuffer& buffer, const ProcessDenylist& denylist)
    : buffer_(buffer), denylist_(denylist) {}

std::optional<ResetReason> CaptureGate::focus_changed(
    std::optional<std::u32string> process) {
  process_ = std::move(process);
  const bool now = is_denied_process();
  if (now && denied_ == true) return std::nullopt;  // already empty
  denied_ = now;
  buffer_.clear();
  return now ? ResetReason::DeniedProcess : ResetReason::FocusChange;
}

std::optional<ResetReason> CaptureGate::denylist_changed() {
  if (!denied_) return std::nullopt;  // no focus reported yet
  const bool now = is_denied_process();
  if (now == *denied_) return std::nullopt;
  denied_ = now;
  buffer_.clear();
  if (now) return ResetReason::DeniedProcess;
  return std::nullopt;
}

bool CaptureGate::denied() const { return denied_.value_or(true); }

Status CaptureGate::append(std::u32string_view text) {
  if (denied()) return {ErrorCode::Paused};
  return buffer_.append(text);
}

Status CaptureGate::backspace() {
  if (denied()) return {ErrorCode::Paused};
  const Status status = buffer_.backspace();
  // The user's key may have changed text the buffer never saw.
  if (!status.ok()) buffer_.invalidate();
  return status;
}

Status CaptureGate::check_edit(std::uint64_t planned_against) const {
  if (denied()) return {ErrorCode::Paused};
  return buffer_.check_version(planned_against);
}

bool CaptureGate::is_denied_process() const {
  // Fail closed: an unknown process is denied.
  return !process_ || process_->empty() || denylist_.contains(*process_);
}

}  // namespace textlib::core
