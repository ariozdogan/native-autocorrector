#include <textlib/denylist.hpp>
#include <textlib/textlib.hpp>

#include <optional>
#include <utility>

#include "default_denylist.hpp"
#include "utf.hpp"

namespace textlib {
namespace {

std::u32string fold(std::u32string_view s) {
  std::u32string out(s);
  for (char32_t& c : out)
    if (c >= U'A' && c <= U'Z') c += U'a' - U'A';
  return out;
}

std::u32string_view file_name(std::u32string_view path) {
  const auto slash = path.find_last_of(U"/\\");
  return slash == std::u32string_view::npos ? path : path.substr(slash + 1);
}

std::u32string_view trim(std::u32string_view s) {
  constexpr std::u32string_view blank = U" \t\r";
  const auto first = s.find_first_not_of(blank);
  if (first == std::u32string_view::npos) return {};
  return s.substr(first, s.find_last_not_of(blank) - first + 1);
}

bool valid_name(std::u32string_view name) {
  if (name.empty() || trim(name).size() != name.size()) return false;
  if (std::u32string_view(U"#;[").find(name.front()) != std::u32string_view::npos)
    return false;
  for (char32_t c : name) {
    if (c < 0x20 || c == 0x7F || c == U'/' || c == U'\\') return false;
    if ((c >= 0xD800 && c <= 0xDFFF) || c > 0x10FFFF) return false;
  }
  return true;
}

struct Item {
  std::u32string section;
  std::u32string name;
};

// nullopt on malformed input.
std::optional<std::vector<Item>> parse(std::string_view utf8) {
  std::u32string text;
  if (!core::decode_utf8(utf8, text)) return std::nullopt;

  std::u32string_view rest = text;
  if (!rest.empty() && rest.front() == 0xFEFF) rest.remove_prefix(1);

  std::vector<Item> items;
  std::u32string section;
  while (!rest.empty()) {
    const auto end = rest.find(U'\n');
    const auto line = trim(rest.substr(0, end));
    rest.remove_prefix(end == std::u32string_view::npos ? rest.size() : end + 1);

    if (line.empty() || line.front() == U'#' || line.front() == U';') continue;
    if (line.front() == U'[') {
      if (line.back() != U']') return std::nullopt;
      section = trim(line.substr(1, line.size() - 2));
      if (section.empty()) return std::nullopt;
    } else {
      if (section.empty() || !valid_name(line)) return std::nullopt;
      items.push_back({section, std::u32string(line)});
    }
  }
  return items;
}

}  // namespace

Status ProcessDenylist::load_defaults(std::string_view utf8) {
  auto items = parse(utf8);
  if (!items) return {ErrorCode::ConfigInvalid};
  std::map<std::u32string, Entry> loaded;
  for (auto& item : *items) {
    auto key = fold(item.name);
    // The first occurrence of a name wins.
    loaded.try_emplace(std::move(key),
                       Entry{std::move(item.name), std::move(item.section)});
  }
  defaults_ = std::move(loaded);
  return {};
}

Status ProcessDenylist::load_user(std::string_view utf8) {
  auto items = parse(utf8);
  if (!items) return {ErrorCode::ConfigInvalid};
  std::map<std::u32string, Entry> added;
  std::map<std::u32string, std::u32string> removed;
  for (auto& item : *items) {
    const auto section = fold(item.section);
    auto key = fold(item.name);
    if (section == U"add") {
      added.try_emplace(std::move(key), Entry{std::move(item.name), U"user"});
    } else if (section == U"remove") {
      removed.try_emplace(std::move(key), std::move(item.name));
    } else {
      return {ErrorCode::ConfigInvalid};
    }
  }
  for (const auto& [key, entry] : added)
    if (removed.count(key) != 0) return {ErrorCode::ConfigInvalid};
  added_ = std::move(added);
  removed_ = std::move(removed);
  return {};
}

Status ProcessDenylist::add_default(std::u32string_view exe,
                                    std::u32string_view category) {
  if (!valid_name(exe)) return {ErrorCode::InvalidName};
  defaults_.try_emplace(fold(exe),
                        Entry{std::u32string(exe), std::u32string(category)});
  return {};
}

std::string ProcessDenylist::save_user() const {
  std::u32string out = U"[add]\n";
  for (const auto& [key, entry] : added_) out += entry.name + U"\n";
  out += U"[remove]\n";
  for (const auto& [key, name] : removed_) out += name + U"\n";
  return to_utf8(out);
}

Status ProcessDenylist::add(std::u32string_view exe) {
  if (!valid_name(exe)) return {ErrorCode::InvalidName};
  const auto key = fold(exe);
  removed_.erase(key);
  if (defaults_.count(key) == 0)
    added_.try_emplace(key, Entry{std::u32string(exe), U"user"});
  return {};
}

Status ProcessDenylist::remove(std::u32string_view exe) {
  const auto key = fold(exe);
  if (!contains(key)) return {ErrorCode::NotListed};
  added_.erase(key);
  if (const auto it = defaults_.find(key); it != defaults_.end())
    removed_.try_emplace(key, it->second.name);
  return {};
}

bool ProcessDenylist::contains(std::u32string_view exe_or_path) const {
  const auto key = fold(file_name(exe_or_path));
  if (added_.count(key) != 0) return true;
  return defaults_.count(key) != 0 && removed_.count(key) == 0;
}

std::vector<ProcessDenylist::Entry> ProcessDenylist::entries() const {
  std::map<std::u32string, Entry> effective = added_;
  // A default replaces a user addition of the same name, keeping its category.
  for (const auto& [key, entry] : defaults_)
    if (removed_.count(key) == 0) effective.insert_or_assign(key, entry);
  std::vector<Entry> out;
  out.reserve(effective.size());
  for (auto& [key, entry] : effective) out.push_back(std::move(entry));
  return out;
}

namespace core {
namespace {

constexpr char kDefaultDenylist[] = {
#include "default_denylist.inc"
};

}  // namespace

std::string_view default_denylist_text() {
  return {kDefaultDenylist, sizeof(kDefaultDenylist)};
}

}  // namespace core
}  // namespace textlib
