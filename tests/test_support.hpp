// Shared helpers for core tests. All text used in tests is synthetic.
// Comparisons go through bool helpers so a failing REQUIRE prints "false" and
// never the buffer contents (privacy rule).
#pragma once

#include <algorithm>
#include <span>
#include <string>
#include <string_view>

#include "core/text_buffer.hpp"

namespace testsupport {

using textlib::core::TextBuffer;

inline bool is(const TextBuffer& b, std::u32string_view expected) {
  return b.view() == expected;
}

inline bool all_zero(std::span<const char32_t> s) {
  return std::all_of(s.begin(), s.end(), [](char32_t c) { return c == 0; });
}

// Everything at or after size() must be zero.
inline bool vacated_zeroed(const TextBuffer& b) {
  return all_zero(b.raw_storage().subspan(b.size()));
}

inline TextBuffer make(std::size_t max_len, std::u32string_view text) {
  TextBuffer b(max_len);
  b.append(text);
  return b;
}

// Characters outside the BMP (each is 2 UTF-16 units, 1 code point).
inline constexpr char32_t kGrin = U'\U0001F600';
inline constexpr char32_t kMathA = U'\U0001D538';
inline constexpr char32_t kMaxCp = U'\U0010FFFF';

// Emoji sequences: several code points, one user-perceived character.
inline const std::u32string kFamily = U"\U0001F468‍\U0001F469‍\U0001F467";  // 5 cp
inline const std::u32string kFlag = U"\U0001F1FA\U0001F1F8";                           // 2 cp
inline const std::u32string kThumbsTone = U"\U0001F44D\U0001F3FD";                     // 2 cp
inline const std::u32string kKeycap = U"1️⃣";                                // 3 cp

}  // namespace testsupport
