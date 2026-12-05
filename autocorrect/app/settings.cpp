#include "settings.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

namespace autocorrect {
namespace {

namespace fs = std::filesystem;

constexpr char kBuiltinTypos[] = {
#include "builtin_typos.inc"
};

// True if the file is missing, or was read and accepted.
template <class Load>
bool load_file(const fs::path& path, Load load) {
  std::error_code ec;
  const bool exists = fs::exists(path, ec);
  if (ec) return false;
  if (!exists) return true;
  std::ifstream file(path, std::ios::binary);
  if (!file) return false;
  const std::string text{std::istreambuf_iterator<char>(file),
                         std::istreambuf_iterator<char>()};
  return !file.bad() && load(text);
}

}  // namespace

std::string_view builtin_typos() { return {kBuiltinTypos, sizeof(kBuiltinTypos)}; }

LoadResult load_lists(TypoList& typos, const fs::path& folder) {
  typos.load(builtin_typos());
  LoadResult result;
  result.user_typos_ok = load_file(
      folder / kUserTypos, [&](const std::string& text) { return typos.add(text); });
  result.user_ignored_ok = load_file(folder / kUserIgnored, [&](const std::string& text) {
    return typos.load_ignored(text);
  });
  return result;
}

bool load_dictionary(Dictionary& words, const fs::path& folder) {
  Dictionary loaded;
  // Unlike the user's files, all of these must be there.
  const auto required = [&](const char* name, auto load) {
    std::error_code ec;
    return fs::exists(folder / name, ec) && load_file(folder / name, load);
  };
  const auto list = [&](bool suggestable) {
    return [&loaded, suggestable](const std::string& text) {
      return loaded.load_words(text, suggestable);
    };
  };
  const bool ok = required(kFrequencies,
                           [&](const std::string& text) {
                             return loaded.load_frequencies(text);
                           }) &&
                  required(kSuggestable, list(true)) &&
                  required(kRealWords, list(false)) &&
                  required(kLeaveAlone, list(false));
  words = ok ? std::move(loaded) : Dictionary{};
  return ok;
}

std::vector<std::u32string> denied_programs() { return {U"notepad.exe"}; }

bool save_ignored(const fs::path& folder, std::u32string_view word) {
  const auto allowed = [](char32_t c) {
    return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c == U'\'';
  };
  if (word.empty() || !std::all_of(word.begin(), word.end(), allowed)) return false;

  std::error_code ec;
  fs::create_directories(folder, ec);
  if (ec) return false;
  const fs::path path = folder / kUserIgnored;
  bool needs_newline = false;
  if (std::ifstream existing(path, std::ios::binary | std::ios::ate);
      existing && existing.tellg() > 0) {
    existing.seekg(-1, std::ios::end);
    needs_newline = existing.get() != '\n';
  }
  std::ofstream file(path, std::ios::binary | std::ios::app);
  if (needs_newline) file << '\n';
  for (char32_t c : word) file << static_cast<char>(c);
  file << '\n';
  file.close();
  return !file.fail();
}

}  // namespace autocorrect
