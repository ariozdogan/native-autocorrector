#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <functional>
#include <memory>
#include <vector>

#include "core/editor.hpp"
#include "fake_platform.hpp"

using namespace testsupport;
using textlib::Edit;
using textlib::ErrorCode;

namespace {

InputEvent marker(std::uint8_t id, EventKind kind = EventKind::EditDone) {
  auto e = of_kind(kind);
  e.origin = Origin::Self;
  e.scan = id;
  return e;
}

// Queues what the hooks would see around our batch.
struct FakeInjector : Injector {
  explicit FakeInjector(InputQueue& q) : queue(q) {}
  InputQueue& queue;
  bool accept = true;
  bool arrives = true;
  bool starts = true;                        // the start marker comes back
  std::vector<InputEvent> early;             // queued ahead of the start marker
  std::vector<InputEvent> before, after;     // around the end marker
  std::function<void()> holding;             // runs as holding begins
  std::vector<std::uint8_t> held, released;  // edit numbers
  std::function<void()> during;
  std::vector<std::vector<KeyStroke>> batches;
  std::vector<std::uint8_t> ids;
  std::uint32_t clock = 1000;

  void begin_hold(std::uint8_t id) override {
    held.push_back(id);
    if (holding) holding();
    for (const auto& e : early) queue.push(e);
    if (starts) queue.push(marker(id, EventKind::EditStarted));
  }
  void release_hold(std::uint8_t id) override { released.push_back(id); }
  bool send(std::span<const KeyStroke> strokes, std::uint8_t id) override {
    batches.emplace_back(strokes.begin(), strokes.end());
    ids.push_back(id);
    if (during) during();
    for (const auto& e : before) queue.push(e);
    if (accept && arrives) queue.push(marker(id));
    for (const auto& e : after) queue.push(e);
    return accept;
  }
  void wait_for_input(std::uint32_t timeout_ms) override {
    clock += std::min<std::uint32_t>(timeout_ms, 50);
  }
  std::uint32_t now_ms() override { return clock; }
};

struct EditRig : Rig {
  std::unique_ptr<InputQueue> queue = std::make_unique<InputQueue>();
  Engine engine{processor, *queue, platform, platform};
  FakeInjector injector{*queue};
  Editor editor;
  std::uint64_t version = 0;

  explicit EditRig(Editor::Config config = {})
      : editor(config, engine, processor, *queue, platform, injector) {
    type(U"teh ");
    version = processor.buffer().version();
  }

  Edit fix() const { return {0, 4, U"the ", version}; }
  ErrorCode apply(const Edit& edit) {
    out.clear();
    return editor.apply(edit, out).code;
  }
  bool reported(ResetReason reason) const {
    return std::any_of(out.begin(), out.end(), [&](const Notification& n) {
      return n.type == Notification::Type::Reset && n.reason == reason;
    });
  }
  bool reported_text() const {
    return std::any_of(out.begin(), out.end(), [](const Notification& n) {
      return n.type == Notification::Type::Text;
    });
  }
};

}  // namespace

TEST_CASE("editor: a successful edit", "[editor]") {
  EditRig r;
  REQUIRE(r.apply(r.fix()) == ErrorCode::Ok);
  REQUIRE(r.buffer_is(U"the "));
  REQUIRE(r.processor.buffer().version() > r.version);
  REQUIRE(r.injector.batches.size() == 1);
  REQUIRE(r.injector.batches[0].size() == 16);  // 4 backspaces and 4 characters
  REQUIRE(r.out.empty());                       // the listener is not called
  REQUIRE(r.injector.held == r.injector.ids);
  REQUIRE(r.injector.released == r.injector.ids);

  SECTION("each edit has its own number") {
    r.version = r.processor.buffer().version();
    REQUIRE(r.apply(r.fix()) == ErrorCode::Ok);
    REQUIRE(r.injector.ids[0] != r.injector.ids[1]);
  }
}

TEST_CASE("editor: text typed since the edit was planned", "[editor]") {
  EditRig r;

  SECTION("already processed") {
    r.type(U"c");
    REQUIRE(r.apply(r.fix()) == ErrorCode::Ok);
  }
  SECTION("still waiting in the queue") {
    r.platform.next = {Translation::Kind::Text, U"c"};
    r.queue->push(key(vk::A));
    REQUIRE(r.apply(r.fix()) == ErrorCode::Ok);
  }
  REQUIRE(r.buffer_is(U"the c"));
  REQUIRE(r.injector.batches[0].size() == 20);  // 5 backspaces and 5 characters
}

