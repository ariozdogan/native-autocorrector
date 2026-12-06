// Measures the corrector on made-up and listed typos. It never captures typing.
//
//   autocorrect_evaluate [--final] [--sweep] [pairs file]
//
// The data is split in two halves. Settings are chosen on the tuning half only;
// --final measures the other one. --sweep compares thresholds and unknown-word
// chances on the tuning half. The optional file holds "$word" lines, each
// followed by misspellings of it (Roger Mitton's format); only those one slip
// away are counted.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "app/settings.hpp"
#include "corrector/corrector.hpp"
#include "corrector/noisy_channel.hpp"

using namespace autocorrect;

namespace {

using Pairs = std::vector<std::pair<std::string, std::string>>;  // typo, meant

std::u32string widen(const std::string& s) { return {s.begin(), s.end()}; }

std::string narrow(const std::u32string& s) {  // ASCII only
  std::string out;
  for (char32_t c : s) out += static_cast<char>(c);
  return out;
}

std::vector<std::string> read_lines(const std::string& path) {
  std::ifstream file(path);
  std::vector<std::string> out;
  for (std::string line; std::getline(file, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    out.push_back(line);
  }
  return out;
}

bool lower_word(const std::string& s) {
  return !s.empty() &&
         std::all_of(s.begin(), s.end(), [](char c) { return c >= 'a' && c <= 'z'; });
}

// Common words, picked more often the commoner they are, each with one random
// slip. A fixed seed per half, so runs can be compared.
Pairs made_up(const Dictionary& words, unsigned seed, std::size_t wanted) {
  std::vector<std::pair<std::uint64_t, std::string>> common;
  words.for_each_suggestion([&](std::string_view word, std::uint64_t count) {
    const std::string copy(word);
    if (copy.size() >= 3 && lower_word(copy)) common.emplace_back(count, copy);
  });
  std::sort(common.rbegin(), common.rend());
  common.resize(std::min<std::size_t>(common.size(), 20000));

  // Rank r is picked in proportion to 1 / (10 + r).
  std::vector<double> sums;
  double total = 0;
  for (std::size_t r = 0; r < common.size(); ++r) sums.push_back(total += 1.0 / (10.0 + r));

  std::mt19937 random(seed);
  const auto below = [&](std::size_t n) { return static_cast<std::size_t>(random() % n); };
  Pairs out;
  while (!common.empty() && out.size() < wanted) {
    const double at = total * (random() / 4294967296.0);
    const auto rank = std::upper_bound(sums.begin(), sums.end(), at) - sums.begin();
    const std::string& meant = common[std::min<std::size_t>(rank, common.size() - 1)].second;
    std::string typo = meant;
    const std::size_t i = below(typo.size());
    std::string near;
    for (char c = 'a'; c <= 'z'; ++c)
      if (neighbouring_keys(static_cast<char32_t>(typo[i]), static_cast<char32_t>(c)))
        near += c;
    switch (below(4)) {
      case 0:
        if (i + 1 >= typo.size()) continue;
        std::swap(typo[i], typo[i + 1]);
        break;
      case 1: typo.erase(i, 1); break;
      case 2: {
        const std::string extra = near + typo[i];
        typo.insert(i, 1, extra[below(extra.size())]);
        break;
      }
      default: typo[i] = near[below(near.size())]; break;
    }
    if (typo != meant && typo.size() >= 3 && !words.known(widen(typo)))
      out.emplace_back(typo, meant);
  }
  return out;
}

// Pairs from the file that are one slip apart. Intended words are dealt out to
// the two halves in turn, so that no word is in both.
Pairs listed(const char* path, const Dictionary& words, const NoisyChannel& channel,
             int half) {
  std::set<std::pair<std::string, std::string>> all;  // meant, typo
  std::string meant;
  for (std::string line : read_lines(path)) {
    std::transform(line.begin(), line.end(), line.begin(), [](char c) {
      return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    });
    if (line.starts_with("$"))
      meant = line.substr(1);
    else if (line.size() >= 3 && lower_word(line) && lower_word(meant) && line != meant &&
             words.weight(meant) > 0 &&
             channel.likelihood(widen(line), widen(meant)) > 0)
      all.emplace(meant, line);
  }
  Pairs out;
  std::string previous;
  int index = -1;
  for (const auto& [target, typo] : all) {
    if (target != previous) ++index, previous = target;
    if (index % 2 == half) out.emplace_back(typo, target);
  }
  return out;
}

std::vector<std::string> word_list(const char* path) {
  std::vector<std::string> out;
  for (const auto& line : read_lines(path)) {
    if (line.starts_with("#")) continue;
    for (std::size_t start = 0; start < line.size();) {
      const std::size_t end = std::min(line.find(' ', start), line.size());
      if (end > start) out.push_back(line.substr(start, end - start));
      start = end + 1;
    }
  }
  return out;
}

double percent(std::size_t n, std::size_t of) {
  return of == 0 ? 0.0 : 100.0 * static_cast<double>(n) / static_cast<double>(of);
}

struct Result {
  double fixed = 0, wrong = 0;
};

Result corrected(const Pairs& pairs, const TypoList& typos, const NoisyChannel& channel) {
  std::size_t fixed = 0, wrong = 0;
  for (const auto& [typo, meant] : pairs) {
    // The leading space: a word that starts the text is never corrected.
    const auto result = correct(U" " + widen(typo) + U" ", typos, &channel);
    if (result) ++(result->replacement == widen(meant) ? fixed : wrong);
  }
  return {percent(fixed, pairs.size()), percent(wrong, pairs.size())};
}

void report(const char* name, const Pairs& pairs, const TypoList& typos,
            const NoisyChannel& channel) {
  // How well candidates are ordered, whether or not anything would be changed.
  std::size_t first = 0, three = 0;
  for (const auto& [typo, meant] : pairs) {
    const auto found = channel.rank(widen(typo));
    for (std::size_t i = 0; i < found.size() && i < 3; ++i)
      if (found[i].word == widen(meant)) {
        first += i == 0;
        ++three;
      }
  }
  const Result alone = corrected(pairs, TypoList{}, channel);
  const Result both = corrected(pairs, typos, channel);
  std::printf(
      "%-8s %5zu typos | ranked first %5.1f%%, in top three %5.1f%% | "
      "guessing: fixed %5.1f%%, wrong %4.1f%% | with list: fixed %5.1f%%, wrong %4.1f%%\n",
      name, pairs.size(), percent(first, pairs.size()), percent(three, pairs.size()),
      alone.fixed, alone.wrong, both.fixed, both.wrong);
}

// Returns the share changed, and describes the changes in `examples`.
double unchanged(const std::vector<std::string>& list, const TypoList& typos,
                 const NoisyChannel& channel, std::string* examples) {
  std::size_t changed = 0;
  for (const auto& word : list)
    if (const auto result = correct(U" " + widen(word) + U" ", typos, &channel)) {
      ++changed;
      if (examples != nullptr) *examples += " " + word + ">" + narrow(result->replacement);
    }
  return percent(changed, list.size());
}

}  // namespace

int main(int argc, char** argv) {
  bool final_half = false, sweep = false;
  const char* file = nullptr;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--final") == 0)
      final_half = true;
    else if (std::strcmp(argv[i], "--sweep") == 0)
      sweep = true;
    else
      file = argv[i];
  }

