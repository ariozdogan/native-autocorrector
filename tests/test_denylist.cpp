#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>

#include <textlib/textlib.hpp>

#include "core/default_denylist.hpp"

using textlib::ErrorCode;
using textlib::ProcessDenylist;

namespace {

constexpr const char* kDefaults =
    "[terminals]\n"
    "cmd.exe\n"
    "[password managers]\n"
    "KeePass.exe\n";

ProcessDenylist with_defaults() {
  ProcessDenylist d;
  d.load_defaults(kDefaults);
  return d;
}

// Category of `name` (exact spelling), or empty if it is not listed.
std::u32string category(const ProcessDenylist& d, std::u32string_view name) {
  for (const auto& e : d.entries())
    if (e.name == name) return e.category;
  return {};
}

std::string read_file(const char* path) {
  std::ifstream f(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

}  // namespace

TEST_CASE("denylist: matching", "[denylist][match]") {
  const auto d = with_defaults();

  SECTION("an empty list contains nothing") {
    REQUIRE_FALSE(ProcessDenylist{}.contains(U"cmd.exe"));
    REQUIRE(ProcessDenylist{}.entries().empty());
  }

  SECTION("ASCII case is ignored") {
    REQUIRE(d.contains(U"cmd.exe"));
    REQUIRE(d.contains(U"CMD.EXE"));
    REQUIRE(d.contains(U"keepass.Exe"));
  }

  SECTION("a full path matches on its file name") {
    REQUIRE(d.contains(U"C:\\Windows\\System32\\cmd.exe"));
    REQUIRE(d.contains(U"C:/Windows/cmd.exe"));
    REQUIRE_FALSE(d.contains(U"C:\\cmd.exe\\other.exe"));
  }

  SECTION("partial names do not match") {
    REQUIRE_FALSE(d.contains(U"cmd"));
    REQUIRE_FALSE(d.contains(U"xcmd.exe"));
    REQUIRE_FALSE(d.contains(U"cmd.exe.bak"));
    REQUIRE_FALSE(d.contains(U""));
  }

  SECTION("non-ASCII characters match exactly, ASCII around them ignores case") {
    ProcessDenylist n;
    REQUIRE(n.add(U"\u00C4pp\U0001F600.exe").ok());
    REQUIRE(n.contains(U"\u00C4PP\U0001F600.EXE"));
    REQUIRE_FALSE(n.contains(U"\u00E4pp\U0001F600.exe"));
  }
}

TEST_CASE("denylist: add and remove", "[denylist][edit]") {
  auto d = with_defaults();

  SECTION("an added name is listed under 'user'") {
    REQUIRE(d.add(U"foo.exe").ok());
    REQUIRE(d.contains(U"FOO.exe"));
    REQUIRE((category(d, U"foo.exe") == U"user"));
  }

  SECTION("a duplicate add in different case creates no second entry") {
    d.add(U"foo.exe");
    const auto n = d.entries().size();
    REQUIRE(d.add(U"FOO.EXE").ok());
    REQUIRE(d.add(U"CMD.exe").ok());
    REQUIRE(d.entries().size() == n);
    REQUIRE((category(d, U"cmd.exe") == U"terminals"));
  }

  SECTION("unusable names are rejected") {
    for (const char32_t* bad : {U"", U"a\\b.exe", U"a/b.exe", U" a.exe", U"a.exe ",
                                U"a\nb.exe", U"#a.exe", U";a.exe", U"[a]"}) {
      REQUIRE(d.add(bad).code == ErrorCode::InvalidName);
    }
    REQUIRE(d.entries().size() == 2);
  }

  SECTION("a default can be removed") {
    REQUIRE(d.remove(U"CMD.EXE").ok());
    REQUIRE_FALSE(d.contains(U"cmd.exe"));
  }

  SECTION("a user entry can be removed") {
    d.add(U"foo.exe");
    REQUIRE(d.remove(U"foo.exe").ok());
    REQUIRE_FALSE(d.contains(U"foo.exe"));
  }

  SECTION("removing an unlisted name returns NotListed") {
    REQUIRE(d.remove(U"nope.exe").code == ErrorCode::NotListed);
    d.remove(U"cmd.exe");
    REQUIRE(d.remove(U"cmd.exe").code == ErrorCode::NotListed);
  }

  SECTION("re-adding a removed default restores its category") {
    d.remove(U"cmd.exe");
    REQUIRE(d.add(U"cmd.exe").ok());
    REQUIRE((category(d, U"cmd.exe") == U"terminals"));
  }
}

TEST_CASE("denylist: config parsing", "[denylist][config]") {
  SECTION("comments, blanks, surrounding spaces, CRLF and a BOM") {
    ProcessDenylist d;
    REQUIRE(d.load_defaults("\xEF\xBB\xBF# comment\r\n\r\n  [ remote desktop ]  \r\n"
                            "; another\r\n\t League of Legends.exe \r\nmstsc.exe")
                .ok());
    REQUIRE(d.entries().size() == 2);
    REQUIRE((category(d, U"League of Legends.exe") == U"remote desktop"));
    REQUIRE((category(d, U"mstsc.exe") == U"remote desktop"));
  }

  SECTION("bad input is rejected and changes nothing") {
    for (const char* bad : {"orphan.exe\n", "[broken\nx.exe\n", "[]\nx.exe\n",
                            "[a]\ndir\\x.exe\n", "[a]\n\x80.exe\n"}) {
      auto d = with_defaults();
      REQUIRE(d.load_defaults(bad).code == ErrorCode::ConfigInvalid);
      REQUIRE(d.entries().size() == 2);
      REQUIRE(d.contains(U"cmd.exe"));
    }
  }

  SECTION("the user file accepts only [add] and [remove], without conflicts") {
    for (const char* bad : {"[games]\nx.exe\n", "x.exe\n",
                            "[add]\nx.exe\n[remove]\nX.EXE\n"}) {
      auto d = with_defaults();
      REQUIRE(d.load_user(bad).code == ErrorCode::ConfigInvalid);
      REQUIRE(d.entries().size() == 2);
    }
  }

  SECTION("user additions and removals apply over the defaults") {
    auto d = with_defaults();
    REQUIRE(d.load_user("[add]\nfoo.exe\n[remove]\nCMD.exe\n").ok());
    REQUIRE(d.contains(U"foo.exe"));
    REQUIRE_FALSE(d.contains(U"cmd.exe"));
    REQUIRE(d.contains(U"keepass.exe"));
  }

  SECTION("saving and reloading the user text gives the same list") {
    auto d = with_defaults();
    d.add(U"\u00C4\U0001F600.exe");
    d.remove(U"cmd.exe");
    auto e = with_defaults();
    REQUIRE(e.load_user(d.save_user()).ok());
    REQUIRE(e.entries().size() == 2);
    REQUIRE(e.contains(U"\u00C4\U0001F600.exe"));
    REQUIRE_FALSE(e.contains(U"cmd.exe"));
  }

  SECTION("a removal survives reloading the defaults") {
    auto d = with_defaults();
    d.remove(U"cmd.exe");
    REQUIRE(d.load_defaults(kDefaults).ok());
    REQUIRE_FALSE(d.contains(U"cmd.exe"));
  }

  SECTION("user changes can be loaded before the defaults") {
    ProcessDenylist d;
    REQUIRE(d.load_user("[remove]\ncmd.exe\n").ok());
    d.load_defaults(kDefaults);
    REQUIRE_FALSE(d.contains(U"cmd.exe"));
  }
}

TEST_CASE("denylist: the shipped file", "[denylist][shipped]") {
  const std::string text = read_file(TEXTLIB_DEFAULT_DENYLIST_PATH);
  REQUIRE_FALSE(text.empty());
  ProcessDenylist d;
  REQUIRE(d.load_defaults(text).ok());

  SECTION("has all six categories") {
    std::set<std::u32string> categories;
    for (const auto& e : d.entries()) categories.insert(e.category);
    REQUIRE((categories == std::set<std::u32string>{
                               U"password managers", U"terminals", U"IDEs",
                               U"remote desktop and VMs", U"games", U"security"}));
  }

  SECTION("has no duplicate entries") {
    std::istringstream lines(text);
    std::size_t names = 0;
    for (std::string line; std::getline(lines, line);)
      if (!line.empty() && line[0] != '#' && line[0] != '[' && line[0] != '\r') ++names;
    REQUIRE(names == d.entries().size());
  }

  SECTION("matches the built-in copy") {
    REQUIRE((textlib::core::default_denylist_text() == text));
  }
}
