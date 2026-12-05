// Guesses what an unknown word was meant to be, assuming a single typing slip.
// Plain C++.
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "dictionary.hpp"

namespace autocorrect {

// Whether two lower-case letters touch on a QWERTY keyboard.
bool neighbouring_keys(char32_t a, char32_t b);

struct Candidate {
  std::u32string word;
  double score = 0;  // how common the word is, times how likely the slip is
};

// Words one slip away that may be offered as fixes, best first: two letters
// swapped, one missing, one extra, or a neighbouring key. Empty unless `lower`
// is all lower-case letters.
std::vector<Candidate> candidates(std::u32string_view lower, const Dictionary& words);

struct GuessRules {
  std::size_t min_length = 4;
  std::size_t max_length = 24;
  double ratio = 10;  // the best must score this many times the next
};

// The fix for an unknown word, or nullopt if it is a real word, outside the
// rules, or no candidate clearly wins.
std::optional<std::u32string> guess(std::u32string_view lower, const Dictionary& words,
                                    const GuessRules& rules = {});

}  // namespace autocorrect
