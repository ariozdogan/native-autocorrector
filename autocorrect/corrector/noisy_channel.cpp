#include "noisy_channel.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include "corrector.hpp"

namespace autocorrect {
namespace {

// How slips of one kind are divided up. With ChannelParameters, these are the
// whole model of how typing goes wrong.
constexpr double kDoubledMissing = 3.0;  // weight of a doubled letter being left
                                         // out, against 1 for any other
constexpr double kExtraDoubled = 0.45;   // an extra letter repeats one beside it,
constexpr double kExtraNear = 0.40;      // touches one on the keyboard,
constexpr double kExtraOther = 0.15;     // or neither
constexpr double kWrongNear = 0.65;      // a wrong letter is a neighbouring key,
constexpr double kWrongVowel = 0.20;     // another vowel for a vowel,
constexpr double kWrongOther = 0.15;     // or anything else

constexpr std::u32string_view kLetters = U"abcdefghijklmnopqrstuvwxyz";

bool is_lower(char c) { return c >= 'a' && c <= 'z'; }
bool all_lower(std::u32string_view s) {
  return !s.empty() &&
         std::all_of(s.begin(), s.end(), [](char32_t c) { return c >= U'a' && c <= U'z'; });
}
bool is_vowel(char c) { return std::string_view("aeiouy").find(c) != std::string_view::npos; }
bool near(char a, char b) {
  return neighbouring_keys(static_cast<char32_t>(a), static_cast<char32_t>(b));
}

// The chance that an extra `letter` typed between `left` and `right` (0 at the
// edge of the word) is that letter.
double extra_letter(char left, char right, char letter) {
  const auto class_of = [&](char c) {
    if (c == left || c == right) return 0;
    if ((left != 0 && near(c, left)) || (right != 0 && near(c, right))) return 1;
    return 2;
  };
  std::array<int, 3> sizes{};
  for (char c = 'a'; c <= 'z'; ++c) ++sizes[class_of(c)];
  constexpr std::array<double, 3> shares{kExtraDoubled, kExtraNear, kExtraOther};
  const int kind = class_of(letter);
  return shares[kind] / sizes[kind];
}

// The chance that a wrong letter typed for `meant` is `typed`.
double wrong_letter(char meant, char typed) {
  const auto class_of = [&](char c) {
    if (near(meant, c)) return 0;
    if (is_vowel(meant) && is_vowel(c)) return 1;
    return 2;
  };
  std::array<int, 3> sizes{};
  for (char c = 'a'; c <= 'z'; ++c)
    if (c != meant) ++sizes[class_of(c)];
  constexpr std::array<double, 3> shares{kWrongNear, kWrongVowel, kWrongOther};
  double used = 0;  // a consonant has no vowel mix-ups
  for (int k = 0; k < 3; ++k)
    if (sizes[k] != 0) used += shares[k];
  const int kind = class_of(typed);
  return shares[kind] / used / sizes[kind];
}

// Calls `take(meant, chance)` for every way `typed` could be one slip from a
// word, with the chance of that slip given the word. The same word can come up
// more than once, and the chances are then added. `variant` is scratch space.
template <class Take>
void each_explanation(const std::string& typed, const ChannelParameters& p,
                      std::string& variant, Take take) {
  const std::size_t n = typed.size();
  for (std::size_t i = 0; i + 1 < n; ++i) {  // two letters swapped
    if (typed[i] == typed[i + 1]) continue;
    variant = typed;
    std::swap(variant[i], variant[i + 1]);
    take(variant, p.error_rate * p.swapped / static_cast<double>(n - 1));
  }
  for (std::size_t i = 0; n > 1 && i < n; ++i) {  // one letter extra
    variant = typed;
    variant.erase(i, 1);
    const char left = i > 0 ? variant[i - 1] : 0;
    const char right = i < variant.size() ? variant[i] : 0;
    const double gaps = static_cast<double>(variant.size() + 1);
    take(variant, p.error_rate * p.extra * extra_letter(left, right, typed[i]) / gaps);
  }
  for (std::size_t i = 0; i <= n; ++i) {  // one letter missing
    for (char c = 'a'; c <= 'z'; ++c) {
      variant = typed;
      variant.insert(i, 1, c);
      double total = 0, mine = 0;
      for (std::size_t k = 0; k < variant.size(); ++k) {
        const bool doubled = (k > 0 && variant[k - 1] == variant[k]) ||
                             (k + 1 < variant.size() && variant[k + 1] == variant[k]);
        const double weight = doubled ? kDoubledMissing : 1.0;
        total += weight;
        if (k == i) mine = weight;
      }
      take(variant, p.error_rate * p.missing * mine / total);
    }
  }
  for (std::size_t i = 0; i < n; ++i) {  // one letter wrong
    for (char c = 'a'; c <= 'z'; ++c) {
      if (c == typed[i]) continue;
      variant = typed;
      variant[i] = c;
      take(variant,
           p.error_rate * p.wrong * wrong_letter(c, typed[i]) / static_cast<double>(n));
    }
  }
}

// A copy of something typed, as bytes. Empty unless it is lower-case letters of
// a length the dictionary could hold, give or take a slip.
std::string narrow(std::u32string_view s) {
  std::string out;
  if (!all_lower(s) || s.size() > Dictionary::kMaxWord + 1) return out;
  out.reserve(s.size());
  for (char32_t c : s) out.push_back(static_cast<char>(c));
  return out;
}

void wipe(std::string& s) {
  volatile char* p = s.data();
  for (std::size_t i = 0; i < s.size(); ++i) p[i] = '\0';
  s.clear();
}

}  // namespace

bool neighbouring_keys(char32_t a, char32_t b) {
  // Row and position, in quarters of a key.
  const auto key_of = [](char32_t c) -> std::pair<int, int> {
    constexpr std::array<std::u32string_view, 3> rows{U"qwertyuiop", U"asdfghjkl",
                                                      U"zxcvbnm"};
    constexpr std::array<int, 3> offsets{0, 1, 3};
    for (int row = 0; row < 3; ++row) {
      const auto at = rows[row].find(c);
      if (at != std::u32string_view::npos)
        return {row, static_cast<int>(at) * 4 + offsets[row]};
    }
    return {-1, 0};
  };
  const auto first = key_of(a), second = key_of(b);
  return a != b && first.first >= 0 && second.first >= 0 &&
         std::abs(first.first - second.first) <= 1 &&
         std::abs(first.second - second.second) <= 4;
}

void LetterModel::add(std::string_view word) {
  if (word.empty() || !std::all_of(word.begin(), word.end(), is_lower)) return;
  std::size_t first = 0, second = 0;  // the word edge
  const auto count = [&](std::size_t next) {
    ++triples_[(first * kSymbols + second) * kSymbols + next];
    ++pairs_[first * kSymbols + second];
    first = second;
    second = next;
  };
  for (char c : word) count(static_cast<std::size_t>(c - 'a') + 1);
  count(0);
}

double LetterModel::probability(std::u32string_view word) const {
  if (!all_lower(word)) return 0;
  constexpr double smoothing = 0.1;  // so that unseen triples stay possible
  std::size_t first = 0, second = 0;
  double result = 1;
  const auto take = [&](std::size_t next) {
    result *= (triples_[(first * kSymbols + second) * kSymbols + next] + smoothing) /
              (pairs_[first * kSymbols + second] + smoothing * kSymbols);
    first = second;
    second = next;
  };
  for (char32_t c : word) take(static_cast<std::size_t>(c - U'a') + 1);
  take(0);
  return result;
}

NoisyChannel::NoisyChannel(const Dictionary& words, ChannelParameters parameters)
    : words_(words),
      parameters_(parameters),
      total_count_(static_cast<double>(words.total_count())) {
  words_.for_each_suggestion(
      [this](std::string_view word, std::uint64_t) { letters_.add(word); });
}

double NoisyChannel::likelihood(std::u32string_view typed, std::u32string_view meant) const {
  std::string from = narrow(typed), to = narrow(meant), variant;
  double result = 0;
  if (!from.empty() && !to.empty()) {
    if (from == to)
      result = 1.0 - parameters_.error_rate;
    else
      each_explanation(from, parameters_, variant,
                       [&](const std::string& word, double chance) {
                         if (word == to) result += chance;
                       });
  }
  wipe(from);
  wipe(variant);
  return result;
}

std::vector<Candidate> NoisyChannel::rank(std::u32string_view typed) const {
  std::string from = narrow(typed), variant;
  if (from.empty()) return {};
  variant.reserve(from.size() + 1);

  std::map<std::string, double> scores;  // dictionary words only
  each_explanation(from, parameters_, variant,
                   [&](const std::string& word, double chance) {
                     const auto count = words_.weight(word);
                     if (count == 0 || word == from) return;
                     scores[word] += static_cast<double>(count) / total_count_ * chance;
                   });
  wipe(from);
  wipe(variant);

  // The other explanation: it was typed as meant, and we do not know the word.
  double sum = parameters_.unknown_word * letters_.probability(typed) *
               (1.0 - parameters_.error_rate);
  for (const auto& [word, score] : scores) sum += score;

  std::vector<Candidate> found;
  found.reserve(scores.size());
  for (const auto& [word, score] : scores)
    found.push_back({std::u32string(word.begin(), word.end()), score / sum});
  std::stable_sort(found.begin(), found.end(), [](const Candidate& a, const Candidate& b) {
    return a.probability > b.probability;
  });
  return found;
}

std::optional<std::u32string> NoisyChannel::guess(std::u32string_view typed) const {
  if (typed.size() < parameters_.min_length || typed.size() > parameters_.max_length ||
      words_.known(typed))
    return std::nullopt;
  auto found = rank(typed);
  std::optional<std::u32string> result;
  if (!found.empty() && found.front().probability >= parameters_.threshold)
    result = found.front().word;
  for (Candidate& candidate : found) autocorrect::wipe(candidate.word);
  return result;
}

}  // namespace autocorrect
