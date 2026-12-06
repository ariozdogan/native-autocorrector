#include <catch2/catch_test_macros.hpp>

#include <string>

#include "corrector/corrector.hpp"

using namespace autocorrect;

namespace {

bool word(std::u32string_view text, std::size_t start, std::size_t length) {
  const auto w = finished_word(text);
  return w && w->start == start && w->length == length;
}

TypoList list() {
  TypoList t;
  t.load("teh -> the\nalot -> a lot\ndont -> don't\n");
  return t;
}

bool corrects(std::u32string_view text, std::size_t start, std::u32string_view original,
              std::u32string_view replacement) {
  const auto c = correct(text, list());
  return c && c->start == start && c->length == original.size() &&
         c->original == original && c->replacement == replacement;
}

}  // namespace

TEST_CASE("words: finished by a space", "[words]") {
  REQUIRE(word(U" teh ", 1, 3));
  REQUIRE(word(U"in teh ", 3, 3));
  REQUIRE(word(U" don't ", 1, 5));
  REQUIRE(word(U" (teh ", 2, 3));
  REQUIRE(word(U"(teh ", 1, 3));
  REQUIRE(word(U"say \"teh ", 5, 3));
  for (const char32_t* punctuated : {U" teh, ", U" teh. ", U" teh! ", U" teh? ", U" teh; ",
                                     U" teh: ", U" teh... ", U" teh?) ", U" teh\" "})
    REQUIRE(word(punctuated, 1, 3));
}

// What the text holds first may be the end of a longer word whose start was
// never seen, after a click for instance.
TEST_CASE("words: one that starts the text may be a fragment", "[words]") {
  for (const char32_t* text : {U"teh ", U"hing ", U"don't ", U"teh, "})
    REQUIRE_FALSE(finished_word(text));
  REQUIRE_FALSE(correct(U"teh ", list()));
}

TEST_CASE("words: not finished, or not a plain word", "[words]") {
  for (const char32_t* text :
       {U"", U" ", U"teh", U"teh.", U"teh  ", U"teh , ", U", ", U"' ", U"teh2 ",
        U"2teh ", U"www.teh.com ", U"me@teh ", U"/teh ", U"a-teh ", U"x_teh ",
        U"#teh ", U"teh\t ", U"c:\\teh "})
    REQUIRE_FALSE(finished_word(std::u32string(U" ") + text));
}

TEST_CASE("corrector: capital letters", "[corrector]") {
  REQUIRE(corrects(U" teh ", 1, U"teh", U"the"));
  REQUIRE(corrects(U" Teh ", 1, U"Teh", U"The"));
  REQUIRE(corrects(U"so alot, ", 3, U"alot", U"a lot"));
  REQUIRE(corrects(U" Alot ", 1, U"Alot", U"A lot"));
  REQUIRE(corrects(U" Dont ", 1, U"Dont", U"Don't"));
  for (const char32_t* text : {U" TEH ", U" tEh ", U" TEh ", U" teH "})
    REQUIRE_FALSE(correct(text, list()));
}

TEST_CASE("corrector: unlisted words are left alone", "[corrector]") {
  REQUIRE_FALSE(correct(U" the ", list()));
  REQUIRE_FALSE(correct(U" tehh ", list()));
  REQUIRE_FALSE(correct(U" teh", list()));
}

TEST_CASE("corrector: wiping", "[corrector][privacy]") {
  std::u32string s = U"abc";
  wipe(s);
  REQUIRE(s.empty());
}

namespace {

Dictionary small_dictionary() {
  Dictionary d;
  d.load_frequencies("house 5000\nthen 4000\n");
  d.load_words("house\nthen\n", true);
  return d;
}

}  // namespace

TEST_CASE("correct: with a dictionary", "[correct][guess]") {
  const Dictionary words = small_dictionary();
  const NoisyChannel d(words);
  TypoList t = list();

  SECTION("guesses an unlisted lower-case word") {
    const auto c = correct(U"a huose, ", t, &d);
    REQUIRE(c);
    REQUIRE(c->start == 2);
    REQUIRE(c->original == U"huose");
    REQUIRE(c->replacement == U"house");
  }
  SECTION("not without a dictionary") { REQUIRE_FALSE(correct(U" huose ", t)); }
  SECTION("not capitalised or mixed words") {
    for (const char32_t* text : {U" Huose ", U" HUOSE ", U" huOse "})
      REQUIRE_FALSE(correct(text, t, &d));
  }
  SECTION("the typo list comes first") {
    t.add("thne -> there\n");
    REQUIRE(correct(U" thne ", t, &d)->replacement == U"there");
    REQUIRE(correct(U" Teh ", t, &d)->replacement == U"The");
  }
  SECTION("ignored words come before both") {
    t.ignore(U"huose");
    t.ignore(U"teh");
    REQUIRE_FALSE(correct(U" huose ", t, &d));
    REQUIRE_FALSE(correct(U" teh ", t, &d));
  }
}
