#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <thread>

#include "core/input_event.hpp"
#include "core/spsc_queue.hpp"

using textlib::core::Origin;
using textlib::core::origin_of;
using textlib::core::SpscQueue;

TEST_CASE("input: origin of an event", "[input]") {
  constexpr std::uintptr_t tag = 0x1234;
  REQUIRE(origin_of(false, 0, tag) == Origin::User);
  REQUIRE(origin_of(true, tag, tag) == Origin::Self);
  REQUIRE(origin_of(true, 0, tag) == Origin::OtherProgram);
  REQUIRE(origin_of(true, tag + 1, tag) == Origin::OtherProgram);
  REQUIRE(origin_of(false, tag, tag) == Origin::User);
}

TEST_CASE("queue: order and wrap-around", "[queue]") {
  SpscQueue<int, 4> q;
  int out = 0;
  REQUIRE_FALSE(q.pop(out));
  for (int round = 0; round < 5; ++round) {
    for (int i = 1; i <= 3; ++i) REQUIRE(q.push(round * 10 + i));
    for (int i = 1; i <= 3; ++i) {
      REQUIRE(q.pop(out));
      REQUIRE(out == round * 10 + i);
    }
  }
  REQUIRE_FALSE(q.pop(out));
}

TEST_CASE("queue: loss", "[queue]") {
  SpscQueue<int, 4> q;
  int out = 0;
  REQUIRE_FALSE(q.discard_if_lost());
  for (int i = 1; i <= 4; ++i) REQUIRE(q.push(i));

  SECTION("a full queue rejects the push and stops delivering") {
    REQUIRE_FALSE(q.push(5));
    REQUIRE_FALSE(q.pop(out));
  }

  SECTION("discarding empties the queue once, then it works again") {
    q.push(5);
    REQUIRE(q.discard_if_lost());
    REQUIRE_FALSE(q.discard_if_lost());
    REQUIRE_FALSE(q.pop(out));
    REQUIRE(q.push(6));
    REQUIRE(q.pop(out));
    REQUIRE(out == 6);
  }
}

TEST_CASE("queue: consumed slots are zeroed", "[queue][privacy]") {
  SpscQueue<int, 4> q;
  int out = 0;

  SECTION("after pop") {
    REQUIRE(q.push(7));
    REQUIRE(q.slot_for_testing(0) == 7);
    q.pop(out);
    REQUIRE(q.slot_for_testing(0) == 0);
  }

  SECTION("after discard") {
    for (int i = 1; i <= 4; ++i) q.push(i);
    q.push(5);
    REQUIRE(q.discard_if_lost());
    for (std::size_t i = 0; i < 4; ++i) REQUIRE(q.slot_for_testing(i) == 0);
  }
}

TEST_CASE("queue: transfers between two threads in order", "[queue][thread]") {
  constexpr int total = 100000;
  SpscQueue<int, 64> q;
  std::atomic<int> consumed{0};
  std::atomic<bool> done{false};
  std::atomic<bool> push_failed{false};
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);

  std::thread producer([&] {
    for (int i = 1; i <= total && !push_failed; ++i) {
      // Never overfill: wait for room.
      while (i - consumed.load() > 64 && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
      if (!q.push(i)) push_failed = true;
    }
    done = true;
  });

  int expected = 1;
  bool in_order = true;
  int out = 0;
  while (std::chrono::steady_clock::now() < deadline) {
    const bool finished = done.load();
    if (q.pop(out)) {
      in_order = in_order && out == expected;
      ++expected;
      consumed = expected - 1;
    } else if (finished) {
      break;
    }
  }
  producer.join();

  REQUIRE_FALSE(push_failed.load());
  REQUIRE(in_order);
  REQUIRE(expected == total + 1);
}
