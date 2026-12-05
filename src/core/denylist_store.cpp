#include "denylist_store.hpp"

#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <utility>

#include "default_denylist.hpp"

namespace textlib::core {
namespace {

namespace fs = std::filesystem;

bool read_file(const fs::path& path, std::string& out) {
  std::error_code ec;
  if (!fs::is_regular_file(path, ec)) return false;
  std::ifstream file(path, std::ios::binary);
  if (!file) return false;
  out.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
  return !file.bad();
}

}  // namespace

Status load_denylist(ProcessDenylist& list, const fs::path& defaults,
                     const fs::path& user, const std::vector<std::u32string>& extra) {
  ProcessDenylist loaded;
  std::string text;
  if (defaults.empty())
    text = default_denylist_text();
  else if (!read_file(defaults, text))
    return {ErrorCode::ConfigNotFound};
  if (const Status status = loaded.load_defaults(text); !status.ok()) return status;
  for (const auto& name : extra)
    if (const Status status = loaded.add_default(name, U"application"); !status.ok())
      return status;

  if (!user.empty()) {
    std::error_code ec;
    const bool exists = fs::exists(user, ec);
    if (ec) return {ErrorCode::ConfigNotFound};
    if (exists) {
      if (!read_file(user, text)) return {ErrorCode::ConfigNotFound};
      if (const Status status = loaded.load_user(text); !status.ok()) return status;
    }
  }
  list = std::move(loaded);
  return {};
}

Status save_user_denylist(const ProcessDenylist& list, const fs::path& user) {
  if (user.empty()) return {};
  const Status failed{ErrorCode::ConfigWriteFailed};

  std::error_code ec;
  if (user.has_parent_path()) {
    fs::create_directories(user.parent_path(), ec);
    if (ec) return failed;
  }
  fs::path temporary = user;
  temporary += ".tmp";
  {
    std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
    if (!file) return failed;
    file << list.save_user();
    file.close();
    if (!file) {
      fs::remove(temporary, ec);
      return failed;
    }
  }
  fs::rename(temporary, user, ec);  // replaces an existing file
  if (ec) {
    fs::remove(temporary, ec);
    return failed;
  }
  return {};
}

}  // namespace textlib::core
