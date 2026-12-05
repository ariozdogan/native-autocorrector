#include "typo_list.hpp"

#include <algorithm>
#include <utility>
#include <vector>

#include "corrector.hpp"

namespace autocorrect {
namespace {

bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

bool is_word(std::string_view s) {
  return std::any_of(s.begin(), s.end(), is_letter) &&
         std::all_of(s.begin(), s.end(), [](char c) { return is_letter(c) || c == '\''; });
}

// One or more words separated by single spaces.
bool is_phrase(std::string_view s) {
  while (true) {
    const auto space = s.find(' ');
    if (!is_word(s.substr(0, space))) return false;
    if (space == std::string_view::npos) return true;
    s.remove_prefix(space + 1);
  }
}

std::string_view trim(std::string_view s) {
  const auto first = s.find_first_not_of(" \t\r");
  if (first == std::string_view::npos) return {};
  return s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}

std::u32string widen(std::string_view ascii) { return {ascii.begin(), ascii.end()}; }

// The lines that carry something: trimmed, without blanks, comments or a BOM.
std::vector<std::string_view> lines(std::string_view text) {
  if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
  std::vector<std::string_view> out;
  while (!text.empty()) {
    const auto end = text.find('\n');
    const auto line = trim(text.substr(0, end));
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    if (!line.empty() && line.front() != '#') out.push_back(line);
  }
  return out;
}

using Fixes = std::map<std::u32string, std::u32string>;

bool parse_into(Fixes& fixes, std::string_view text) {
  for (const auto line : lines(text)) {
    const auto arrow = line.find("->");
    if (arrow == std::string_view::npos) return false;
    const auto typo = trim(line.substr(0, arrow));
    const auto fix = trim(line.substr(arrow + 2));
    if (!is_word(typo) || !is_phrase(fix)) return false;
    auto key = lower(widen(typo));
    auto value = widen(fix);
    if (lower(value) == key) return false;
    fixes.insert_or_assign(std::move(key), std::move(value));
  }
  // No fix may contain a typo, or corrections could chain or flip back and forth.
  for (const auto& [typo, fix] : fixes) {
    const std::u32string folded = lower(fix);
    std::u32string_view rest = folded;
    while (!rest.empty()) {
      const auto space = rest.find(U' ');
      if (fixes.count(std::u32string(rest.substr(0, space))) != 0) return false;
      rest.remove_prefix(space == std::u32string_view::npos ? rest.size() : space + 1);
    }
  }
  return true;
}

}  // namespace

bool TypoList::load(std::string_view text) {
  Fixes loaded;
  if (!parse_into(loaded, text)) return false;
  fixes_ = std::move(loaded);
  return true;
}

bool TypoList::add(std::string_view text) {
  Fixes merged = fixes_;
  if (!parse_into(merged, text)) return false;
  fixes_ = std::move(merged);
  return true;
}

bool TypoList::load_ignored(std::string_view text) {
  std::set<std::u32string> loaded = ignored_;
  for (const auto line : lines(text)) {
    if (!is_word(line)) return false;
    loaded.insert(lower(widen(line)));
  }
  ignored_ = std::move(loaded);
  return true;
}

TypoList::~TypoList() {
  while (!ignored_.empty()) {
    auto node = ignored_.extract(ignored_.begin());
    wipe(node.value());
  }
}

bool TypoList::ignored(std::u32string_view lower_word) const {
  std::u32string key(lower_word);
  const bool found = ignored_.count(key) != 0;
  wipe(key);
  return found;
}

void TypoList::ignore(std::u32string_view word) { ignored_.insert(lower(word)); }

std::optional<std::u32string> TypoList::find(std::u32string_view lower_word) const {
  const std::u32string key(lower_word);
  if (ignored_.count(key) != 0) return std::nullopt;
  const auto it = fixes_.find(key);
  if (it == fixes_.end()) return std::nullopt;
  return it->second;
}

std::size_t TypoList::size() const { return fixes_.size(); }

}  // namespace autocorrect
