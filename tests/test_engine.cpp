#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <vector>

#include "core/engine.hpp"
#include "fake_platform.hpp"

using namespace testsupport;

namespace {

struct EngineRig : Rig {
  std::unique_ptr<InputQueue> queue = std::make_unique<InputQueue>();
  Engine engine{processor, *queue, platform, platform};

  void step(std::uint32_t now) {
    out.clear();
    platform.now = now;
    engine.step(now, out);
  }

  // The system keeps seeing input that the hooks do not. Returns the times at
  // which the hooks were reinstalled.
  std::vector<std::uint32_t> run_stalled(std::uint32_t from, std::uint32_t to) {
    std::vector<std::uint32_t> times;
    for (std::uint32_t t = from; t <= to; t += 1000) {
      platform.input_ms = platform.hook_ms + 5000;
      const int before = platform.reinstall_calls;
      step(t);
      if (platform.reinstall_calls != before) times.push_back(t);
    }
    return times;
  }
};

}  // namespace

TEST_CASE("engine: queued events are processed in order", "[engine]") {
  EngineRig r;
  r.platform.next = {Translation::Kind::Text, U"x"};
  r.queue->push(key(vk::A));
  r.queue->push(key(vk::A));
  r.queue->push(key(vk::Back));
  r.step(0);
  REQUIRE(r.buffer_is(U"x"));
  REQUIRE(r.out.size() == 3);
}

TEST_CASE("engine: an overflowed queue", "[engine]") {
  EngineRig r;
  for (int i = 0; i < 1025; ++i) r.queue->push(key(vk::A));
  r.step(0);
  REQUIRE(r.platform.translations == 0);
  REQUIRE(r.one_reset(ResetReason::EventsLost));
  r.step(10);
  REQUIRE(r.out.empty());
}

TEST_CASE("engine: watchdog", "[engine][watchdog]") {
  EngineRig r;

  SECTION("a stalled hook is reinstalled and the buffer reset") {
    r.type(U"x");
    r.platform.input_ms = 9000;
    r.step(10000);
    REQUIRE(r.platform.reinstall_calls == 0);
    r.step(11000);
    REQUIRE(r.platform.reinstall_calls == 1);
    REQUIRE(r.engine.reinstalls() == 1);
    REQUIRE(r.one_reset(ResetReason::EventsLost));
    REQUIRE(r.buffer_is(U""));
  }

  SECTION("checks are spaced out however often step() runs") {
    r.platform.input_ms = 9000;
    for (std::uint32_t t = 10000; t < 10900; t += 100) r.step(t);
    REQUIRE(r.platform.reinstall_calls == 0);
  }

  SECTION("repeated failures back off, doubling up to a minute") {
    const auto times = r.run_stalled(10000, 400000);
    REQUIRE(times.size() >= 8);
    std::vector<std::uint32_t> gaps;
    for (std::size_t i = 1; i < times.size(); ++i) gaps.push_back(times[i] - times[i - 1]);
    REQUIRE(gaps[0] == 2000);
    REQUIRE(gaps[1] == 4000);
    REQUIRE(gaps[2] == 8000);
    REQUIRE(gaps[3] == 16000);
    REQUIRE(gaps[4] == 32000);
    REQUIRE(gaps[5] == 60000);
    REQUIRE(gaps[6] == 60000);
  }

  SECTION("a hook that works again ends the backoff") {
    r.run_stalled(10000, 40000);
    r.platform.hook_ms = r.platform.input_ms = 41000;  // a real event arrived
    r.step(41000);
    const auto times = r.run_stalled(42000, 50000);
    REQUIRE(times.size() >= 2);
    REQUIRE(times[0] <= 43000);
    REQUIRE(times[1] - times[0] == 2000);
  }

  SECTION("quiet while the session is locked") {
    r.queue->push(of_kind(EventKind::SessionLocked));
    REQUIRE(r.run_stalled(10000, 30000).empty());
  }
}
