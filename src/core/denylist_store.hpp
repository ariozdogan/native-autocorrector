// Pure core: reading and writing the denylist files. Standard library only.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <textlib/textlib.hpp>

namespace textlib::core {

// `defaults` empty: the built-in list. `extra` names are added to the defaults. A
// missing `user` file (or empty path) is fine. ConfigNotFound if a file cannot be
// read, ConfigInvalid if it cannot be parsed, InvalidName for a bad extra name;
// `list` is then unchanged.
Status load_denylist(ProcessDenylist& list, const std::filesystem::path& defaults,
                     const std::filesystem::path& user,
                     const std::vector<std::u32string>& extra = {});

// Writes through a temporary file, so a failure keeps the old file. An empty
// path saves nothing and succeeds.
Status save_user_denylist(const ProcessDenylist& list,
                          const std::filesystem::path& user);

}  // namespace textlib::core
