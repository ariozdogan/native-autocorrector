#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>

#include "corrector/noisy_channel.hpp"

using namespace autocorrect;

namespace {

// Every word in `counted` ("word count" lines) may be offered.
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

bool offers(std::u32string_view typed, std::u32string_view word) {
  const Dictionary d = make("house 100\nword 100\n");
  const auto found = NoisyChannel(d).rank(typed);
  return found.size() == 1 && found[0].word == word;
}

}  // namespace

TEST_CASE("channel: neighbouring keys", "[channel]") {
  for (const char32_t* pair : {U"qw", U"qa", U"az", U"sx", U"gt", U"gb", U"jm", U"io", U"kl"}) {
    REQUIRE(neighbouring_keys(pair[0], pair[1]));
    REQUIRE(neighbouring_keys(pair[1], pair[0]));
  }
  for (const char32_t* pair : {U"qe", U"ap", U"qz", U"aa", U"a1", U"As", U"tb"})
    REQUIRE_FALSE(neighbouring_keys(pair[0], pair[1]));
}

TEST_CASE("channel: how likely each slip is", "[channel]") {
  const Dictionary d = make("house 100\n");
  const NoisyChannel c(d);
  const auto p = [&](std::u32string_view typed, std::u32string_view meant) {
    return c.likelihood(typed, meant);
  };

  SECTION("no slip") { REQUIRE(p(U"cat", U"cat") == 1.0 - ChannelParameters{}.error_rate); }
  SECTION("each kind is possible") {
    REQUIRE(p(U"huose", U"house") > 0);   // swapped
    REQUIRE(p(U"huse", U"house") > 0);    // missing
    REQUIRE(p(U"houswe", U"house") > 0);  // extra
    REQUIRE(p(U"hopse", U"house") > 0);   // wrong, even a distant key
  }
  SECTION("two slips are not") {
    REQUIRE(p(U"huoes", U"house") == 0);
    REQUIRE(p(U"hus", U"house") == 0);
    REQUIRE(p(U"dog", U"cat") == 0);
  }
  SECTION("a wrong letter: neighbour, then vowel, then any other") {
    REQUIRE(p(U"cst", U"cat") > p(U"cet", U"cat"));
    REQUIRE(p(U"cet", U"cat") > p(U"cmt", U"cat"));
  }
  SECTION("doubled letters slip more") {
    REQUIRE(p(U"helo", U"hello") > p(U"hell", U"hello"));
    REQUIRE(p(U"housse", U"house") > p(U"housbe", U"house"));
    REQUIRE(p(U"helllo", U"hello") > p(U"helklo", U"hello"));
    REQUIRE(p(U"houswe", U"house") > p(U"houspe", U"house"));  // a neighbour too
  }
  SECTION("only lower-case letters") {
    REQUIRE(p(U"Huose", U"house") == 0);
    REQUIRE(p(U"dont", U"don't") == 0);
    REQUIRE(p(U"", U"a") == 0);
  }
}

TEST_CASE("channel: the chances of slips add up", "[channel]") {
  const Dictionary d = make("house 100\n");
  const NoisyChannel c(d);
  for (const std::u32string word : {U"word", U"hello", U"aaaa", U"queue", U"a"}) {
    std::set<std::u32string> typed;
    for (std::size_t i = 0; i <= word.size(); ++i) {
      for (char32_t letter = U'a'; letter <= U'z'; ++letter) {
        std::u32string longer = word;
        typed.insert(longer.insert(i, 1, letter));
        if (i < word.size()) {
          std::u32string other = word;
          other[i] = letter;
          typed.insert(other);
        }
      }
      if (i < word.size()) {
        std::u32string shorter = word;
        typed.insert(shorter.erase(i, 1));
      }
      if (i + 1 < word.size()) {
        std::u32string swapped = word;
        std::swap(swapped[i], swapped[i + 1]);
        typed.insert(swapped);
      }
    }
    typed.erase(word);
    typed.erase(U"");
    double total = 0;
    for (const auto& t : typed) total += c.likelihood(t, word);
    REQUIRE(total <= ChannelParameters{}.error_rate + 1e-12);
    if (word == U"word") REQUIRE(total > 0.9 * ChannelParameters{}.error_rate);
  }
}

