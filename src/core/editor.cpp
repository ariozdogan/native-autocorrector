#include "editor.hpp"

#include <utility>

#include "key_sequence.hpp"

namespace textlib::core {
namespace {

// Pressing these while our batch is on its way does no harm.
bool harmless_key(std::uint16_t key) {
  return key == vk::Shift || key == vk::LShift || key == vk::RShift ||
         key == vk::Capital || (key >= vk::VolumeMute && key <= vk::VolumeUp);
}

// The user did something that may have reached the program ahead of our batch.
// Ctrl counts even though it types nothing: it changes what Backspace does.
bool disturbs(const InputEvent& event) {
  if (event.origin == Origin::Self) return false;
  if (event.kind == EventKind::MouseDown) return true;
  return event.kind == EventKind::KeyDown && !harmless_key(event.vk);
}

}  // namespace

Editor::Editor(Config config, Engine& engine, EventProcessor& processor, InputQueue& queue,
               SystemState& system, Injector& injector)
    : config_(config),
      engine_(engine),
      processor_(processor),
      queue_(queue),
      system_(system),
      injector_(injector) {}

Status Editor::apply(const Edit& edit, Notifications& out) {
  // Bring the buffer up to date with what has been typed and where focus is.
  engine_.drain(out);
  processor_.refresh_focus(out);

  const PlanResult planned = processor_.plan(edit);
  if (!planned.status.ok()) return planned.status;
  if (planned.plan.backspaces > config_.max_backspaces) return {ErrorCode::EditTooLong};
  if (planned.plan.backspaces == 0 && planned.plan.text.empty()) return {};

  const ModifierState held = system_.modifiers();
  if (held.ctrl() || held.alt() || held.win()) return {ErrorCode::KeysHeld};

  const KeySequence keys = build_keys(planned.plan);
  const std::uint8_t id = ++next_id_;
  if (!injector_.send(keys.strokes, id)) {
    abandon(out);
    return {ErrorCode::InjectionFailed};
  }
  if (const Status status = await(id, out); !status.ok()) return status;

  // The text is on screen. If it no longer fits, only the buffer is lost.
  if (processor_.commit(planned.plan).code == ErrorCode::Overflow)
    processor_.clear(ResetReason::Overflow, out);
  return {};
}

// Waits until the end of our batch comes back through the hooks. Everything
// queued before it happened before our batch reached the program.
Status Editor::await(std::uint8_t id, Notifications& out) {
  const std::uint32_t started = injector_.now_ms();
  Notifications seen;
  bool interfered = false;
  bool arrived = false;
  while (!arrived) {
    if (queue_.discard_if_lost()) {
      processor_.events_lost(seen);
      interfered = true;
      break;  // our marker may be among what was lost
    }
    InputEvent event;
    while (!arrived && queue_.pop(event)) {
      if (event.kind == EventKind::EditDone) {
        arrived = event.scan == id;
        continue;
      }
      const auto version = processor_.buffer().version();
      processor_.process(event, seen);
      if (disturbs(event) || processor_.buffer().version() != version) interfered = true;
    }
    event = {};
    if (arrived) break;
    const std::uint32_t waited = injector_.now_ms() - started;
    if (waited >= config_.timeout_ms) {
      abandon(out);
      return {ErrorCode::InjectionFailed};
    }
    injector_.wait_for_input(config_.timeout_ms - waited);
  }

  if (arrived) {
    const auto version = processor_.buffer().version();
    processor_.refresh_focus(seen);
    if (processor_.buffer().version() != version) interfered = true;
  }
  if (!interfered) return {};

  // Text notices would describe a buffer that missed our edit; pass on the rest.
  for (auto& notification : seen)
    if (notification.type == Notification::Type::Reset)
      out.push_back(std::move(notification));
  abandon(out);
  return {ErrorCode::Interrupted};
}

void Editor::abandon(Notifications& out) {
  processor_.clear(ResetReason::Interrupted, out);
}

}  // namespace textlib::core
