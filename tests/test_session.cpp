// Session behaviour that needs no hooks. Nothing here may start capturing: every
// start() below must fail while loading the denylist.
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>

#include <textlib/textlib.hpp>

namespace fs = std::filesystem;
using textlib::ErrorCode;
using textlib::Session;

namespace {

struct TempDir {
  fs::path path = fs::temp_directory_path() /
                  ("textlib_session_" +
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

bool idle(const Session& session) {
  const auto s = session.stats();
  return !s.running && s.events == 0 && s.text_keys == 0 && s.backspaces == 0 &&
         s.resets == 0 && s.hook_reinstalls == 0;
}

}  // namespace

TEST_CASE("session: before start", "[session]") {
  Session session;
  REQUIRE(idle(session));
  REQUIRE_FALSE(session.stats().paused);
  REQUIRE(Session::Options{}.max_edit_backspaces == 64);
  REQUIRE(session.snapshot().text.empty());
  REQUIRE(session.snapshot().version == 0);
  REQUIRE(session.denied_processes().empty());

  SECTION("operations that need a running session say so") {
    REQUIRE(session.apply_edit({0, 0, U"x", 0}).code == ErrorCode::NotStarted);
    REQUIRE(session.deny_process(U"foo.exe").code == ErrorCode::NotStarted);
    REQUIRE(session.allow_process(U"cmd.exe").code == ErrorCode::NotStarted);
  }
  SECTION("pause is remembered") {
    session.pause();
    REQUIRE(session.stats().paused);
    session.resume();
    REQUIRE_FALSE(session.stats().paused);
  }
  SECTION("other calls are harmless") {
    session.set_listener(nullptr);
    session.clear_buffer();
    session.stop();
    session.stop();
    REQUIRE(idle(session));
  }
  SECTION("a moved session keeps its state") {
    session.pause();
    Session moved(std::move(session));
    REQUIRE(moved.stats().paused);
    Session assigned;
    assigned = std::move(moved);
    REQUIRE(assigned.stats().paused);
  }
}

TEST_CASE("session: start fails on bad denylist files", "[session]") {
  const TempDir dir;
  Session::Options options;
  ErrorCode expected = ErrorCode::ConfigNotFound;

  SECTION("missing defaults") { options.denylist_defaults = dir.path / "none.ini"; }
  SECTION("invalid defaults") {
    options.denylist_defaults = dir.write("bad.ini", "orphan.exe\n");
    expected = ErrorCode::ConfigInvalid;
  }
  SECTION("invalid user file") {
    options.denylist_user = dir.write("user.ini", "[other]\nfoo.exe\n");
    expected = ErrorCode::ConfigInvalid;
  }

  Session session(options);
  REQUIRE(session.start().code == expected);
  REQUIRE(idle(session));
  // A failed start leaves nothing behind.
  REQUIRE(session.start().code == expected);
}
