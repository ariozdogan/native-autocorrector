#include <catch2/catch_test_macros.hpp>

#include <array>
#include <memory>

#include "core/input_event.hpp"
#include "core/key_hold.hpp"

using namespace textlib::core;
using Decision = KeyHold::Decision;

namespace {

HeldKey press(std::uint16_t vk, bool down = true) { return {vk, 30, false, down}; }

struct Held {
  std::unique_ptr<KeyHold> hold = std::make_unique<KeyHold>();
  std::array<HeldKey, KeyHold::kCapacity> out{};
  std::size_t take() { return hold->take(out); }
};

bool zeroed(const KeyHold& hold) {
  for (std::size_t i = 0; i < KeyHold::kCapacity; ++i) {
    const auto& k = hold.slot_for_testing(i);
    if (k.vk != 0 || k.scan != 0) return false;
  }
  return true;
}

}  // namespace

TEST_CASE("hold: nothing is held until it starts", "[hold]") {
  Held h;
  REQUIRE_FALSE(h.hold->holding());
  REQUIRE(h.hold->on_key(press(vk::A), 0) == Decision::Pass);
  REQUIRE(h.take() == 0);
  REQUIRE_FALSE(h.hold->expired(100000));
}

TEST_CASE("hold: keys are kept in order, releases included", "[hold]") {
  Held h;
  h.hold->start(3, 1000);
  REQUIRE(h.hold->holding());
  REQUIRE(h.hold->id() == 3);
  REQUIRE(h.hold->on_key({vk::A, 30, false, true}, 1001) == Decision::Held);
  REQUIRE(h.hold->on_key({vk::LShift, 42, false, true}, 1002) == Decision::Held);
  REQUIRE(h.hold->on_key({vk::A, 30, true, false}, 1003) == Decision::Held);
  REQUIRE(h.take() == 3);
  REQUIRE((h.out[0].vk == vk::A && h.out[0].down && h.out[0].scan == 30));
  REQUIRE((h.out[1].vk == vk::LShift && h.out[1].scan == 42));
  REQUIRE((h.out[2].vk == vk::A && !h.out[2].down && h.out[2].extended));
  REQUIRE(h.take() == 0);
  REQUIRE(zeroed(*h.hold));
}

TEST_CASE("hold: taking in parts", "[hold]") {
  Held h;
  h.hold->start(1, 0);
  h.hold->on_key(press(vk::A), 0);
  h.hold->on_key(press(vk::Z), 0);
  std::array<HeldKey, 1> one{};
  REQUIRE(h.hold->take(one) == 1);
  REQUIRE(one[0].vk == vk::A);
  REQUIRE(h.hold->take(one) == 1);
  REQUIRE(one[0].vk == vk::Z);
}

TEST_CASE("hold: keys that cannot be replayed pass", "[hold]") {
  Held h;
  h.hold->start(1, 0);
  for (std::uint16_t key : {std::uint16_t(0), vk::Packet, std::uint16_t(0xFF)})
    REQUIRE(h.hold->on_key(press(key), 0) == Decision::Pass);
  REQUIRE(h.hold->holding());
  REQUIRE(h.take() == 0);
}

TEST_CASE("hold: release", "[hold]") {
  Held h;
  h.hold->start(5, 0);
  h.hold->on_key(press(vk::A), 1);
  REQUIRE(h.take() == 1);

  SECTION("ends when nothing more is waiting") {
    const auto r = h.hold->on_release_marker(5);
    REQUIRE_FALSE(r.replay_again);
    REQUIRE_FALSE(r.broken);
    REQUIRE_FALSE(h.hold->holding());
    REQUIRE(h.hold->on_key(press(vk::A), 2) == Decision::Pass);
  }
  SECTION("keys typed during the replay wait their turn") {
    REQUIRE(h.hold->on_key(press(vk::Z), 2) == Decision::Held);
    REQUIRE(h.hold->on_release_marker(5).replay_again);
    REQUIRE(h.hold->holding());
    REQUIRE(h.take() == 1);
    REQUIRE(h.out[0].vk == vk::Z);
    REQUIRE_FALSE(h.hold->on_release_marker(5).replay_again);
    REQUIRE_FALSE(h.hold->holding());
  }
  SECTION("another edit's marker is ignored") {
    const auto r = h.hold->on_release_marker(4);
    REQUIRE_FALSE(r.replay_again);
    REQUIRE(h.hold->holding());
  }
  SECTION("a new edit before release keeps waiting keys and restarts the clock") {
    h.hold->on_key(press(vk::Z), 2);
    h.hold->start(6, 150);
    REQUIRE_FALSE(h.hold->expired(300));
    REQUIRE(h.take() == 1);
    h.hold->on_release_marker(5);
    REQUIRE(h.hold->holding());
  }
}

TEST_CASE("hold: time limits", "[hold]") {
  Held h;
  // Across the wrap of the tick counter.
  const std::uint32_t start = 0xFFFFFF80u;
  h.hold->start(1, start);

  SECTION("expires after the limit") {
    REQUIRE_FALSE(h.hold->expired(start + KeyHold::kLimitMs - 1));
    REQUIRE(h.hold->expired(start + KeyHold::kLimitMs));
    h.hold->expire();
    REQUIRE(h.hold->on_release_marker(1).broken);
    REQUIRE_FALSE(h.hold->holding());
  }
  SECTION("still holds between the limits, so order survives the replay") {
    REQUIRE(h.hold->on_key(press(vk::A), start + KeyHold::kLimitMs + 1) == Decision::Held);
  }
  SECTION("past the hard limit it stops holding whatever happens") {
    h.hold->on_key(press(vk::A), start + 1);
    REQUIRE(h.hold->on_key(press(vk::Z), start + KeyHold::kHardLimitMs) ==
            Decision::PassBroken);
    REQUIRE_FALSE(h.hold->holding());
    REQUIRE(h.take() == 1);  // what was held can still be replayed
  }
  SECTION("a broken report does not carry over") {
    h.hold->expire();
    h.hold->start(2, start);
    REQUIRE_FALSE(h.hold->on_release_marker(2).broken);
  }
}

TEST_CASE("hold: full", "[hold]") {
  Held h;
  h.hold->start(1, 0);
  for (std::size_t i = 0; i < KeyHold::kCapacity; ++i)
    REQUIRE(h.hold->on_key(press(vk::A), 1) == Decision::Held);
  REQUIRE(h.hold->on_key(press(vk::Z), 1) == Decision::PassBroken);
  REQUIRE_FALSE(h.hold->holding());
  REQUIRE(h.take() == KeyHold::kCapacity);
  REQUIRE(zeroed(*h.hold));
}

TEST_CASE("hold: a failed replay discards", "[hold][privacy]") {
  Held h;
  h.hold->start(1, 0);
  h.hold->on_key(press(vk::A), 1);
  h.hold->abort();
  REQUIRE_FALSE(h.hold->holding());
  REQUIRE(h.take() == 0);
  REQUIRE(zeroed(*h.hold));
}
