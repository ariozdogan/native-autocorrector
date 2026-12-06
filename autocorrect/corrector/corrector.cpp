#include "corrector.hpp"

#include <algorithm>
#include <utility>

namespace autocorrect {
namespace {

bool is_upper(char32_t c) { return c >= U'A' && c <= U'Z'; }
bool is_letter(char32_t c) { return is_upper(c) || (c >= U'a' && c <= U'z'); }
bool in_word(char32_t c) { return is_letter(c) || c == U'\''; }

bool contains(std::u32string_view set, char32_t c) {
  return set.find(c) != std::u32string_view::npos;
}

}  // namespace

std::optional<Word> finished_word(std::u32string_view text) {
  if (text.size() < 2 || text.back() != U' ') return std::nullopt;
  std::size_t end = text.size() - 1;
  while (end > 0 && contains(U".,!?;:)\"", text[end - 1])) --end;
  std::size_t start = end;
  while (start > 0 && in_word(text[start - 1])) --start;
  if (std::none_of(text.begin() + start, text.begin() + end, is_letter))
    return std::nullopt;
  // A word that starts the text may be the end of a longer one, whose beginning
  // was never seen. Anything else in front suggests an address, path or number.
  if (start == 0 || !contains(U" (\"", text[start - 1])) return std::nullopt;
  return Word{start, end - start};
}

std::u32string lower(std::u32string_view word) {
  std::u32string out(word);
  for (char32_t& c : out)
    if (is_upper(c)) c += U'a' - U'A';
  return out;
}

std::optional<Correction> correct(std::u32string_view text, const TypoList& typos,
                                  const NoisyChannel* channel) {
  const auto word = finished_word(text);
  if (!word) return std::nullopt;
  const auto original = text.substr(word->start, word->length);
  std::u32string folded = lower(original);
  const bool as_typed = folded == original;  // all lower case
  bool capital = false;
  std::optional<std::u32string> fix;
  if (!typos.ignored(folded)) {
    fix = typos.find(folded);
    if (fix && !as_typed) {
      capital = is_upper(original.front()) &&
                original.substr(1) == std::u32string_view(folded).substr(1);
      if (!capital) fix.reset();  // all capitals or mixed: probably deliberate
    } else if (!fix && as_typed && channel != nullptr) {
      // Unlisted capitalised words are often names, so they are never guessed.
      fix = channel->guess(folded);
    }
  }
  wipe(folded);
  if (!fix) return std::nullopt;
  if (capital && fix->front() >= U'a' && fix->front() <= U'z')
    fix->front() -= U'a' - U'A';
  return Correction{word->start, word->length, std::u32string(original), std::move(*fix)};
}

void wipe(std::u32string& text) noexcept {
  // Volatile writes so the compiler cannot drop them.
  volatile char32_t* p = text.data();
  for (std::size_t i = 0; i < text.size(); ++i) p[i] = U'\0';
  text.clear();
}

}  // namespace autocorrect
