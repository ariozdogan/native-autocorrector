#include <catch2/catch_test_macros.hpp>

#include <string>

#include "corrector/dictionary.hpp"

using namespace autocorrect;

TEST_CASE("dictionary: frequencies", "[dictionary]") {
  Dictionary d;

  SECTION("either line ending, tabs, comments and a BOM") {
    REQUIRE(d.load_frequencies("\xEF\xBB\xBFthe 23135851162\r\n# note\n\ndon't\t300000\n"));
    REQUIRE(d.size() == 2);
    REQUIRE(d.count(U"the") == 23135851162u);
    REQUIRE(d.count(U"don't") == 300000);
    REQUIRE(d.known(U"the"));
  }
  SECTION("bad input changes nothing") {
    REQUIRE(d.load_frequencies("the 5\n"));
    for (const char* bad : {"cat\n", "cat x\n", "cat 0\n", "cat -1\n", "cat 5 6\n",
                            "Cat 5\n", "c4t 5\n", "cat 99999999999999999999999\n",
                            "cat 5\ncat 6\n", "dog 1\nthe 9\n"}) {
      REQUIRE_FALSE(d.load_frequencies(bad));
      REQUIRE(d.size() == 1);
      REQUIRE(d.count(U"the") == 5);
    }
  }
}

TEST_CASE("dictionary: word lists", "[dictionary]") {
  Dictionary d;
  REQUIRE(d.load_frequencies("house 50\nhose 20\nzzz 5\n"));
  REQUIRE(d.load_words("house\r\nrare\n", true));
  REQUIRE(d.load_words("hose\nhouse\n", false));

  REQUIRE(d.known(U"rare"));
  REQUIRE(d.known(U"hose"));
  REQUIRE_FALSE(d.known(U"mouse"));
  REQUIRE(d.size() == 4);
  REQUIRE(d.weight("house") == 50);  // stays suggestable
  REQUIRE(d.weight("hose") == 0);    // not suggestable
  REQUIRE(d.weight("zzz") == 0);     // not suggestable
  REQUIRE(d.weight("rare") == 0);    // no count
  REQUIRE(d.count(U"hose") == 20);

  REQUIRE_FALSE(d.load_words("fine\nnot fine\n", true));
  REQUIRE_FALSE(d.known(U"fine"));
}

TEST_CASE("dictionary: long and non-ASCII words", "[dictionary]") {
  Dictionary d;
  const std::string longest(Dictionary::kMaxWord, 'a');
  const std::string too_long(Dictionary::kMaxWord + 1, 'b');
  REQUIRE(d.load_words(longest + "\n" + too_long + "\n", true));
  REQUIRE(d.size() == 1);
  REQUIRE(d.known(std::u32string(longest.begin(), longest.end())));
  REQUIRE_FALSE(d.known(std::u32string(too_long.begin(), too_long.end())));
  REQUIRE_FALSE(d.known(U"café"));
  REQUIRE_FALSE(d.known(U""));
}

TEST_CASE("dictionary: totals and suggestions", "[dictionary]") {
  Dictionary d;
  REQUIRE(d.load_frequencies("house 50\nhose 20\n"));
  REQUIRE(d.load_words("house\nrare\n", true));
  REQUIRE(d.total_count() == 70);
  std::size_t offered = 0;
  d.for_each_suggestion([&](std::string_view word, std::uint64_t count) {
    ++offered;
    REQUIRE(word == "house");
    REQUIRE(count == 50);
  });
  REQUIRE(offered == 1);
}
