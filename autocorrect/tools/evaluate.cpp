// Measures the corrector on made-up and listed typos. It never captures typing.
//
//   autocorrect_evaluate [pairs file]
//
// The optional file holds "$word" lines, each followed by misspellings of it
// (Roger Mitton's format); only those one slip away are counted.
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "app/settings.hpp"
#include "corrector/corrector.hpp"
#include "corrector/guess.hpp"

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
// slip. The seed is fixed, so runs can be compared.
Pairs made_up(const Dictionary& words, std::size_t wanted) {
  std::vector<std::pair<std::uint64_t, std::string>> common;
  for (const auto& line : read_lines(std::string(AUTOCORRECT_WORDS_DIR) + "/" + kFrequencies)) {
    std::string word = line.substr(0, line.find_first_of(" \t"));
    if (word.starts_with("\xEF\xBB\xBF")) word.erase(0, 3);
    if (word.size() >= 3 && lower_word(word) && words.weight(word) > 0)
      common.emplace_back(words.weight(word), word);
  }
  std::sort(common.rbegin(), common.rend());
  common.resize(std::min<std::size_t>(common.size(), 20000));

  // Rank r is picked in proportion to 1 / (10 + r).
  std::vector<double> sums;
  double total = 0;
  for (std::size_t r = 0; r < common.size(); ++r) sums.push_back(total += 1.0 / (10.0 + r));

  std::mt19937 random(1);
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

bool one_slip(const std::string& typo, const std::string& meant, const Dictionary& words) {
  const auto found = candidates(widen(typo), words);
  const auto target = widen(meant);
  return std::any_of(found.begin(), found.end(),
                     [&](const Candidate& c) { return c.word == target; });
}

Pairs listed(const char* path, const Dictionary& words) {
  Pairs out;
  std::string meant;
  for (std::string line : read_lines(path)) {
    std::transform(line.begin(), line.end(), line.begin(), [](char c) {
      return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    });
    if (line.starts_with("$"))
      meant = line.substr(1);
    else if (line.size() >= 3 && lower_word(line) && lower_word(meant) &&
             one_slip(line, meant, words))
      out.emplace_back(line, meant);
  }
  return out;
}

void report(const char* name, const Pairs& pairs, const TypoList& typos,
            const Dictionary& words) {
  std::size_t fixed = 0, wrong = 0;
  for (const auto& [typo, meant] : pairs) {
    const auto result = correct(widen(typo) + U" ", typos, &words);
    if (!result) continue;
    ++(result->replacement == widen(meant) ? fixed : wrong);
  }
  const auto percent = [&](std::size_t n) {
    return pairs.empty() ? 0.0 : 100.0 * static_cast<double>(n) / pairs.size();
  };
  std::printf("%-22s %5zu typos: fixed %5.1f%%, wrongly changed %4.1f%%, left %5.1f%%\n",
              name, pairs.size(), percent(fixed), percent(wrong),
              percent(pairs.size() - fixed - wrong));
}

}  // namespace

int main(int argc, char** argv) {
  Dictionary words;
  TypoList typos;
  if (!load_dictionary(words, AUTOCORRECT_WORDS_DIR) || !typos.load(builtin_typos())) {
    std::puts("The word lists could not be read.");
    return 1;
  }
  report("made-up, guessing only", made_up(words, 4000), TypoList{}, words);
  report("made-up, with list", made_up(words, 4000), typos, words);
  if (argc > 1) {
    const Pairs pairs = listed(argv[1], words);
    report("file, guessing only", pairs, TypoList{}, words);
    report("file, with list", pairs, typos, words);
  }

  std::size_t total = 0, changed = 0;
  std::string examples;
  for (const auto& line : read_lines(AUTOCORRECT_UNCHANGED)) {
    if (line.starts_with("#")) continue;
    for (std::size_t start = 0; start < line.size();) {
      const std::size_t end = std::min(line.find(' ', start), line.size());
      const std::string word = line.substr(start, end - start);
      start = end + 1;
      if (word.empty()) continue;
      ++total;
      if (const auto result = correct(widen(word) + U" ", typos, &words)) {
        ++changed;
        examples += " " + word + ">" + narrow(result->replacement);
      }
    }
  }
  std::printf("words that should stay: %zu, changed %zu (%.1f%%):%s\n", total, changed,
              total == 0 ? 0.0 : 100.0 * changed / total, examples.c_str());
  return 0;
}
