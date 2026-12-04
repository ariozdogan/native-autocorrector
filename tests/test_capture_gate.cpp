#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <string>

#include "core/capture_gate.hpp"
#include "core/interfaces.hpp"
#include "test_support.hpp"

using namespace testsupport;
using textlib::ErrorCode;
using textlib::ProcessDenylist;
using textlib::ResetReason;
using textlib::core::CaptureGate;

namespace {

struct FakeProcess : textlib::core::ForegroundProcess {
  std::optional<std::u32string> current;
  std::optional<std::u32string> process_name(textlib::core::WindowId) override {
    return current;
  }
};

struct Fixture {
  TextBuffer buffer{32};
  ProcessDenylist list;
  CaptureGate gate{buffer, list};
  FakeProcess process;

  Fixture() { list.load_defaults("[terminals]\ncmd.exe\nputty.exe\n"); }

  std::optional<ResetReason> focus(std::optional<std::u32string> name) {
    process.current = std::move(name);
    return gate.focus_changed(process.process_name(1));
  }
};

}  // namespace

TEST_CASE("gate: denied until an allowed process is reported", "[gate]") {
  Fixture f;
  REQUIRE(f.gate.denied());
  REQUIRE(f.gate.append(U"a").code == ErrorCode::Paused);
  REQUIRE((f.focus(U"notepad.exe") == ResetReason::FocusChange));
  REQUIRE_FALSE(f.gate.denied());
  REQUIRE(f.gate.append(U"a").ok());
  REQUIRE(is(f.buffer, U"a"));
}

TEST_CASE("gate: denied processes", "[gate]") {
  Fixture f;
  f.focus(U"notepad.exe");
  f.gate.append(U"abc");
  const auto planned = f.buffer.version();

  SECTION("entering clears and zeroes the buffer and reports once") {
    REQUIRE((f.focus(U"C:\\Windows\\CMD.EXE") == ResetReason::DeniedProcess));
    REQUIRE(f.gate.denied());
    REQUIRE(f.buffer.empty());
    REQUIRE(all_zero(f.buffer.raw_storage()));
  }

  SECTION("input and backspace while denied are not stored") {
    f.focus(U"cmd.exe");
    const auto v = f.buffer.version();
    REQUIRE(f.gate.append(U"secret").code == ErrorCode::Paused);
    REQUIRE(f.gate.backspace().code == ErrorCode::Paused);
    REQUIRE(f.buffer.empty());
    REQUIRE(all_zero(f.buffer.raw_storage()));
    REQUIRE(f.buffer.version() == v);
  }

  SECTION("an edit planned before entry is rejected") {
    f.focus(U"cmd.exe");
    REQUIRE(f.gate.check_edit(planned).code == ErrorCode::Paused);
    f.focus(U"notepad.exe");
    REQUIRE(f.gate.check_edit(planned).code == ErrorCode::StaleEdit);
    REQUIRE(f.gate.check_edit(f.buffer.version()).ok());
  }

  SECTION("moving between denied processes stays denied without a second report") {
    f.focus(U"cmd.exe");
    REQUIRE_FALSE(f.focus(U"putty.exe").has_value());
    REQUIRE(f.gate.denied());
  }

  SECTION("returning to an allowed process resumes with an empty buffer") {
    f.focus(U"cmd.exe");
    REQUIRE((f.focus(U"notepad.exe") == ResetReason::FocusChange));
    REQUIRE(f.buffer.empty());
    REQUIRE(f.gate.append(U"x").ok());
    REQUIRE(is(f.buffer, U"x"));
  }

  SECTION("an unknown or empty process name is denied") {
    REQUIRE((f.focus(std::nullopt) == ResetReason::DeniedProcess));
    REQUIRE(f.buffer.empty());
    f.focus(U"notepad.exe");
    REQUIRE((f.focus(U"") == ResetReason::DeniedProcess));
  }

  SECTION("focusing another allowed process clears the buffer") {
    REQUIRE((f.focus(U"wordpad.exe") == ResetReason::FocusChange));
    REQUIRE(f.buffer.empty());
  }
}