TEST_CASE("editor: input after our batch is applied after the edit", "[editor]") {
  EditRig r;
  r.platform.next = {Translation::Kind::Text, U"a"};
  r.injector.after = {key(vk::A)};
  REQUIRE(r.apply(r.fix()) == ErrorCode::Ok);
  r.engine.drain(r.out);
  REQUIRE(r.buffer_is(U"the a"));
}

TEST_CASE("editor: refusals send nothing", "[editor]") {
  EditRig r;

  SECTION("paused, before any holding") {
    r.processor.pause(r.out);
    REQUIRE(r.apply(r.fix()) == ErrorCode::Paused);
  }
  SECTION("stale") {
    r.send(of_kind(EventKind::MouseDown));
    REQUIRE(r.apply(r.fix()) == ErrorCode::StaleEdit);
  }
  SECTION("a click still waiting in the queue") {
    r.queue->push(of_kind(EventKind::MouseDown));
    REQUIRE(r.apply(r.fix()) == ErrorCode::StaleEdit);
  }
  SECTION("focus moved without an event yet") {
    r.platform.current = kOther;
    REQUIRE(r.apply(r.fix()) == ErrorCode::StaleEdit);
    REQUIRE(r.reported(ResetReason::FocusChange));
  }
  SECTION("a denied program came forward") {
    r.platform.current = kTerminal;
    REQUIRE(r.apply(r.fix()) == ErrorCode::Paused);
  }
  SECTION("a password box took focus") {
    r.platform.controls[kEditor] = 11;
    r.platform.passwords.insert(11);
    REQUIRE(r.apply(r.fix()) == ErrorCode::Paused);
  }
  SECTION("invalid") {
    REQUIRE(r.apply({0, 4, U"a\n", r.version}) == ErrorCode::InvalidEdit);
    REQUIRE(r.buffer_is(U"teh "));
  }
  REQUIRE(r.injector.batches.empty());
  REQUIRE(r.injector.released == r.injector.held);
}

TEST_CASE("editor: held keys", "[editor]") {
  EditRig r;

  SECTION("Ctrl, Alt and Windows refuse and keep the buffer") {
    bool ModifierState::*const held[] = {
        &ModifierState::left_ctrl, &ModifierState::right_ctrl, &ModifierState::left_alt,
        &ModifierState::right_alt, &ModifierState::left_win,  &ModifierState::right_win};
    for (auto key_flag : held) {
      r.platform.held = {};
      r.platform.held.*key_flag = true;
      REQUIRE(r.apply(r.fix()) == ErrorCode::KeysHeld);
    }
    REQUIRE(r.injector.batches.empty());
    REQUIRE(r.buffer_is(U"teh "));
    REQUIRE(r.processor.buffer().version() == r.version);
  }
  SECTION("Shift and Caps Lock are fine") {
    r.platform.held.left_shift = r.platform.held.right_shift = true;
    r.platform.held.caps_lock = true;
    REQUIRE(r.apply(r.fix()) == ErrorCode::Ok);
  }
}

TEST_CASE("editor: length limit", "[editor]") {
  EditRig r({4, 500});

  SECTION("at the limit") { REQUIRE(r.apply(r.fix()) == ErrorCode::Ok); }
  SECTION("over it, counting text added since") {
    r.type(U"c");
    REQUIRE(r.apply(r.fix()) == ErrorCode::EditTooLong);
    REQUIRE(r.injector.batches.empty());
    REQUIRE(r.buffer_is(U"teh c"));
  }
}

TEST_CASE("editor: an edit that changes nothing", "[editor]") {
  EditRig r;
  REQUIRE(r.apply({4, 0, U"", r.version}) == ErrorCode::Ok);
  REQUIRE(r.injector.batches.empty());
  REQUIRE(r.buffer_is(U"teh "));
}

TEST_CASE("editor: a result too long for the buffer", "[editor]") {
  EditRig r;
  REQUIRE(r.apply({0, 4, std::u32string(300, U'x'), r.version}) == ErrorCode::Ok);
  REQUIRE(r.buffer_is(std::u32string(256, U'x')));
  REQUIRE(r.out.empty());
}

