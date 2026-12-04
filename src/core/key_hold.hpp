// Pure core: holds the user's keys for the moment an edit takes, so they can be
// replayed after it. Held keys are typed text: never log them; slots are zeroed.
//
// Two threads share a KeyHold without locks. The hook thread calls start(),
// on_key() and on_release_marker(); the replaying thread calls take(), expire()
// and abort(). Nothing allocates or blocks.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

namespace textlib::core {

struct HeldKey {
  std::uint16_t vk = 0;
  std::uint16_t scan = 0;
  bool extended = false;
  bool down = true;
};

class KeyHold {
 public:
  static constexpr std::size_t kCapacity = 64;
  static constexpr std::uint32_t kLimitMs = 200;      // then replay and release
  static constexpr std::uint32_t kHardLimitMs = 400;  // then stop holding regardless

  enum class Decision {
    Pass,        // not holding, or a key that cannot be replayed
    Held,        // kept: the program must not see it yet
    PassBroken,  // holding had to end early (full, or past the hard limit)
  };

  struct Release {
    bool replay_again = false;  // keys arrived during the replay; still holding
    bool broken = false;        // holding ran past its time limit
  };

  // Begins holding for edit `id`. Keys already held stay held.
  void start(std::uint8_t id, std::uint32_t now_ms);
  // A key from the user (never an injected one).
  Decision on_key(const HeldKey& key, std::uint32_t now_ms);
  // The marker that follows a replay came back. Holding ends unless more keys are
  // waiting. A marker for another edit is ignored.
  Release on_release_marker(std::uint8_t id);

  bool holding() const;
  std::uint8_t id() const;
  bool expired(std::uint32_t now_ms) const;  // holding for kLimitMs or longer
  void expire();                             // the next release reports `broken`

  // Moves up to out.size() held keys into `out`, oldest first. Returns how many.
  std::size_t take(std::span<HeldKey> out);
  // The replay failed: stop holding and discard what is held.
  void abort();

  // TEST ONLY: not synchronised.
  const HeldKey& slot_for_testing(std::size_t i) const { return slots_[i]; }

 private:
  HeldKey slots_[kCapacity]{};
  std::atomic<std::size_t> head_{0};  // next to take
  std::atomic<std::size_t> tail_{0};  // next to fill
  std::atomic<bool> holding_{false};
  std::atomic<bool> broken_{false};
  std::atomic<std::uint8_t> id_{0};
  std::atomic<std::uint32_t> started_ms_{0};
};

}  // namespace textlib::core
