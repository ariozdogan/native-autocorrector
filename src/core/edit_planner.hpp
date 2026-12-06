// Pure core: turns an Edit into keystrokes and applies it to the buffer.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include <textlib/textlib.hpp>

#include "text_buffer.hpp"

namespace textlib::core {

// What the injector must do. The caret is at the end of the buffer, so an edit
// is: press backspace `backspaces` times, then type `text`.
//
// Holds a copy of typed text, so it is move-only and zeroes itself.
struct EditPlan {
  EditPlan() = default;
  ~EditPlan();
  EditPlan(EditPlan&& other) noexcept;
  EditPlan& operator=(EditPlan&& other) noexcept;
  EditPlan(const EditPlan&) = delete;
  EditPlan& operator=(const EditPlan&) = delete;

  void wipe() noexcept;  // zeroes text, keeping its length

  std::uint64_t version = 0;   // buffer version the plan was made against
  std::size_t start = 0;       // code-point offset of the first changed position
  std::size_t backspaces = 0;  // code points to delete (0 for a no-op)
  std::u32string text;         // replacement followed by the old tail
};

struct PlanResult {
  Status status;  // Ok, StaleEdit or InvalidEdit (Paused from CaptureGate)
  EditPlan plan;  // meaningful only when status.ok()
};

// Checks, in order: version (StaleEdit unless only text was appended since; the
// appended text then counts as part of the tail), then range and the characters to be
// typed (InvalidEdit). Control characters, line breaks and non-scalar values are
// refused, in the replacement and in the retyped tail.
// A no-op (length 0, empty replacement) plans nothing. No prefix trimming: the
// whole span is deleted and retyped.
PlanResult plan_edit(const TextBuffer& buffer, const Edit& edit);

// Call after the plan was typed successfully. StaleEdit leaves the buffer
// unchanged; Overflow means the result did not fit and the oldest text was dropped.
Status commit_plan(TextBuffer& buffer, const EditPlan& plan);

}  // namespace textlib::core
