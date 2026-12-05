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
  REQUIRE(word(U"teh ", 0, 3));
  REQUIRE(word(U"in teh ", 3, 3));
  REQUIRE(word(U"don't ", 0, 5));
  REQUIRE(word(U"(teh ", 1, 3));
  REQUIRE(word(U"say \"teh ", 5, 3));
  for (const char32_t* punctuated : {U"teh, ", U"teh. ", U"teh! ", U"teh? ", U"teh; ",
                                     U"teh: ", U"teh... ", U"teh?) ", U"teh\" "})
    REQUIRE(word(punctuated, 0, 3));
}

TEST_CASE("words: not finished, or not a plain word", "[words]") {
  for (const char32_t* text :
       {U"", U" ", U"teh", U"teh.", U"teh  ", U"teh , ", U", ", U"' ", U"teh2 ",
        U"2teh ", U"www.teh.com ", U"me@teh ", U"/teh ", U"a-teh ", U"x_teh ",
        U"#teh ", U"teh\t ", U"c:\\teh "})
    REQUIRE_FALSE(finished_word(text));
}

TEST_CASE("corrector: capital letters", "[corrector]") {
  REQUIRE(corrects(U"teh ", 0, U"teh", U"the"));
  REQUIRE(corrects(U"Teh ", 0, U"Teh", U"The"));
  REQUIRE(corrects(U"so alot, ", 3, U"alot", U"a lot"));
  REQUIRE(corrects(U"Alot ", 0, U"Alot", U"A lot"));
  REQUIRE(corrects(U"Dont ", 0, U"Dont", U"Don't"));
  for (const char32_t* text : {U"TEH ", U"tEh ", U"TEh ", U"teH "})
    REQUIRE_FALSE(correct(text, list()));
}

TEST_CASE("corrector: unlisted words are left alone", "[corrector]") {
  REQUIRE_FALSE(correct(U"the ", list()));
  REQUIRE_FALSE(correct(U"tehh ", list()));
  REQUIRE_FALSE(correct(U"teh", list()));
}

TEST_CASE("corrector: wiping", "[corrector][privacy]") {
  std::u32string s = U"abc";
  wipe(s);
  REQUIRE(s.empty());
}