TEST_CASE("editor: keys that got in before holding began", "[editor][hold]") {
  EditRig r;

  SECTION("typed text is included in the edit") {
    r.platform.next = {Translation::Kind::Text, U"x"};
    r.injector.early = {key(vk::A)};
    REQUIRE(r.apply(r.fix()) == ErrorCode::Ok);
    REQUIRE(r.buffer_is(U"the x"));
    REQUIRE(r.injector.batches[0].size() == 20);
    REQUIRE(r.reported_text());  // the user's key is still announced
  }
  SECTION("Backspace sends nothing") {
    r.injector.early = {key(vk::Back)};
    REQUIRE(r.apply(r.fix()) == ErrorCode::StaleEdit);
    REQUIRE(r.injector.batches.empty());
    REQUIRE(r.buffer_is(U"teh"));
  }
  SECTION("a click sends nothing") {
    r.injector.early = {of_kind(EventKind::MouseDown)};
    REQUIRE(r.apply(r.fix()) == ErrorCode::StaleEdit);
    REQUIRE(r.injector.batches.empty());
  }
  SECTION("Ctrl going down sends nothing") {
    r.injector.holding = [&] { r.platform.held.left_ctrl = true; };
    r.injector.early = {key(vk::LControl)};
    REQUIRE(r.apply(r.fix()) == ErrorCode::KeysHeld);
    REQUIRE(r.injector.batches.empty());
    REQUIRE(r.buffer_is(U"teh "));
  }
  REQUIRE(r.injector.released == r.injector.held);
  REQUIRE(r.injector.held.size() == 1);
}

TEST_CASE("editor: added text can make the edit too long", "[editor][hold]") {
  EditRig r({4, 500});
  r.platform.next = {Translation::Kind::Text, U"x"};
  r.injector.early = {key(vk::A)};
  REQUIRE(r.apply(r.fix()) == ErrorCode::EditTooLong);
  REQUIRE(r.injector.batches.empty());
  REQUIRE(r.injector.released == r.injector.held);
}

TEST_CASE("editor: holding fails", "[editor][hold]") {
  EditRig r;
  ErrorCode expected = ErrorCode::Interrupted;
  bool sends = false;

  SECTION("the start marker never arrives") {
    r.injector.starts = false;
    expected = ErrorCode::InjectionFailed;
  }
  SECTION("holding ends before the edit is sent") {
    r.injector.holding = [&] {
      r.queue->push(marker(r.injector.held.back(), EventKind::HoldBroken));
    };
  }
  SECTION("holding ends while the edit is on its way") {
    r.injector.during = [&] {
      r.queue->push(marker(r.injector.held.back(), EventKind::HoldBroken));
    };
    sends = true;
  }
  SECTION("the queue fills before holding begins") {
    r.injector.holding = [&] {
      for (int i = 0; i < 1025; ++i) r.queue->push(key(vk::A, kEditor, EventKind::KeyUp));
    };
  }

  REQUIRE(r.apply(r.fix()) == expected);
  REQUIRE(r.injector.batches.size() == (sends ? 1u : 0u));
  REQUIRE(r.buffer_is(U""));
  REQUIRE(r.reported(ResetReason::Interrupted));
  REQUIRE(r.injector.released == r.injector.held);
}

TEST_CASE("editor: an earlier edit's broken hold is ignored", "[editor][hold]") {
  EditRig r;
  r.injector.holding = [&] {
    r.queue->push(marker(static_cast<std::uint8_t>(r.injector.held.back() - 1),
                         EventKind::HoldBroken));
  };
  REQUIRE(r.apply(r.fix()) == ErrorCode::Ok);
}

TEST_CASE("editor: interference", "[editor]") {
  EditRig r;

  SECTION("a key") { r.injector.before = {key(vk::A)}; }
  SECTION("Backspace") { r.injector.before = {key(vk::Back)}; }
  SECTION("Ctrl going down") { r.injector.before = {key(vk::LControl)}; }
  SECTION("a click") { r.injector.before = {of_kind(EventKind::MouseDown)}; }
  SECTION("another program's input") {
    auto e = key(vk::A);
    e.origin = Origin::OtherProgram;
    r.injector.before = {e};
  }
  SECTION("a screen lock") { r.injector.before = {of_kind(EventKind::SessionLocked)}; }
  SECTION("a focus change") {
    r.injector.during = [&] { r.platform.current = kOther; };
    r.injector.before = {of_kind(EventKind::FocusChanged, kOther)};
  }
  SECTION("focus moved with no event") {
    r.injector.during = [&] { r.platform.current = kOther; };
  }
  SECTION("a full queue") {
    r.injector.during = [&] {
      for (int i = 0; i < 1025; ++i) r.queue->push(key(vk::A, kEditor, EventKind::KeyUp));
    };
  }

  REQUIRE(r.apply(r.fix()) == ErrorCode::Interrupted);
  REQUIRE(r.buffer_is(U""));
  REQUIRE(r.reported(ResetReason::Interrupted));
  REQUIRE_FALSE(r.reported_text());  // it would describe a buffer that is wrong
  REQUIRE(r.injector.released == r.injector.held);
}

