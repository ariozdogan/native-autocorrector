// Pure core (no Win32): the text-before-caret buffer and the edit planner.
// DECLARATIONS ONLY for now; the tests in tests/ define the contract.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <textlib/textlib.hpp>

namespace textlib::core {

// Result of a buffer mutation.
enum class Outcome {
  Applied,    // state changed as requested
  Unchanged,  // legal no-op (empty append, backspace on empty, no-op plan)
  Overflow,   // would exceed max_len: buffer was cleared (reason: Overflow)
  Paused,     // capture paused: input ignored and NOT stored
  Stale,      // commit() only: the buffer changed since the plan was made
};

// What the injector must do. The caret is always at the end of the buffer, so an
// edit is: delete `backspaces` code points, then type `text`.
struct EditPlan {
  std::uint64_t version = 0;   // buffer version the plan was made against
  std::size_t start = 0;       // code-point offset of the first changed position
  std::size_t backspaces = 0;  // == buffer.size() - start (0 for a no-op edit)
  std::u32string text;         // replacement followed by the old tail
};

struct PlanResult {
  Status status;  // Ok, InvalidEdit, StaleEdit or Paused
  EditPlan plan;  // meaningful only when status.ok()
};

// Code points before the caret. Fixed capacity (`max_len`), so storage never
// reallocates and every vacated slot can be zeroed.
class TextBuffer {
 public:
  explicit TextBuffer(std::size_t max_len);
  ~TextBuffer();  // zeroes storage
  TextBuffer(const TextBuffer&) = delete;
  TextBuffer& operator=(const TextBuffer&) = delete;

  Outcome append(std::u32string_view text);
  Outcome backspace();  // removes exactly one code point
  void reset(ResetReason reason);  // clear + zero + bump version (see pause rules)

  // Manual pause clears the buffer. Password pause is entered by
  // reset(PasswordField) and left only by reset(FocusChange). The two are
  // independent: resume() never lifts a password pause and focus change never
  // lifts a manual pause.
  void pause();
  void resume();
  bool paused() const;

  // Applies a plan produced by plan_edit(). Stale if version changed.
  Outcome commit(const EditPlan& plan);

  std::u32string_view view() const;
  std::size_t size() const;
  bool empty() const;
  std::size_t max_size() const;
  // Bumped by every state change and every reset(); never by no-ops or by
  // input rejected while paused.
  std::uint64_t version() const;

  // TEST ONLY: the whole fixed storage, used to prove zeroing.
  std::span<const char32_t> raw_storage() const;

 private:
  std::u32string storage_;  // always max_len long
  std::size_t size_ = 0;
  std::uint64_t version_ = 0;
  bool manual_pause_ = false;
  bool password_pause_ = false;
  std::size_t max_len_;
};

// Pure function. Check order: Paused -> StaleEdit -> InvalidEdit.
// `expected_version` nullopt skips the stale check.
// A no-op edit (length 0 and empty replacement) plans 0 backspaces and no text.
// No prefix trimming: the whole span is deleted and retyped (see tests).
PlanResult plan_edit(const TextBuffer& buffer, const Edit& edit,
                     std::optional<std::uint64_t> expected_version = std::nullopt);

}  // namespace textlib::core
