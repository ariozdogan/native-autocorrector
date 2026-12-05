#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "app/settings.hpp"

namespace fs = std::filesystem;
using namespace autocorrect;

namespace {

struct TempDir {
  fs::path path = fs::temp_directory_path() /
                  ("autocorrect_" +
                   std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  ~TempDir() {
    std::error_code ignored;
    fs::remove_all(path, ignored);
  }
  void write(const char* name, const char* text) const {
    fs::create_directories(path);
    std::ofstream(path / name, std::ios::binary) << text;
  }
};

}  // namespace

TEST_CASE("settings: the built-in list", "[settings]") {
  TypoList list;
  REQUIRE(list.load(builtin_typos()));
  REQUIRE(list.size() >= 130);
  REQUIRE(list.find(U"teh") == std::u32string(U"the"));
  REQUIRE(list.find(U"recieve") == std::u32string(U"receive"));
  // Real words must never be listed.
  for (const char32_t* word : {U"the", U"form", U"from", U"wont", U"cant", U"its", U"were",
                               U"ill", U"id", U"lets", U"calender", U"well", U"hell"})
    REQUIRE_FALSE(list.find(word));
}

TEST_CASE("settings: loading creates nothing", "[settings][privacy]") {
  const TempDir dir;
  TypoList list;
  const auto result = load_lists(list, dir.path);
  REQUIRE(result.user_typos_ok);
  REQUIRE(result.user_ignored_ok);
  REQUIRE(list.find(U"teh"));
  REQUIRE_FALSE(fs::exists(dir.path));
}

TEST_CASE("settings: the user's files", "[settings]") {
  const TempDir dir;
  TypoList list;

  SECTION("are applied") {
    dir.write(kUserTypos, "wrogn -> wrong\n");
    dir.write(kUserIgnored, "teh\n");
    load_lists(list, dir.path);
    REQUIRE(list.find(U"wrogn") == std::u32string(U"wrong"));
    REQUIRE_FALSE(list.find(U"teh"));
  }
  SECTION("a bad one is left out and reported") {
    dir.write(kUserTypos, "nonsense\n");
    dir.write(kUserIgnored, "adn\n");
    const auto result = load_lists(list, dir.path);
    REQUIRE_FALSE(result.user_typos_ok);
    REQUIRE(result.user_ignored_ok);
    REQUIRE(list.find(U"teh"));
    REQUIRE_FALSE(list.find(U"adn"));
  }
  SECTION("saving an ignored word appends it") {
    dir.write(kUserIgnored, "adn");  // no final newline
    REQUIRE(save_ignored(dir.path, U"teh"));
    load_lists(list, dir.path);
    REQUIRE_FALSE(list.find(U"teh"));
    REQUIRE_FALSE(list.find(U"adn"));
  }
  SECTION("saving creates the folder") {
    REQUIRE(save_ignored(dir.path / "new", U"teh"));
    REQUIRE(fs::exists(dir.path / "new" / kUserIgnored));
  }
  SECTION("only words are saved") {
    REQUIRE_FALSE(save_ignored(dir.path, U""));
    REQUIRE_FALSE(save_ignored(dir.path, U"two words"));
    REQUIRE_FALSE(fs::exists(dir.path));
  }
}