  Dictionary words;
  TypoList typos;
  if (!load_dictionary(words, AUTOCORRECT_WORDS_DIR) || !typos.load(builtin_typos())) {
    std::puts("The word lists could not be read.");
    return 1;
  }
  const NoisyChannel channel(words);
  const int half = final_half && !sweep ? 1 : 0;
  const Pairs synthetic = made_up(words, half == 0 ? 1 : 2, 4000);
  const Pairs pairs = file != nullptr ? listed(file, words, channel, half) : Pairs{};
  const auto stay = word_list(half == 0 ? AUTOCORRECT_UNCHANGED : AUTOCORRECT_UNCHANGED_FINAL);

  if (sweep) {
    std::puts("unknown threshold | made-up fixed wrong | file fixed wrong | changed");
    for (const double unknown : {0.001, 0.003, 0.01, 0.03})
      for (const double threshold : {0.5, 0.8, 0.9, 0.95}) {
        ChannelParameters p;
        p.unknown_word = unknown;
        p.threshold = threshold;
        const NoisyChannel tried(words, p);
        const Result a = corrected(synthetic, TypoList{}, tried);
        const Result b = corrected(pairs, TypoList{}, tried);
        std::printf("%7.3f %9.2f | %7.1f %5.1f | %6.1f %5.1f | %5.1f\n", unknown, threshold,
                    a.fixed, a.wrong, b.fixed, b.wrong,
                    unchanged(stay, TypoList{}, tried, nullptr));
      }
    return 0;
  }

  std::printf("%s half\n", half == 0 ? "tuning" : "final");
  report("made-up", synthetic, typos, channel);
  if (file != nullptr) report("file", pairs, typos, channel);
  std::string examples;
  const double share = unchanged(stay, typos, channel, &examples);
  std::printf("words that should stay: %zu, changed %.1f%%:%s\n", stay.size(), share,
              examples.c_str());
  return 0;
}
