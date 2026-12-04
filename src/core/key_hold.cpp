#include "key_hold.hpp"

#include "input_event.hpp"

namespace textlib::core {
namespace {

// A key that cannot be sent again must never be kept.
bool replayable(std::uint16_t key) { return key != 0 && key < 0xFF && key != vk::Packet; }

}  // namespace

void KeyHold::start(std::uint8_t id, std::uint32_t now_ms) {
  id_.store(id);
  broken_.store(false);
  started_ms_.store(now_ms);
  holding_.store(true);
}

KeyHold::Decision KeyHold::on_key(const HeldKey& key, std::uint32_t now_ms) {
  if (!holding_.load() || !replayable(key.vk)) return Decision::Pass;
  const auto tail = tail_.load(std::memory_order_relaxed);
  // Unsigned difference, so the tick count may wrap.
  if (now_ms - started_ms_.load() >= kHardLimitMs ||
      tail - head_.load(std::memory_order_acquire) == kCapacity) {
    holding_.store(false);
    return Decision::PassBroken;
  }
  slots_[tail % kCapacity] = key;
  tail_.store(tail + 1, std::memory_order_release);
  return Decision::Held;
}

KeyHold::Release KeyHold::on_release_marker(std::uint8_t id) {
  if (id != id_.load()) return {};
  Release result;
  result.broken = broken_.exchange(false);
  result.replay_again =
      tail_.load(std::memory_order_relaxed) != head_.load(std::memory_order_acquire);
  if (!result.replay_again) holding_.store(false);
  return result;
}

bool KeyHold::holding() const { return holding_.load(); }
std::uint8_t KeyHold::id() const { return id_.load(); }

bool KeyHold::expired(std::uint32_t now_ms) const {
  return holding_.load() && now_ms - started_ms_.load() >= kLimitMs;
}

void KeyHold::expire() { broken_.store(true); }

std::size_t KeyHold::take(std::span<HeldKey> out) {
  auto head = head_.load(std::memory_order_relaxed);
  const auto tail = tail_.load(std::memory_order_acquire);
  std::size_t count = 0;
  while (head != tail && count < out.size()) {
    HeldKey& slot = slots_[head % kCapacity];
    out[count++] = slot;
    slot = HeldKey{};
    head_.store(++head, std::memory_order_release);
  }
  return count;
}

void KeyHold::abort() {
  holding_.store(false);
  HeldKey discard[1];
  while (take(discard) != 0) discard[0] = {};
}

}  // namespace textlib::core
