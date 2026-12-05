#include <catch2/catch_test_macros.hpp>

#include "corrector/typo_list.hpp"

using autocorrect::TypoList;

namespace {
bool fixes(const TypoList& list, std::u32string_view typo, std::u32string_view fix) {
  return list.find(typo) == std::u32string(fix);
}
}  // namespace

TEST_CASE("typos: loading", "[typos]") {
  TypoList list;
  REQUIRE(list.load("\xEF\xBB\xBF# comment\r\n\r\nteh -> the\r\n  Alot  ->  a lot  \ndont -> don't\n"));
  REQUIRE(list.size() == 3);
  REQUIRE(fixes(list, U"teh", U"the"));
  REQUIRE(fixes(list, U"alot", U"a lot"));
  REQUIRE(fixes(list, U"dont", U"don't"));
  REQUIRE_FALSE(list.find(U"the"));
}

TEST_CASE("typos: bad input changes nothing", "[typos]") {
  TypoList list;
  REQUIRE(list.load("teh -> the\n"));
  for (const char* bad : {"adn and\n", "adn ->\n", "-> and\n", "ad n -> and\n",
                          "adn -> an  d\n", "adn2 -> and\n", "adn -> and!\n",
                          "adn -> \xC3\xA9\n", "adn -> ADN\n", "adn -> adn\n",
                          "teh -> the\nadn -> teh\n", "adn -> and\nxx -> adn\n"}) {
    REQUIRE_FALSE(list.load(bad));
    REQUIRE_FALSE(list.add(bad));
  }
  REQUIRE(list.size() == 1);
  REQUIRE(fixes(list, U"teh", U"the"));
}

TEST_CASE("typos: user additions and ignored words", "[typos]") {
  TypoList list;
  REQUIRE(list.load("teh -> the\nadn -> and\n"));

  SECTION("additions add and override") {
    REQUIRE(list.add("jsut -> just\nteh -> tea\n"));
    REQUIRE(fixes(list, U"jsut", U"just"));
    REQUIRE(fixes(list, U"teh", U"tea"));
    REQUIRE(fixes(list, U"adn", U"and"));
  }
  SECTION("an addition cannot create a chain with an existing entry") {
    REQUIRE_FALSE(list.add("xx -> teh\n"));
    REQUIRE_FALSE(list.add("the -> they\n"));
  }
  SECTION("ignored words, in any case") {
    REQUIRE(list.load_ignored("# mine\nTeh\n"));
    REQUIRE_FALSE(list.find(U"teh"));
    list.ignore(U"ADN");
    REQUIRE_FALSE(list.find(U"adn"));
    REQUIRE(list.load("teh -> the\n"));  // ignored words survive reloading
    REQUIRE_FALSE(list.find(U"teh"));
  }
  SECTION("a bad ignore file is rejected whole") {
    REQUIRE_FALSE(list.load_ignored("teh\nnot a word\n"));
    REQUIRE(list.find(U"teh"));
  }
}