TEST_CASE("editor: harmless events around our batch", "[editor]") {
  EditRig r;
  r.injector.before = {key(vk::LShift), key(vk::LShift, kEditor, EventKind::KeyUp),
                       key(vk::A, kEditor, EventKind::KeyUp),
                       of_kind(EventKind::FocusChanged)};
  REQUIRE(r.apply(r.fix()) == ErrorCode::Ok);
  REQUIRE(r.buffer_is(U"the "));
}

TEST_CASE("editor: failures", "[editor]") {
  EditRig r;

  SECTION("not all input accepted") { r.injector.accept = false; }
  SECTION("never seen to arrive") { r.injector.arrives = false; }
  SECTION("only an earlier edit's marker arrives") {
    r.injector.arrives = false;
    r.injector.during = [&] {
      r.queue->push(marker(static_cast<std::uint8_t>(r.injector.ids.back() - 1)));
    };
  }

  const auto started = r.injector.clock;
  REQUIRE(r.apply(r.fix()) == ErrorCode::InjectionFailed);
  REQUIRE(r.buffer_is(U""));
  REQUIRE(r.reported(ResetReason::Interrupted));
  REQUIRE(r.injector.clock - started <= 600);
  REQUIRE(r.injector.released == r.injector.held);
}

TEST_CASE("editor: a late marker is ignored by the engine", "[editor]") {
  EditRig r;
  r.queue->push(marker(7));
  r.out.clear();
  r.engine.drain(r.out);
  REQUIRE(r.out.empty());
  REQUIRE(r.buffer_is(U"teh "));
}

TEST_CASE("editor: the field is checked before an edit", "[editor][field]") {
  EditRig r;
  r.platform.field_questions = 0;

  SECTION("once, before the keys are held") {
    int when = -1;
    r.injector.holding = [&] { when = r.platform.field_questions; };
    REQUIRE(r.apply(r.fix()) == ErrorCode::Ok);
    REQUIRE(when == 1);
    REQUIRE(r.platform.field_questions == 1);
  }
  SECTION("a password field gets nothing") {
    r.platform.field = FieldKind::Password;
    REQUIRE(r.apply(r.fix()) == ErrorCode::Paused);
    REQUIRE(r.reported(ResetReason::PasswordField));
    REQUIRE(r.injector.held.empty());
    REQUIRE(r.injector.batches.empty());
  }
  SECTION("nor does one that cannot be checked") {
    r.platform.field = FieldKind::Unknown;
    REQUIRE(r.apply(r.fix()) == ErrorCode::Paused);
    REQUIRE(r.reported(ResetReason::UnverifiedField));
    REQUIRE(r.injector.batches.empty());
  }
  SECTION("a key that got in first and finds a password field stops it") {
    r.injector.holding = [&] { r.platform.field = FieldKind::Password; };
    r.injector.early = {key(vk::A)};
    REQUIRE(r.apply(r.fix()) == ErrorCode::Paused);
    REQUIRE(r.injector.batches.empty());
    REQUIRE(r.injector.released == r.injector.held);
  }
}

TEST_CASE("editor: too slow once the keys are held", "[editor][hold]") {
  EditRig r;
  SECTION("abandoned, with nothing sent") {
    r.injector.holding = [&] { r.injector.clock += 150; };
    REQUIRE(r.apply(r.fix()) == ErrorCode::Interrupted);
    REQUIRE(r.injector.batches.empty());
    REQUIRE(r.reported(ResetReason::Interrupted));
    REQUIRE(r.injector.released == r.injector.held);
  }
  SECTION("a little quicker is fine") {
    r.injector.holding = [&] { r.injector.clock += 149; };
    REQUIRE(r.apply(r.fix()) == ErrorCode::Ok);
  }
}
