// The built-in typo list and the user's own files. No Windows code.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "corrector/dictionary.hpp"
#include "corrector/typo_list.hpp"

namespace autocorrect {

// autocorrect/data/typos.txt, embedded at build time.
std::string_view builtin_typos();

inline constexpr const char* kUserTypos = "typos.txt";
inline constexpr const char* kUserIgnored = "ignore.txt";

struct LoadResult {
  bool user_typos_ok = true;    // false: the file was unreadable or invalid
  bool user_ignored_ok = true;  // and was left out
};

// The built-in list plus the user's files in `folder`. Missing files are fine.
// Creates and writes nothing.
LoadResult load_lists(TypoList& typos, const std::filesystem::path& folder);

// The word list files, in a folder next to the program.
inline constexpr const char* kFrequencies = "frequency.txt";  // word and count
inline constexpr const char* kSuggestable = "suggest.txt";    // may be offered
inline constexpr const char* kRealWords = "real.txt";         // only left alone
inline constexpr const char* kLeaveAlone = "leave_alone.txt";  // only left alone

// All four files, or nothing: false leaves the dictionary empty.
bool load_dictionary(Dictionary& words, const std::filesystem::path& folder);

// Programs left alone unless the user removes them in denylist.ini, because
// edits there cannot be relied on. Notepad's spell check and autocorrect damage
// them.
std::vector<std::u32string> denied_programs();

// Appends a word to the user's ignore file, creating the folder if needed. Only
// call this when the user asks.
bool save_ignored(const std::filesystem::path& folder, std::u32string_view word);

}  // namespace autocorrect
