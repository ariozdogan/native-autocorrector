#include <catch2/catch_test_macros.hpp>

#include "core/lock_state.hpp"

using textlib::core::EventKind;
using textlib::core::LockState;

TEST_CASE("lock state: session lock", "[lock]") {
  LockState state;
  REQUIRE_FALSE(state.locked());
  REQUIRE(state.set_session_locked(true) == EventKind::SessionLocked);
  REQUIRE(state.locked());
  REQUIRE_FALSE(state.set_session_locked(true));
  REQUIRE(state.set_session_locked(false) == EventKind::SessionUnlocked);
  REQUIRE_FALSE(state.locked());
}

TEST_CASE("lock state: sleep counts as a lock", "[lock]") {
  LockState state;
  REQUIRE(state.set_asleep(true) == EventKind::SessionLocked);
  REQUIRE(state.set_asleep(false) == EventKind::SessionUnlocked);
  REQUIRE_FALSE(state.set_asleep(false));
}

TEST_CASE("lock state: unlocked only when both have cleared", "[lock]") {
  LockState state;
  state.set_session_locked(true);
  REQUIRE_FALSE(state.set_asleep(true));

  SECTION("waking up on the lock screen") {
    REQUIRE_FALSE(state.set_asleep(false));
    REQUIRE(state.locked());
    REQUIRE(state.set_session_locked(false) == EventKind::SessionUnlocked);
  }
  SECTION("unlock reported before wake") {
    REQUIRE_FALSE(state.set_session_locked(false));
    REQUIRE(state.locked());
    REQUIRE(state.set_asleep(false) == EventKind::SessionUnlocked);
  }
}
