// The known typos and the words to leave alone. Plain C++.
#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>

namespace autocorrect {

// List files are ASCII. Typos are letters and apostrophes; a fix may also hold
// single spaces. Blank lines and lines starting with '#' are skipped. Typos and
// ignored words are matched ignoring case.
class TypoList {
 public:
  TypoList() = default;
  ~TypoList();  // wipes the ignored words, which the user typed
  TypoList(const TypoList&) = default;
  TypoList& operator=(const TypoList&) = default;

  // Lines of "typo -> fix". load() replaces everything but ignored words;
  // add() adds to it, overriding. Both return false and change nothing on a bad
  // line, a typo that is its own fix, or a fix that is itself a listed typo.
  bool load(std::string_view text);
  bool add(std::string_view text);

  // One word per line. False and nothing changed on a bad line.
  bool load_ignored(std::string_view text);
  void ignore(std::u32string_view word);
  bool ignored(std::u32string_view lower) const;

  // The fix for a lower-case word, unless it is ignored.
  std::optional<std::u32string> find(std::u32string_view lower) const;
  std::size_t size() const;

 private:
  std::map<std::u32string, std::u32string> fixes_;
  std::set<std::u32string> ignored_;
};

}  // namespace autocorrect
