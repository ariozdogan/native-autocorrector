// Real words and how common they are. Plain C++. It holds public word lists only,
// never anything the user typed.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace autocorrect {

// Words are lower-case ASCII letters and apostrophes, at most kMaxWord long;
// longer ones are skipped. Blank lines and lines starting with '#' are skipped.
class Dictionary {
 public:
  static constexpr std::size_t kMaxWord = 32;

  // Lines of "word count", the count above zero. False and nothing changed on a
  // bad line or a word that already has a count.
  bool load_frequencies(std::string_view text);
  // One real word per line. `suggestable` words may be offered as fixes. False
  // and nothing changed on a bad line.
  bool load_words(std::string_view text, bool suggestable);

  // True for any loaded word.
  bool known(std::u32string_view lower) const;
  // Zero if there is no count.
  std::uint64_t count(std::u32string_view lower) const;
  // How common `lower` is as a fix: zero unless it is both suggestable and counted.
  std::uint64_t weight(std::string_view lower) const;
  std::size_t size() const;
  // All counts added together.
  std::uint64_t total_count() const;
  // Calls `take(word, count)` for every word that may be offered as a fix.
  template <class Take>
  void for_each_suggestion(Take take) const {
    for (const auto& [word, entry] : words_)
      if (entry.suggestable && entry.count != 0) take(std::string_view(word), entry.count);
  }

 private:
  struct Entry {
    std::uint64_t count = 0;
    bool suggestable = false;
  };
  struct Hash {
    using is_transparent = void;
    std::size_t operator()(std::string_view s) const {
      return std::hash<std::string_view>{}(s);
    }
  };

  const Entry* find(std::u32string_view lower) const;

  std::unordered_map<std::string, Entry, Hash, std::equal_to<>> words_;
};

}  // namespace autocorrect
