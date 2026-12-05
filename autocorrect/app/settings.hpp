// The built-in typo list and the user's own files. No Windows code.
#pragma once

#include <filesystem>
#include <string_view>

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

// Appends a word to the user's ignore file, creating the folder if needed. Only
// call this when the user asks.
bool save_ignored(const std::filesystem::path& folder, std::u32string_view word);

}  // namespace autocorrect
