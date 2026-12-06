#include "capture_gate.hpp"

#include <utility>

namespace textlib::core {

CaptureGate::CaptureGate(TextBuffer& buffer, const ProcessDenylist& denylist)
    : buffer_(buffer), denylist_(denylist) {}

std::optional<ResetReason> CaptureGate::focus_changed(
    std::optional<std::u32string> process) {
  password_pause_ = false;  // lasts until focus moves
  field_ = FieldKind::Other;  // to be asked about again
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

bool CaptureGate::paused() const {
  return paused_apart_from_field() || field_ != FieldKind::Other;
}

bool CaptureGate::paused_apart_from_field() const {
  return denied() || password_pause_ || manual_pause_;
}

std::optional<ResetReason> CaptureGate::field_checked(FieldKind kind) {
  if (kind == field_) return std::nullopt;
  field_ = kind;
  if (kind == FieldKind::Other) return std::nullopt;  // the buffer is still empty
  buffer_.clear();
  return kind == FieldKind::Password ? ResetReason::PasswordField
                                     : ResetReason::UnverifiedField;
}

void CaptureGate::password_field_focused() {
  password_pause_ = true;
  buffer_.clear();
}

void CaptureGate::pause() {
  manual_pause_ = true;
  buffer_.clear();
}

void CaptureGate::resume() {
  if (!manual_pause_) return;
  manual_pause_ = false;
  buffer_.clear();
}

void CaptureGate::reset(ResetReason reason) {
  if (reason == ResetReason::PasswordField) password_pause_ = true;
  buffer_.clear();
}

Status CaptureGate::append(std::u32string_view text) {
  if (paused()) return {ErrorCode::Paused};
  return buffer_.append(text);
}

Status CaptureGate::backspace() {
  if (paused()) return {ErrorCode::Paused};
  const Status status = buffer_.backspace();
  // The user's key may have changed text the buffer never saw.
  if (!status.ok()) buffer_.invalidate();
  return status;
}

Status CaptureGate::check_edit(std::uint64_t planned_against) const {
  if (paused()) return {ErrorCode::Paused};
  return buffer_.check_unchanged_since(planned_against);
}

PlanResult CaptureGate::plan(const Edit& edit) const {
  if (paused()) {
    PlanResult result;
    result.status = {ErrorCode::Paused};
    return result;
  }
  return plan_edit(buffer_, edit);
}

Status CaptureGate::commit(const EditPlan& plan) {
  if (paused()) return {ErrorCode::Paused};
  return commit_plan(buffer_, plan);
}

bool CaptureGate::is_denied_process() const {
  // Fail closed: an unknown process is denied.
  return !process_ || process_->empty() || denylist_.contains(*process_);
}

}  // namespace textlib::core
