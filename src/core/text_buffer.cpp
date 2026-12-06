#include "text_buffer.hpp"

#include <algorithm>
#include <string>

#include "secure_wipe.hpp"

namespace textlib::core {

TextBuffer::TextBuffer(std::size_t max_size) : storage_(max_size, U'\0') {}

TextBuffer::~TextBuffer() { wipe(0); }

Status TextBuffer::append(std::u32string_view text) {
  if (text.empty()) return {};
  if (text.size() > storage_.size() - size_) return keep_recent(size_, text);
  std::copy(text.begin(), text.end(), storage_.data() + size_);
  size_ += text.size();
  ++version_;
  return {};
}

Status TextBuffer::backspace() {
  if (size_ == 0) return {ErrorCode::BufferEmpty};
  wipe(--size_);
  rewritten_at_ = ++version_;
  return {};
}

Status TextBuffer::replace_from(std::size_t start, std::u32string_view text) {
  if (start > size_) return {ErrorCode::InvalidEdit};
  if (text.size() > storage_.size() - start) return keep_recent(start, text);
  if (start == size_ && text.empty()) return {};
  // move(), not copy(): `text` may point into this buffer.
  std::char_traits<char32_t>::move(storage_.data() + start, text.data(), text.size());
  size_ = start + text.size();
  wipe(size_);
  rewritten_at_ = ++version_;
  return {};
}

Status TextBuffer::clear() {
  wipe(0);
  size_ = 0;
  rewritten_at_ = ++version_;
  return {};
}

void TextBuffer::invalidate() { rewritten_at_ = ++version_; }

Status TextBuffer::check_version(std::uint64_t planned_against) const {
  if (planned_against != version_) return {ErrorCode::StaleEdit};
  return {};
}

Status TextBuffer::check_unchanged_since(std::uint64_t planned_against) const {
  const bool only_appended = planned_against != 0 && planned_against >= rewritten_at_ &&
                             planned_against < version_;
  if (only_appended) return {};
  return check_version(planned_against);
}

// Trimming to half leaves room, so that offsets do not move on every key.
Status TextBuffer::keep_recent(std::size_t start, std::u32string_view text) {
  const std::size_t capacity = storage_.size();
  const std::size_t keep =
      std::min(std::max(capacity / 2, std::min(text.size(), capacity)),
               start + text.size());
  const std::size_t from_text = std::min(keep, text.size());
  const std::size_t from_old = keep - from_text;
  // A copy, because `text` may point into the storage that is about to move.
  std::u32string recent(text.substr(text.size() - from_text));
  std::char_traits<char32_t>::move(storage_.data(), storage_.data() + start - from_old,
                                   from_old);
  std::copy(recent.begin(), recent.end(), storage_.data() + from_old);
  secure_wipe(recent);
  size_ = keep;
  wipe(size_);
  rewritten_at_ = ++version_;
  return {ErrorCode::Overflow};
}

std::u32string_view TextBuffer::view() const { return {storage_.data(), size_}; }
std::size_t TextBuffer::size() const { return size_; }
bool TextBuffer::empty() const { return size_ == 0; }
std::size_t TextBuffer::max_size() const { return storage_.size(); }
std::uint64_t TextBuffer::version() const { return version_; }

std::span<const char32_t> TextBuffer::raw_storage() const {
  return {storage_.data(), storage_.size()};
}

void TextBuffer::wipe(std::size_t from) {
  // Volatile writes so the compiler cannot drop them, even in the destructor.
  volatile char32_t* p = storage_.data();
  for (std::size_t i = from; i < storage_.size(); ++i) p[i] = U'\0';
}

}  // namespace textlib::core
