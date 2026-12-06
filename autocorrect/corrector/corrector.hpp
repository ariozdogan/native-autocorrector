// Decides whether the word just finished should be replaced. Plain C++: it knows
// nothing about Windows or how text is captured. Text is UTF-32.
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "noisy_channel.hpp"
#include "typo_list.hpp"

namespace autocorrect {

struct Word {
  std::size_t start = 0;
  std::size_t length = 0;
};

// The word just finished by the space at the end of `text`, which may follow
// punctuation. Only a word after a space, '(' or '"' is returned: one that starts
// the text may be a fragment, and anything else suggests an address or number.
std::optional<Word> finished_word(std::u32string_view text);

// ASCII lower case.
std::u32string lower(std::u32string_view word);

struct Correction {
  std::size_t start = 0;
  std::size_t length = 0;
  std::u32string original;     // as typed
  std::u32string replacement;  // capitalised to match
};

// Ignored words are left alone. Listed typos are fixed in lower case or with just
// a leading capital. With a channel, unlisted lower-case words are guessed.
std::optional<Correction> correct(std::u32string_view text, const TypoList& typos,
                                  const NoisyChannel* channel = nullptr);

// Zeroes and empties a string that held typed text.
void wipe(std::u32string& text) noexcept;

}  // namespace autocorrect