TEST_CASE("gate: denylist edits apply to the focused process", "[gate]") {
  Fixture f;
  f.focus(U"notepad.exe");
  f.gate.append(U"abc");

  SECTION("an unrelated edit changes nothing") {
    f.list.add(U"other.exe");
    REQUIRE_FALSE(f.gate.denylist_changed().has_value());
    REQUIRE(is(f.buffer, U"abc"));
  }

  SECTION("denying takes effect at once, allowing resumes") {
    f.list.add(U"notepad.exe");
    REQUIRE((f.gate.denylist_changed() == ResetReason::DeniedProcess));
    REQUIRE(f.buffer.empty());
    REQUIRE(f.gate.append(U"x").code == ErrorCode::Paused);
    const auto v = f.buffer.version();

    f.list.remove(U"notepad.exe");
    REQUIRE_FALSE(f.gate.denylist_changed().has_value());
    REQUIRE_FALSE(f.gate.denied());
    REQUIRE(f.buffer.version() > v);
    REQUIRE(f.gate.append(U"x").ok());
  }
}

TEST_CASE("gate: a failed backspace invalidates the buffer", "[gate]") {
  Fixture f;
  f.focus(U"notepad.exe");
  const auto planned = f.buffer.version();
  REQUIRE(f.gate.backspace().code == ErrorCode::BufferEmpty);
  REQUIRE(f.gate.check_edit(planned).code == ErrorCode::StaleEdit);
}

TEST_CASE("gate: password and manual pause", "[gate][pause]") {
  Fixture f;
  f.focus(U"notepad.exe");
  f.gate.append(U"abc");
  const auto planned = f.buffer.version();

  SECTION("a password field clears and pauses until focus changes") {
    f.gate.password_field_focused();
    REQUIRE(f.gate.paused());
    REQUIRE_FALSE(f.gate.denied());
    REQUIRE(f.buffer.empty());
    REQUIRE(all_zero(f.buffer.raw_storage()));
    f.focus(U"notepad.exe");
    REQUIRE_FALSE(f.gate.paused());
  }

  SECTION("reset(PasswordField) pauses the same way") {
    f.gate.reset(ResetReason::PasswordField);
    REQUIRE(f.gate.paused());
  }

  SECTION("manual pause lasts until resume, across focus changes") {
    f.gate.pause();
    REQUIRE(f.buffer.empty());
    f.focus(U"wordpad.exe");
    REQUIRE(f.gate.paused());
    f.gate.resume();
    REQUIRE_FALSE(f.gate.paused());
    REQUIRE(f.gate.append(U"x").ok());
  }

  SECTION("resume lifts neither a password pause nor a denylist block") {
    f.gate.password_field_focused();
    f.gate.resume();
    REQUIRE(f.gate.paused());
    f.focus(U"cmd.exe");
    f.gate.resume();
    REQUIRE(f.gate.paused());
  }

  SECTION("paused input is not stored and edits return Paused") {
    f.gate.pause();
    const auto v = f.buffer.version();
    REQUIRE(f.gate.append(U"secret").code == ErrorCode::Paused);
    REQUIRE(f.gate.backspace().code == ErrorCode::Paused);
    REQUIRE(f.gate.check_edit(v).code == ErrorCode::Paused);
    REQUIRE(f.gate.plan(textlib::Edit{0, 0, U"x", v}).status.code == ErrorCode::Paused);
    REQUIRE(f.buffer.version() == v);
    REQUIRE(all_zero(f.buffer.raw_storage()));
  }

  SECTION("reset clears the buffer and makes pending edits stale") {
    f.gate.reset(ResetReason::MouseClick);
    REQUIRE_FALSE(f.gate.paused());
    REQUIRE(f.buffer.empty());
    REQUIRE(f.gate.check_edit(planned).code == ErrorCode::StaleEdit);
  }
}
