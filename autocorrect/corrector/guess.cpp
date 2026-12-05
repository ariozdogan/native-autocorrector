#include "guess.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

#include "corrector.hpp"

namespace autocorrect {
namespace {

// How likely each slip is, relative to two swapped letters. These and the ratio
// were chosen with the evaluation described in autocorrect/README.md.
constexpr double kSwapped = 1.0;
constexpr double kMissingDouble = 0.7;
constexpr double kMissing = 0.5;
constexpr double kDoubled = 0.7;
constexpr double kExtraNeighbour = 0.4;
constexpr double kExtra = 0.1;
constexpr double kNeighbour = 0.4;

bool is_lower(char32_t c) { return c >= U'a' && c <= U'z'; }

// Position of a letter on the keyboard, in quarters of a key.
struct Key {
  int row = -1;
  int x = 0;
};

Key key_of(char32_t c) {
  constexpr std::array<std::u32string_view, 3> rows{U"qwertyuiop", U"asdfghjkl",
                                                    U"zxcvbnm"};
  constexpr std::array<int, 3> offsets{0, 1, 3};
  for (int row = 0; row < 3; ++row) {
    const auto at = rows[row].find(c);
    if (at != std::u32string_view::npos)
      return {row, static_cast<int>(at) * 4 + offsets[row]};
  }
  return {};
}

}  // namespace

bool neighbouring_keys(char32_t a, char32_t b) {
  const Key first = key_of(a), second = key_of(b);
  return a != b && first.row >= 0 && second.row >= 0 &&
         std::abs(first.row - second.row) <= 1 && std::abs(first.x - second.x) <= 4;
}

std::vector<Candidate> candidates(std::u32string_view lower, const Dictionary& words) {
  const std::size_t n = lower.size();
  if (n == 0 || n > Dictionary::kMaxWord ||
      !std::all_of(lower.begin(), lower.end(), is_lower))
    return {};

  std::string typed(n, ' ');
  for (std::size_t i = 0; i < n; ++i) typed[i] = static_cast<char>(lower[i]);
  std::string variant;
  variant.reserve(n + 1);
  std::map<std::string, double> best;  // dictionary words only
  const auto offer = [&](double likelihood) {
    const auto count = words.weight(variant);
    if (count == 0 || variant == typed) return;
    double& score = best[variant];
    score = std::max(score, likelihood * static_cast<double>(count));
  };

  for (std::size_t i = 0; i + 1 < n; ++i) {  // two letters swapped
    variant = typed;
    std::swap(variant[i], variant[i + 1]);
    offer(kSwapped);
  }
  for (std::size_t i = 0; i < n; ++i) {  // one letter extra
    variant = typed;
    variant.erase(i, 1);
    const bool before = i > 0, after = i + 1 < n;
    double likelihood = kExtra;
    if ((before && typed[i - 1] == typed[i]) || (after && typed[i + 1] == typed[i]))
      likelihood = kDoubled;
    else if ((before && neighbouring_keys(lower[i], lower[i - 1])) ||
             (after && neighbouring_keys(lower[i], lower[i + 1])))
      likelihood = kExtraNeighbour;
    offer(likelihood);
  }
  for (std::size_t i = 0; i <= n; ++i) {  // one letter missing
    for (char c = 'a'; c <= 'z'; ++c) {
      variant = typed;
      variant.insert(i, 1, c);
      const bool doubled = (i > 0 && typed[i - 1] == c) || (i < n && typed[i] == c);
      offer(doubled ? kMissingDouble : kMissing);
    }
  }
  for (std::size_t i = 0; i < n; ++i) {  // a neighbouring key
    for (char c = 'a'; c <= 'z'; ++c) {
      if (!neighbouring_keys(lower[i], static_cast<char32_t>(c))) continue;
      variant = typed;
      variant[i] = c;
      offer(kNeighbour);
    }
  }

  std::vector<Candidate> found;
  found.reserve(best.size());
  for (const auto& [word, score] : best)
    found.push_back({std::u32string(word.begin(), word.end()), score});
  std::stable_sort(found.begin(), found.end(), [](const Candidate& a, const Candidate& b) {
    return a.score > b.score;
  });
  std::fill(typed.begin(), typed.end(), '\0');
  std::fill(variant.begin(), variant.end(), '\0');
  return found;
}

std::optional<std::u32string> guess(std::u32string_view lower, const Dictionary& words,
                                    const GuessRules& rules) {
  if (lower.size() < rules.min_length || lower.size() > rules.max_length ||
      words.known(lower))
    return std::nullopt;
  auto found = candidates(lower, words);
  std::optional<std::u32string> result;
  if (!found.empty() &&
      (found.size() == 1 || found[0].score >= rules.ratio * found[1].score))
    result = found[0].word;
  for (Candidate& candidate : found) wipe(candidate.word);
  return result;
}

}  // namespace autocorrect
