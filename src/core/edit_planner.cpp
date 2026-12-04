#include "edit_planner.hpp"

#include <algorithm>
#include <string_view>
#include <utility>

namespace textlib::core {
namespace {

// Safe to inject as a character: a scalar value that is not a control character
// or a line/paragraph separator.
bool typeable(char32_t c) {
  if (c < 0x20 || (c >= 0x7F && c <= 0x9F)) return false;
  if (c == 0x2028 || c == 0x2029) return false;
  return c <= 0x10FFFF && (c < 0xD800 || c > 0xDFFF);
}

bool all_typeable(std::u32string_view s) {
  return std::all_of(s.begin(), s.end(), typeable);
}

}  // namespace

EditPlan::~EditPlan() { wipe(); }

EditPlan::EditPlan(EditPlan&& other) noexcept
    : version(other.version),
      start(other.start),
      backspaces(other.backspaces),
      text(std::move(other.text)) {
  other.wipe();  // short strings are copied by a move, not transferred
}

EditPlan& EditPlan::operator=(EditPlan&& other) noexcept {
  if (this != &other) {
    wipe();
    version = other.version;
    start = other.start;
    backspaces = other.backspaces;
    text = std::move(other.text);
    other.wipe();
  }
  return *this;
}

void EditPlan::wipe() noexcept {
  const auto size = text.size();
  text.resize(text.capacity());  // never allocates
  // Volatile writes so the compiler cannot drop them, even in the destructor.
  volatile char32_t* p = text.data();
  for (std::size_t i = 0; i < text.size(); ++i) p[i] = U'\0';
  text.resize(size);
}

PlanResult plan_edit(const TextBuffer& buffer, const Edit& edit) {
  PlanResult result;
  result.status = buffer.check_unchanged_since(edit.buffer_version);
  if (!result.status.ok()) return result;

  const auto before = buffer.view();
  if (edit.start > before.size() || edit.length > before.size() - edit.start) {
    result.status = {ErrorCode::InvalidEdit};
    return result;
  }

  result.plan.version = buffer.version();
  result.plan.start = edit.start;
  if (edit.length == 0 && edit.replacement.empty()) return result;

  const auto tail = before.substr(edit.start + edit.length);
  if (!all_typeable(edit.replacement) || !all_typeable(tail)) {
    result.status = {ErrorCode::InvalidEdit};
    return result;
  }

  result.plan.backspaces = before.size() - edit.start;
  // Reserve first so no partial copy of the text is left behind by growth.
  result.plan.text.reserve(edit.replacement.size() + tail.size());
  result.plan.text.append(edit.replacement);
  result.plan.text.append(tail);
  return result;
}

Status commit_plan(TextBuffer& buffer, const EditPlan& plan) {
  if (const Status status = buffer.check_version(plan.version); !status.ok())
    return status;
  if (plan.backspaces == 0 && plan.text.empty()) return {};  // no-op
  return buffer.replace_from(plan.start, plan.text);
}

}  // namespace textlib::core