TEST_CASE("channel: letter model", "[channel]") {
  LetterModel m;
  for (const char* w : {"the", "then", "there", "thing", "sing", "ring", "bring", "hat"})
    m.add(w);
  m.add("don't");  // skipped
  REQUIRE(m.probability(U"thin") > m.probability(U"xqzv"));
  REQUIRE(m.probability(U"xqzv") > 0);
  REQUIRE(m.probability(U"thing") <= 1);
  REQUIRE(m.probability(U"Thing") == 0);
  REQUIRE(m.probability(U"don't") == 0);
  REQUIRE(m.probability(U"") == 0);
}

TEST_CASE("channel: candidates", "[channel]") {
  REQUIRE(offers(U"huose", U"house"));
  REQUIRE(offers(U"wrod", U"word"));
  REQUIRE(offers(U"hous", U"house"));
  REQUIRE(offers(U"ouse", U"house"));
  REQUIRE(offers(U"houuse", U"house"));
  REQUIRE(offers(U"hpouse", U"house"));
  REQUIRE(offers(U"hoise", U"house"));
  REQUIRE(offers(U"hopse", U"house"));

  Dictionary d = make("house 100\n");
  d.load_words("mouse\n", false);
  d.load_words("rouse\n", true);  // may be offered, but has no count
  const NoisyChannel c(d);
  REQUIRE(c.rank(U"houes").size() == 1);
  REQUIRE(c.rank(U"mouze").empty());
  REQUIRE(c.rank(U"huoes").empty());
  REQUIRE(c.rank(U"Huose").empty());
  REQUIRE(c.rank(U"huo'se").empty());
  REQUIRE(c.rank(U"house").empty());
}

TEST_CASE("channel: ranking", "[channel]") {
  SECTION("with equal slips the commoner word wins") {
    const Dictionary d = make("cast 100\ncart 900\n");
    const auto found = NoisyChannel(d).rank(U"caxt");
    REQUIRE(found.size() == 2);
    REQUIRE(found[0].probability > found[1].probability);
  }
  SECTION("with equal counts the likelier slip wins") {
    const Dictionary d = make("cart 100\ncat 100\n");
    const auto found = NoisyChannel(d).rank(U"catr");
    REQUIRE(found.size() == 2);
    REQUIRE(found[0].word == U"cart");  // swapped, rather than an extra letter
  }
  SECTION("shares leave room for an unknown word") {
    const Dictionary d = make("cart 100\ncat 100\n");
    const auto found = NoisyChannel(d).rank(U"catr");
    REQUIRE(found[0].probability + found[1].probability < 1.0);
    REQUIRE(found[1].probability > 0);
  }
}

TEST_CASE("channel: guessing", "[channel]") {
  Dictionary d = make("cart 100\ncat 100\nthe 100\n");
  const double share = NoisyChannel(d).rank(U"catr").at(0).probability;
  const auto with = [&](double threshold, double unknown) {
    ChannelParameters p;
    p.threshold = threshold;
    p.unknown_word = unknown;
    return NoisyChannel(d, p).guess(U"catr");
  };

  SECTION("needs the threshold") {
    REQUIRE(with(share - 0.001, 0.003) == std::u32string(U"cart"));
    REQUIRE_FALSE(with(share + 0.001, 0.003));
  }
  SECTION("an unknown word can be likelier") { REQUIRE_FALSE(with(0.5, 1e12)); }
  SECTION("length limits") {
    REQUIRE_FALSE(NoisyChannel(d).guess(U"teh"));
    ChannelParameters p;
    p.min_length = 3;
    REQUIRE(NoisyChannel(d, p).guess(U"teh") == std::u32string(U"the"));
    const Dictionary longer = make("abcdefghijklmnopqrstuvwxy 10\n");
    REQUIRE_FALSE(NoisyChannel(longer).guess(U"bacdefghijklmnopqrstuvwxy"));
  }
  SECTION("real words are left alone") {
    d.load_words("catr\n", false);
    REQUIRE_FALSE(NoisyChannel(d).guess(U"catr"));
  }
}
