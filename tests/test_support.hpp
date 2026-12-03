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

// A character outside the BMP (2 UTF-16 units, 1 code point).
inline constexpr char32_t kGrin = U'\U0001F600';

// An emoji sequence: 5 code points, one user-perceived character.
inline const std::u32string kFamily = U"\U0001F468‍\U0001F469‍\U0001F467";

}  // namespace testsupport
