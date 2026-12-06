#include "event_processor.hpp"

#include "key_classifier.hpp"
#include "secure_wipe.hpp"

namespace textlib::core {

Notification::~Notification() { wipe(); }

Notification::Notification(Notification&& other) noexcept
    : type(other.type),
      reason(other.reason),
      appended(std::move(other.appended)),
      buffer(std::move(other.buffer)),
      version(other.version) {
  other.wipe();  // short strings are copied by a move, not transferred
}

Notification& Notification::operator=(Notification&& other) noexcept {
  if (this != &other) {
    wipe();
    type = other.type;
    reason = other.reason;
    appended = std::move(other.appended);
    buffer = std::move(other.buffer);
    version = other.version;
    other.wipe();
  }
  return *this;
}

void Notification::wipe() noexcept {
  secure_wipe(appended);
  secure_wipe(buffer);
}

EventProcessor::EventProcessor(Config config, const ProcessDenylist& denylist,
                               ForegroundProcess& processes, FocusProbe& focus,
                               KeyTranslator& translator, SystemState& system,
                               FieldProbe& fields)
    : config_(config),
      processes_(processes),
      focus_probe_(focus),
      translator_(translator),
      system_(system),
      fields_(fields),
      buffer_(config.max_buffer),
      gate_(buffer_, denylist) {}

void EventProcessor::initialize(Notifications& out) {
  modifiers_.resync(system_.modifiers());
  locked_ = system_.session_locked();
  focus_.reset();
  if (!locked_) check_focus(focus_probe_.foreground(), out);
}

void EventProcessor::process(const InputEvent& event, Notifications& out) {
  switch (event.kind) {
    case EventKind::EditStarted:  // meant for an Editor; late ones are meaningless
    case EventKind::HoldBroken:
    case EventKind::EditDone:
      return;
    case EventKind::SessionLocked:
      if (locked_) return;
      locked_ = true;
      gate_.reset(ResetReason::SessionLock);
      report_reset(ResetReason::SessionLock, out);
      return;
    case EventKind::SessionUnlocked:
      if (!locked_) return;
      locked_ = false;
      modifiers_.resync(system_.modifiers());
      focus_.reset();
      check_focus(focus_probe_.foreground(), out);
      return;
    case EventKind::FocusChanged:
      if (!locked_) check_focus(event.window, out);
      return;
    case EventKind::KeyDown:
    case EventKind::KeyUp:
    case EventKind::MouseDown:
      ++stats_.events;
      if (!locked_) handle_key(event, out);
      return;
  }
}

void EventProcessor::handle_key(const InputEvent& event, Notifications& out) {
  // Checked on every key press, because focus notifications can arrive late.
  if (event.kind == EventKind::KeyDown && event.origin != Origin::Self)
    check_focus(event.window, out);

  modifiers_.update(event);
  const KeyAction action = classify(event, modifiers_.state());
  switch (action.type) {
    case KeyAction::Ignore:
      return;
    case KeyAction::Reset:
      gate_.reset(action.reason);
      if (!paused()) report_reset(action.reason, out);
      return;
    case KeyAction::Backspace:
      // Asked on every key, since focus can move within one window unseen.
      check_field(out);
      if (paused()) return;
      if (finish_dead_key(out)) return;
      ++stats_.backspaces;
      gate_.backspace();  // invalidates the buffer itself if it was empty
      report_text({}, out);
      return;
    case KeyAction::Text: {
      check_field(out);
      if (paused()) return;  // never translate keys while paused
      ++stats_.text_keys;
      // Not translated: what the dead key combines with this is unknown.
      if (finish_dead_key(out)) return;
      auto translated = translator_.translate(event, modifiers_.state());
      if (translated.kind != Translation::Kind::Text) {
        dead_key_pending_ = translated.kind == Translation::Kind::DeadKey;
        reset_unsupported(out);
      } else {
        // A full buffer drops its oldest text, which is still ordinary typing.
        gate_.append(translated.text);
        report_text(translated.text, out);
      }
      secure_wipe(translated.text);
      return;
    }
  }
}

bool EventProcessor::finish_dead_key(Notifications& out) {
  if (!dead_key_pending_) return false;
  dead_key_pending_ = false;
  reset_unsupported(out);
  return true;
}

void EventProcessor::reset_unsupported(Notifications& out) {
  gate_.reset(ResetReason::UnsupportedInput);
  report_reset(ResetReason::UnsupportedInput, out);
}

void EventProcessor::events_lost(Notifications& out) {
  modifiers_.resync(system_.modifiers());
  locked_ = system_.session_locked();
  gate_.reset(ResetReason::EventsLost);
  if (!gate_.paused()) report_reset(ResetReason::EventsLost, out);
  // Only acts if the focus moved while events were being lost.
  if (!locked_) check_focus(focus_probe_.foreground(), out);
}

void EventProcessor::refresh_focus(Notifications& out) {
  if (!locked_) check_focus(focus_probe_.foreground(), out);
}

void EventProcessor::check_field(Notifications& out) {
  if (!config_.skip_password_fields || locked_ || gate_.paused_apart_from_field()) return;
  if (const auto reason = gate_.field_checked(fields_.focused_field()))
    report_reset(*reason, out);
}

void EventProcessor::pause(Notifications& out) {
  gate_.pause();
  report_reset(ResetReason::Manual, out);
}

void EventProcessor::resume() { gate_.resume(); }

void EventProcessor::clear(ResetReason reason, Notifications& out) {
  gate_.reset(reason);
  report_reset(reason, out);
}

void EventProcessor::denylist_changed(Notifications& out) {
  if (const auto reason = gate_.denylist_changed()) report_reset(*reason, out);
}

PlanResult EventProcessor::plan(const Edit& edit) const {
  if (locked_) {
    PlanResult result;
    result.status = {ErrorCode::Paused};
    return result;
  }
  return gate_.plan(edit);
}

Status EventProcessor::commit(const EditPlan& plan) {
  if (locked_) return {ErrorCode::Paused};
  return gate_.commit(plan);
}

const TextBuffer& EventProcessor::buffer() const { return buffer_; }
bool EventProcessor::paused() const { return locked_ || gate_.paused(); }
bool EventProcessor::locked() const { return locked_; }
const ProcessorStats& EventProcessor::stats() const { return stats_; }

void EventProcessor::check_focus(WindowId window, Notifications& out) {
  const std::pair<WindowId, WindowId> now{window, focus_probe_.focused_control(window)};
  if (focus_ == now) return;
  focus_ = now;

  const auto reason = gate_.focus_changed(processes_.process_name(window));
  // Probed even when denied: the denylist can change while focus stays here.
  const bool password =
      config_.skip_password_fields && focus_probe_.is_password(now.second);
  if (password) gate_.password_field_focused();

  if (reason == ResetReason::DeniedProcess)
    report_reset(ResetReason::DeniedProcess, out);
  else if (password && !gate_.denied())
    report_reset(ResetReason::PasswordField, out);
  else if (reason == ResetReason::FocusChange && !paused())
    report_reset(ResetReason::FocusChange, out);
}

void EventProcessor::report_reset(ResetReason reason, Notifications& out) {
  ++stats_.resets;
  Notification n;
  n.type = Notification::Type::Reset;
  n.reason = reason;
  n.version = buffer_.version();
  out.push_back(std::move(n));
}

void EventProcessor::report_text(std::u32string_view appended, Notifications& out) {
  Notification n;
  n.type = Notification::Type::Text;
  n.appended = appended;
  n.buffer = buffer_.view();
  n.version = buffer_.version();
  out.push_back(std::move(n));
}

}  // namespace textlib::core
