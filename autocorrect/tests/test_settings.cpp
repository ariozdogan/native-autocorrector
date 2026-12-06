#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include <textlib/textlib.hpp>

#include "app/settings.hpp"
#include "corrector/corrector.hpp"
#include "corrector/noisy_channel.hpp"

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

TEST_CASE("settings: word list files", "[settings][words]") {
  const TempDir dir;
  Dictionary words;
  const auto write_all = [&] {
    dir.write(kFrequencies, "house 50\n");
    dir.write(kSuggestable, "house\n");
    dir.write(kRealWords, "hose\n");
    dir.write(kLeaveAlone, "async\n");
  };

  SECTION("all four are loaded") {
    write_all();
    REQUIRE(load_dictionary(words, dir.path));
    REQUIRE(words.weight("house") == 50);
    REQUIRE(words.known(U"hose"));
    REQUIRE(words.known(U"async"));
  }
  SECTION("a missing one means none") {
    write_all();
    fs::remove(dir.path / kRealWords);
    REQUIRE_FALSE(load_dictionary(words, dir.path));
    REQUIRE(words.size() == 0);
  }
  SECTION("a bad one means none") {
    write_all();
    dir.write(kLeaveAlone, "two words\n");
    REQUIRE_FALSE(load_dictionary(words, dir.path));
    REQUIRE(words.size() == 0);
  }
  SECTION("nothing is created") {
    REQUIRE_FALSE(load_dictionary(words, dir.path));
    REQUIRE_FALSE(fs::exists(dir.path));
  }
}

TEST_CASE("settings: the shipped word lists", "[settings][words]") {
  Dictionary words;
  REQUIRE(load_dictionary(words, AUTOCORRECT_WORDS_DIR));
  REQUIRE(words.size() > 150000);
  for (const char32_t* real : {U"the", U"calendar", U"colour", U"color", U"don't",
                               U"async", U"const", U"calender"})
    REQUIRE(words.known(real));
  for (const char32_t* typo : {U"teh", U"hte", U"adn", U"recieve", U"becuase"})
    REQUIRE_FALSE(words.known(typo));
  REQUIRE(words.weight("because") > 0);
  REQUIRE(words.known(U"shit"));  // real, but never offered
  REQUIRE(words.weight("shit") == 0);
  const NoisyChannel channel(words);
  REQUIRE(channel.guess(U"becuase") == std::u32string(U"because"));
  REQUIRE(channel.guess(U"definately") == std::u32string(U"definitely"));
  REQUIRE_FALSE(channel.guess(U"async"));

  TypoList typos;
  REQUIRE(typos.load(builtin_typos()));
  REQUIRE(correct(U" becuase ", typos, &channel));
}

TEST_CASE("settings: programs left alone", "[settings]") {
  textlib::ProcessDenylist list;
  for (const auto& name : denied_programs())
    REQUIRE(list.add_default(name, U"application").ok());
  REQUIRE(list.contains(U"C:\\Windows\\notepad.exe"));
  REQUIRE(list.contains(U"Notepad.exe"));
}
