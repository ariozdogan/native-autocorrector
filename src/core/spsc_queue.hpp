// Pure core: lock-free single-producer, single-consumer queue.
#pragma once

#include <atomic>
#include <cstddef>
#include <type_traits>

namespace textlib::core {

// push() is for the producer thread; pop() and discard_if_lost() for the
// consumer. Nothing allocates or blocks. Consumed slots are zeroed, because
// events hold typed keys.
//
// Once a push fails, pop() delivers nothing until the consumer calls
// discard_if_lost(): what is queued can no longer be trusted.
template <class T, std::size_t N>
class SpscQueue {
  static_assert(N > 0 && (N & (N - 1)) == 0, "N must be a power of two");
  static_assert(std::is_trivially_copyable_v<T>);
  static_assert(std::atomic<std::size_t>::is_always_lock_free);

 public:
  // False if the queue is full; the loss is remembered.
  bool push(const T& value) noexcept {
    const auto tail = tail_.load(std::memory_order_relaxed);
    if (tail - head_.load(std::memory_order_acquire) == N) {
      lost_.store(true, std::memory_order_release);
      return false;
    }
    slots_[tail & (N - 1)] = value;
    tail_.store(tail + 1, std::memory_order_release);
    return true;
  }

  bool pop(T& out) noexcept {
    const auto head = head_.load(std::memory_order_relaxed);
    if (head == tail_.load(std::memory_order_acquire)) return false;
    // Checked after tail_: anything pushed after a loss implies we see it here.
    if (lost_.load(std::memory_order_acquire)) return false;
    out = slots_[head & (N - 1)];
    release(head);
    return true;
  }

  // If an event was lost, empties the queue and returns true.
  bool discard_if_lost() noexcept {
    if (!lost_.exchange(false, std::memory_order_acq_rel)) return false;
    const auto tail = tail_.load(std::memory_order_acquire);
    for (auto head = head_.load(std::memory_order_relaxed); head != tail; ++head)
      release(head);
    return true;
  }

  // TEST ONLY: not synchronised.
  const T& slot_for_testing(std::size_t i) const noexcept { return slots_[i]; }

 private:
  void release(std::size_t head) noexcept {
    slots_[head & (N - 1)] = T{};
    head_.store(head + 1, std::memory_order_release);
  }

  T slots_[N]{};
  std::atomic<std::size_t> head_{0};  // next to read; written by the consumer
  std::atomic<std::size_t> tail_{0};  // next to write; written by the producer
  std::atomic<bool> lost_{false};
};

}  // namespace textlib::core
