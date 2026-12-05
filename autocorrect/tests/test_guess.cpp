#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "corrector/guess.hpp"

using namespace autocorrect;

namespace {

Dictionary make(const std::string& counted) {
  Dictionary d;
  d.load_frequencies(counted);
  std::string words;
  for (std::size_t i = 0; i < counted.size();) {
    const auto space = counted.find(' ', i);
    words += counted.substr(i, space - i) + "\n";
    i = counted.find('\n', space) + 1;
  }
  d.load_words(words, true);
  return d;
}

bool finds(std::u32string_view typo, std::u32string_view word) {
  const Dictionary d = make("house 100\nword 100\n");
  const auto found = candidates(typo, d);
  return found.size() == 1 && found[0].word == word;
}

}  // namespace

TEST_CASE("guess: neighbouring keys", "[guess]") {
  for (const char32_t* pair : {U"qw", U"qa", U"az", U"sx", U"gt", U"gb", U"jm", U"io", U"kl"}) {
    REQUIRE(neighbouring_keys(pair[0], pair[1]));
    REQUIRE(neighbouring_keys(pair[1], pair[0]));
  }
  for (const char32_t* pair : {U"qe", U"ap", U"qz", U"aa", U"a1", U"As", U"tb"})
    REQUIRE_FALSE(neighbouring_keys(pair[0], pair[1]));
}

TEST_CASE("guess: one slip", "[guess]") {
  REQUIRE(finds(U"huose", U"house"));   // swapped
  REQUIRE(finds(U"wrod", U"word"));
  REQUIRE(finds(U"hous", U"house"));    // missing, at the end
  REQUIRE(finds(U"ouse", U"house"));    // missing, at the start
  REQUIRE(finds(U"houuse", U"house"));  // doubled
  REQUIRE(finds(U"houswe", U"house"));  // extra neighbour
  REQUIRE(finds(U"hpouse", U"house"));  // extra, elsewhere
  REQUIRE(finds(U"hoise", U"house"));   // neighbouring key
}

TEST_CASE("guess: not one slip", "[guess]") {
  const Dictionary d = make("house 100\n");
  REQUIRE(candidates(U"hopse", d).empty());   // distant key
  REQUIRE(candidates(U"huoes", d).empty());   // two slips
  REQUIRE(candidates(U"hou", d).empty());
  REQUIRE(candidates(U"Huose", d).empty());   // not lower case
  REQUIRE(candidates(U"huo'se", d).empty());
}

TEST_CASE("guess: candidates are ranked by count and slip", "[guess]") {
  Dictionary d = make("cart 100\ncast 100\ncat 100\n");
  const auto found = candidates(U"catr", d);
  REQUIRE(found.size() == 2);
  REQUIRE(found[0].word == U"cart");  // swapped beats an extra letter
  REQUIRE(found[1].word == U"cat");
  REQUIRE(found[0].score > found[1].score);

  const Dictionary one = make("hello 10\n");
  REQUIRE(candidates(U"helllo", one).size() == 1);  // several routes, listed once

  Dictionary hidden = make("house 100\n");
  hidden.load_words("mouse\n", false);
  hidden.load_words("rouse\n", true);  // suggestable, but no count
  REQUIRE(candidates(U"houes", hidden).size() == 1);
  REQUIRE(candidates(U"mouze", hidden).empty());  // "mouse" may not be offered
}

TEST_CASE("guess: only a clear winner", "[guess]") {
  SECTION("far ahead") {
    const Dictionary d = make("cart 1000\ncat 10\n");
    REQUIRE(guess(U"catr", d) == std::u32string(U"cart"));
  }
  SECTION("exactly the ratio") {
    // swapped weighs 1.0 and an extra neighbouring letter 0.4
    const Dictionary d = make("cart 400\ncat 100\n");
    REQUIRE(guess(U"catr", d, {4, 24, 10.0}) == std::u32string(U"cart"));
  }
  SECTION("too close") {
    const Dictionary d = make("cart 100\ncat 100\n");
    REQUIRE_FALSE(guess(U"catr", d));
    REQUIRE(guess(U"catr", d, {4, 24, 2.0}) == std::u32string(U"cart"));
  }
}

TEST_CASE("guess: rules", "[guess]") {
  Dictionary d = make("the 100\nword 100\n");
  REQUIRE_FALSE(guess(U"teh", d));            // too short, even swapped
  REQUIRE(guess(U"teh", d, {3, 24, 10.0}));
  REQUIRE(guess(U"wrod", d));
  d.load_words("wrod\n", false);
  REQUIRE_FALSE(guess(U"wrod", d));           // a real word
  const Dictionary longer = make("abcdefghijklmnopqrstuvwxy 10\n");
  REQUIRE_FALSE(guess(U"bacdefghijklmnopqrstuvwxy", longer));  // too long
  REQUIRE_FALSE(guess(U"", d));
  REQUIRE_FALSE(guess(U"wr0d", d));
}
