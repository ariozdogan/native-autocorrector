// Pure core (no Win32): the buffer of text before the caret.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include <textlib/textlib.hpp>

namespace textlib::core {

// Code points before the caret. The storage is allocated once at `max_size`, so
// it never reallocates and every vacated slot can be zeroed.
class TextBuffer {
 public:
  explicit TextBuffer(std::size_t max_size);
  ~TextBuffer();  // zeroes storage
  TextBuffer(const TextBuffer&) = delete;
  TextBuffer& operator=(const TextBuffer&) = delete;

  // Ok, or Overflow: the text did not fit, so the oldest was dropped. What is
  // kept is the end of the result: half the maximum, or all of `text` if that is
  // longer and fits. Offsets move, so earlier edits are then stale.
  // An empty `text` is Ok and changes nothing.
  Status append(std::u32string_view text);

  // Removes one code point. BufferEmpty if there is none; the version does not
  // change. Callers handling a real keystroke must then call invalidate().
  Status backspace();

  // Replaces everything from `start` to the end with `text`. InvalidEdit if
  // `start` is past the end; Overflow, as for append(), if the result does not
  // fit. Replacing nothing with nothing keeps the version.
  Status replace_from(std::size_t start, std::u32string_view text);

  // Empties and zeroes the buffer. Always bumps the version.
  Status clear();

  // Bumps the version without touching the contents: the text on screen may have
  // changed in a way the buffer never saw, so pending edits must not apply.
  void invalidate();

  // Ok if `planned_against` is the current version, otherwise StaleEdit.
  Status check_version(std::uint64_t planned_against) const;

  // For edits planned earlier: also Ok if text has only been appended since
  // `planned_against`, so offsets into the buffer still mean the same. Version 0
  // (no version given) must match exactly.
  Status check_unchanged_since(std::uint64_t planned_against) const;

  std::u32string_view view() const;
  std::size_t size() const;
  bool empty() const;
  std::size_t max_size() const;
  std::uint64_t version() const;

  // TEST ONLY: the whole fixed storage, used to prove zeroing.
  std::span<const char32_t> raw_storage() const;

 private:
  void wipe(std::size_t from);  // zeroes storage_[from, end)
  // For a result of storage_[0, start) + `text` that does not fit.
  Status keep_recent(std::size_t start, std::u32string_view text);

  std::u32string storage_;  // always max_size long
  std::size_t size_ = 0;
  std::uint64_t version_ = 0;
  std::uint64_t rewritten_at_ = 0;  // version after the last change but appending
};

}  // namespace textlib::core
