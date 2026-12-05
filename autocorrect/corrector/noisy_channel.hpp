// Ranks fixes for an unknown word with a noisy channel model: how common each
// word is, times how likely it is to come out as what was typed. Plain C++.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "dictionary.hpp"

namespace autocorrect {

// Whether two lower-case letters touch on a QWERTY keyboard.
bool neighbouring_keys(char32_t a, char32_t b);

// Set by hand and chosen with autocorrect_evaluate; nothing is learned from data.
struct ChannelParameters {
  double error_rate = 0.02;     // chance that a word is typed with a slip
  double unknown_word = 0.003;  // chance of a real word the dictionary lacks
  double threshold = 0.90;      // share the best candidate needs to be used
  // Share of slips of each kind; they add up to one.
  double swapped = 0.20, missing = 0.35, extra = 0.20, wrong = 0.25;
  std::size_t min_length = 4;
  std::size_t max_length = 24;
};

// How word-like a string is, from the letter triples of real words.
class LetterModel {
 public:
  // Words other than lower-case letters are skipped.
  void add(std::string_view word);
  // Zero unless `word` is all lower-case letters.
  double probability(std::u32string_view word) const;

 private:
  static constexpr std::size_t kSymbols = 27;  // 26 letters and the word edge
  std::array<std::uint32_t, kSymbols * kSymbols * kSymbols> triples_{};
  std::array<std::uint32_t, kSymbols * kSymbols> pairs_{};
};

struct Candidate {
  std::u32string word;
  double probability = 0;  // its share against all candidates and "unknown word"
};

// Considers a single slip: two letters swapped, one missing, one extra or one
// wrong.
class NoisyChannel {
 public:
  // The dictionary must outlive the channel and not change afterwards.
  explicit NoisyChannel(const Dictionary& words, ChannelParameters parameters = {});

  // The chance of typing `typed` when `meant` was intended; both lower-case
  // letters. Zero if they are more than one slip apart.
  double likelihood(std::u32string_view typed, std::u32string_view meant) const;
  // Words that may be offered as fixes for `typed`, best first.
  std::vector<Candidate> rank(std::u32string_view typed) const;
  // The fix for an unknown word, or nullopt if it is a real word, outside the
  // length limits, or no candidate is probable enough.
  std::optional<std::u32string> guess(std::u32string_view typed) const;

 private:
  const Dictionary& words_;
  ChannelParameters parameters_;
  LetterModel letters_;
  double total_count_;
};

}  // namespace autocorrect
