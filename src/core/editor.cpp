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
  // Before holding, because the answer can take longer than keys are held for.
  processor_.check_field(out);

  PlanResult planned;
  if (const Status status = check(edit, planned); !status.ok()) return status;
  if (planned.plan.backspaces == 0 && planned.plan.text.empty()) return {};

  const std::uint8_t id = ++next_id_;
  // Every way out from here replays the held keys.
  struct Hold {
    Injector& injector;
    std::uint8_t id;
    ~Hold() { injector.release_hold(id); }
  } const hold{injector_, id};
  const std::uint32_t holding_since = injector_.now_ms();
  injector_.begin_hold(id);
  if (const Status status = wait_until_holding(id, out); !status.ok()) return status;

  // Keys that got in first are now in the buffer: plan again to include them.
  processor_.refresh_focus(out);
  if (const Status status = check(edit, planned); !status.ok()) return status;
  // Keys processed just now were each asked about. If that was slow, holding may
  // be about to end by itself.
  if (injector_.now_ms() - holding_since >= config_.hold_budget_ms) {
    abandon(out);
    return {ErrorCode::Interrupted};
  }

  const KeySequence keys = build_keys(planned.plan);
  if (!injector_.send(keys.strokes, id)) {
    abandon(out);
    return {ErrorCode::InjectionFailed};
  }
  if (const Status status = wait_until_typed(id, out); !status.ok()) return status;

  // The text is on screen. If it does not fit, the buffer drops its oldest text.
  processor_.commit(planned.plan);
  return {};
}

Status Editor::check(const Edit& edit, PlanResult& planned) const {
  planned = processor_.plan(edit);
  if (!planned.status.ok()) return planned.status;
  if (planned.plan.backspaces > config_.max_backspaces) return {ErrorCode::EditTooLong};
  if (planned.plan.backspaces == 0 && planned.plan.text.empty()) return {};
  const ModifierState held = system_.modifiers();
  if (held.ctrl() || held.alt() || held.win()) return {ErrorCode::KeysHeld};
  return {};
}

// Everything queued ahead of the start marker reached the program before our
// edit, so it is ordinary input.
Status Editor::wait_until_holding(std::uint8_t id, Notifications& out) {
  const Arrival result = await(EventKind::EditStarted, id, out);
  if (result.arrived && !result.lost) return {};
  abandon(out);
  return {result.lost ? ErrorCode::Interrupted : ErrorCode::InjectionFailed};
}

// Anything queued ahead of the end marker may have landed inside the edit.
Status Editor::wait_until_typed(std::uint8_t id, Notifications& out) {
  Notifications seen;
  Arrival result = await(EventKind::EditDone, id, seen);
  if (result.arrived) {
    const auto version = processor_.buffer().version();
    processor_.refresh_focus(seen);
    if (processor_.buffer().version() != version) result.touched = true;
  }
  if (result.arrived && !result.lost && !result.touched) return {};

  // Text notices would describe a buffer that missed our edit; pass on the rest.
  for (auto& notification : seen)
    if (notification.type == Notification::Type::Reset)
      out.push_back(std::move(notification));
  abandon(out);
  const bool never_seen = !result.arrived && !result.lost;
  return {never_seen ? ErrorCode::InjectionFailed : ErrorCode::Interrupted};
}

Editor::Arrival Editor::await(EventKind wanted, std::uint8_t id, Notifications& seen) {
  const std::uint32_t started = injector_.now_ms();
  Arrival result;
  for (;;) {
    if (queue_.discard_if_lost()) {
      processor_.events_lost(seen);
      result.lost = true;  // the marker may be among what was lost
      return result;
    }
    InputEvent event;
    while (queue_.pop(event)) {
      switch (event.kind) {
        case EventKind::EditStarted:
        case EventKind::EditDone:
          if (event.kind != wanted || event.scan != id) continue;
          result.arrived = true;
          return result;
        case EventKind::HoldBroken:
          if (event.scan == id) result.lost = true;
          continue;
        default:
          break;
      }
      const auto version = processor_.buffer().version();
      processor_.process(event, seen);
      if (disturbs(event) || processor_.buffer().version() != version)
        result.touched = true;
    }
    event = {};
    const std::uint32_t waited = injector_.now_ms() - started;
    if (waited >= config_.timeout_ms) return result;
    injector_.wait_for_input(config_.timeout_ms - waited);
  }
}

void Editor::abandon(Notifications& out) {
  processor_.clear(ResetReason::Interrupted, out);
}

}  // namespace textlib::core
