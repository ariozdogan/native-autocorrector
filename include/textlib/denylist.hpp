// Per-process denylist. Pure C++: no Win32 headers here.
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include <textlib/status.hpp>

namespace textlib {

// A set of executable names, matched ignoring ASCII case (non-ASCII characters
// must match exactly). Not thread-safe.
//
// The effective list is: shipped defaults, minus the user's removals, plus the
// user's additions.
class ProcessDenylist {
 public:
  struct Entry {
    std::u32string name;      // e.g. U"KeePass.exe"
    std::u32string category;  // e.g. U"password managers", or U"user"
  };

  // Parse UTF-8 config text, replacing the defaults or the user's changes.
  // ConfigInvalid leaves the list unchanged.
  Status load_defaults(std::string_view utf8);
  Status load_user(std::string_view utf8);
  // One more shipped default, which the user can remove like the others. A name
  // already shipped keeps its category. InvalidName as for add().
  Status add_default(std::u32string_view exe, std::u32string_view category);
  std::string save_user() const;  // UTF-8, readable by load_user()

  // InvalidName for empty names, paths, control characters, surrounding blanks
  // or a leading '#', ';' or '['. Adding a listed name is Ok and changes nothing.
  Status add(std::u32string_view exe);
  Status remove(std::u32string_view exe);  // NotListed if absent

  // Accepts a file name or a full path; only the file name is compared.
  bool contains(std::u32string_view exe_or_path) const;
  std::vector<Entry> entries() const;  // effective list, ordered by name

 private:
  // All keyed by the case-folded name.
  std::map<std::u32string, Entry> defaults_;
  std::map<std::u32string, Entry> added_;
  std::map<std::u32string, std::u32string> removed_;  // value: original spelling
};

}  // namespace textlib
