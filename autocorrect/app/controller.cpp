#include "controller.hpp"

#include <utility>

#include "corrector/corrector.hpp"

namespace autocorrect {

Controller::Controller(TypoList& typos, Typing& typing) : typos_(typos), typing_(typing) {}

Controller::~Controller() {
  forget_applied();
  forget_kept();
  wipe(last_undone_);
}

void Controller::on_text(std::u32string_view appended, std::u32string_view buffer,
                         std::uint64_t version) {
  const std::lock_guard lock(mutex_);
  if (version <= skip_through_) return;
  if (appended.empty())
    backspaced(buffer, version);
  else if (appended.back() == U' ')
    typed(buffer, version);
  else
    forget_applied();
}

void Controller::on_reset(textlib::ResetReason, std::uint64_t version) {
  const std::lock_guard lock(mutex_);
  if (version <= skip_through_) return;
  forget_applied();
  forget_kept();
}

std::optional<std::u32string> Controller::ignore_last_undone() {
  const std::lock_guard lock(mutex_);
  if (last_undone_.empty()) return std::nullopt;
  std::u32string word = last_undone_;
  typos_.ignore(word);
  wipe(last_undone_);
  return word;
}

Counts Controller::counts() const {
  const std::lock_guard lock(mutex_);
  return counts_;
}

void Controller::backspaced(std::u32string_view buffer, std::uint64_t version) {
  if (kept_ && buffer.size() < kept_->start + kept_->original.size()) forget_kept();
  if (!applied_) return;
  // Only the very next change after the correction, removing its last character.
  const std::u32string_view after = applied_->after;
  const bool undo = version == applied_->version + 1 && !after.empty() &&
                    buffer == after.substr(0, after.size() - 1);
  if (!undo) {
    forget_applied();
    return;
  }

  textlib::Edit edit{applied_->start, applied_->replacement_length, applied_->original,
                     version};
  const std::size_t start = applied_->start;
  forget_applied();
  if (typing_.apply(edit).ok()) {
    ++counts_.undone;
    textlib::Snapshot now = typing_.snapshot();
    skip_through_ = now.version;
    wipe(now.text);
    forget_kept();
    kept_ = Kept{start, edit.replacement};
    wipe(last_undone_);
    last_undone_ = lower(edit.replacement);
  } else {
    ++counts_.failed;
  }
  wipe(edit.replacement);
}

void Controller::typed(std::u32string_view buffer, std::uint64_t version) {
  forget_applied();
  auto correction = correct(buffer, typos_);
  if (!correction) return;

  const bool kept = kept_ && kept_->start == correction->start &&
                    kept_->original == correction->original;
  if (!kept) {
    std::u32string expected(buffer);
    expected.replace(correction->start, correction->length, correction->replacement);
    textlib::Edit edit{correction->start, correction->length, correction->replacement,
                       version};
    if (typing_.apply(edit).ok()) {
      ++counts_.corrected;
      textlib::Snapshot now = typing_.snapshot();
      skip_through_ = now.version;
      // Undo is only offered if nothing else was typed in the meantime.
      if (now.text == expected)
        applied_ = Applied{now.version, now.text, correction->start, correction->original,
                           correction->replacement.size()};
      wipe(now.text);
    } else {
      ++counts_.failed;
    }
    wipe(edit.replacement);
    wipe(expected);
  }
  wipe(correction->original);
  wipe(correction->replacement);
}

void Controller::forget_applied() {
  if (!applied_) return;
  wipe(applied_->after);
  wipe(applied_->original);
  applied_.reset();
}

void Controller::forget_kept() {
  if (!kept_) return;
  wipe(kept_->original);
  kept_.reset();
}

}  // namespace autocorrect
