#include "dictionary.hpp"

#include <array>
#include <charconv>
#include <unordered_set>
#include <utility>
#include <vector>

namespace autocorrect {
namespace {

bool is_word(std::string_view s) {
  if (s.empty()) return false;
  for (char c : s)
    if (!((c >= 'a' && c <= 'z') || c == '\'')) return false;
  return true;
}

std::string_view trim(std::string_view s) {
  const auto first = s.find_first_not_of(" \t\r");
  if (first == std::string_view::npos) return {};
  return s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}

// Calls `take` with each line that carries something; false as soon as it does.
template <class Take>
bool each_line(std::string_view text, Take take) {
  if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
  while (!text.empty()) {
    const auto end = text.find('\n');
    const auto line = trim(text.substr(0, end));
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    if (!line.empty() && line.front() != '#' && !take(line)) return false;
  }
  return true;
}

}  // namespace

bool Dictionary::load_frequencies(std::string_view text) {
  std::vector<std::pair<std::string_view, std::uint64_t>> parsed;
  std::unordered_set<std::string_view> seen;
  const bool ok = each_line(text, [&](std::string_view line) {
    const auto space = line.find_first_of(" \t");
    if (space == std::string_view::npos) return false;
    const auto word = line.substr(0, space);
    const auto number = trim(line.substr(space));
    std::uint64_t count = 0;
    const char* const end = number.data() + number.size();
    const auto [stop, error] = std::from_chars(number.data(), end, count);
    if (!is_word(word) || error != std::errc{} || stop != end || count == 0) return false;
    if (word.size() > kMaxWord) return true;
    const auto existing = words_.find(word);
    if (existing != words_.end() && existing->second.count != 0) return false;
    if (!seen.insert(word).second) return false;
    parsed.emplace_back(word, count);
    return true;
  });
  if (!ok) return false;
  for (const auto& [word, count] : parsed) words_[std::string(word)].count = count;
  return true;
}

bool Dictionary::load_words(std::string_view text, bool suggestable) {
  std::vector<std::string_view> parsed;
  const bool ok = each_line(text, [&](std::string_view line) {
    if (!is_word(line)) return false;
    if (line.size() <= kMaxWord) parsed.push_back(line);
    return true;
  });
  if (!ok) return false;
  for (const auto word : parsed) words_[std::string(word)].suggestable |= suggestable;
  return true;
}

// `lower` may be something the user typed, so the copy made for the lookup stays
// on the stack and is wiped.
const Dictionary::Entry* Dictionary::find(std::u32string_view lower) const {
  if (lower.empty() || lower.size() > kMaxWord) return nullptr;
  std::array<char, kMaxWord> key{};
  bool ascii = true;
  for (std::size_t i = 0; i < lower.size(); ++i) {
    ascii = ascii && lower[i] < 0x80;
    key[i] = static_cast<char>(lower[i] & 0x7F);
  }
  const auto it = ascii ? words_.find(std::string_view(key.data(), lower.size()))
                        : words_.end();
  volatile char* p = key.data();
  for (std::size_t i = 0; i < key.size(); ++i) p[i] = '\0';
  return it == words_.end() ? nullptr : &it->second;
}

bool Dictionary::known(std::u32string_view lower) const { return find(lower) != nullptr; }

std::uint64_t Dictionary::count(std::u32string_view lower) const {
  const Entry* entry = find(lower);
  return entry != nullptr ? entry->count : 0;
}

std::uint64_t Dictionary::weight(std::string_view lower) const {
  const auto it = words_.find(lower);
  return it != words_.end() && it->second.suggestable ? it->second.count : 0;
}

std::uint64_t Dictionary::total_count() const {
  std::uint64_t total = 0;
  for (const auto& [word, entry] : words_) total += entry.count;
  return total;
}

std::size_t Dictionary::size() const { return words_.size(); }

}  // namespace autocorrect
