#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "core/denylist_store.hpp"

namespace fs = std::filesystem;
using textlib::ErrorCode;
using textlib::ProcessDenylist;
using textlib::core::load_denylist;
using textlib::core::save_user_denylist;

namespace {

struct TempDir {
  fs::path path = fs::temp_directory_path() /
                  ("textlib_store_" +
                   std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  TempDir() { fs::create_directories(path); }
  ~TempDir() {
    std::error_code ignored;
    fs::remove_all(path, ignored);
  }
  fs::path write(const char* name, const char* text) const {
    std::ofstream(path / name, std::ios::binary) << text;
    return path / name;
  }
};

}  // namespace

TEST_CASE("store: loading", "[store]") {
  const TempDir dir;
  ProcessDenylist list;
  list.add(U"previous.exe");

  SECTION("an empty defaults path uses the built-in list") {
    REQUIRE(load_denylist(list, {}, {}).ok());
    REQUIRE(list.contains(U"cmd.exe"));
    REQUIRE_FALSE(list.contains(U"previous.exe"));
  }

  SECTION("a configured defaults file replaces the built-in list") {
    REQUIRE(load_denylist(list, dir.write("d.ini", "[a]\nfoo.exe\n"), {}).ok());
    REQUIRE(list.contains(U"foo.exe"));
    REQUIRE_FALSE(list.contains(U"cmd.exe"));
  }

  SECTION("a missing or invalid defaults file fails and changes nothing") {
    REQUIRE(load_denylist(list, dir.path / "none.ini", {}).code ==
            ErrorCode::ConfigNotFound);
    REQUIRE(load_denylist(list, dir.path, {}).code == ErrorCode::ConfigNotFound);
    REQUIRE(load_denylist(list, dir.write("bad.ini", "orphan.exe\n"), {}).code ==
            ErrorCode::ConfigInvalid);
    REQUIRE(list.contains(U"previous.exe"));
    REQUIRE_FALSE(list.contains(U"cmd.exe"));
  }

  SECTION("a missing user file is fine") {
    REQUIRE(load_denylist(list, {}, dir.path / "none.ini").ok());
    REQUIRE(list.contains(U"cmd.exe"));
  }

  SECTION("an invalid user file fails and changes nothing") {
    REQUIRE(load_denylist(list, {}, dir.write("u.ini", "[games]\nx.exe\n")).code ==
            ErrorCode::ConfigInvalid);
    REQUIRE(list.contains(U"previous.exe"));
  }
}

TEST_CASE("store: saving", "[store]") {
  const TempDir dir;
  ProcessDenylist list;
  REQUIRE(load_denylist(list, {}, {}).ok());
  list.add(U"Ä\U0001F600.exe");
  list.remove(U"cmd.exe");
  const fs::path user = dir.path / "sub" / "user.ini";

  SECTION("saved changes load again, and saving twice works") {
    REQUIRE(save_user_denylist(list, user).ok());
    list.add(U"second.exe");
    REQUIRE(save_user_denylist(list, user).ok());
    ProcessDenylist again;
    REQUIRE(load_denylist(again, {}, user).ok());
    REQUIRE(again.contains(U"Ä\U0001F600.exe"));
    REQUIRE(again.contains(U"second.exe"));
    REQUIRE_FALSE(again.contains(U"cmd.exe"));
  }

  SECTION("an empty path saves nothing") { REQUIRE(save_user_denylist(list, {}).ok()); }

  SECTION("a failed save keeps the old file") {
    REQUIRE(save_user_denylist(list, user).ok());
    fs::path blocker = user;
    blocker += ".tmp";
    fs::create_directories(blocker);  // the temporary file cannot be written
    list.add(U"second.exe");
    REQUIRE(save_user_denylist(list, user).code == ErrorCode::ConfigWriteFailed);
    ProcessDenylist again;
    REQUIRE(load_denylist(again, {}, user).ok());
    REQUIRE_FALSE(again.contains(U"second.exe"));
    REQUIRE_FALSE(again.contains(U"cmd.exe"));
  }
}
