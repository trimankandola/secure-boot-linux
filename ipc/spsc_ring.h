// A ring buffer for exactly one writer and one reader (SPSC: single producer, single consumer).
// It needs no lock, and it can be placed in memory that two processes share.
#pragma once

#include <atomic>
#include <cstddef>
#include <type_traits>

// Align is only there for the benchmark. 64 bytes is one cache line on x86 and on most ARM processors.
template <typename T, std::size_t N, std::size_t Align = 64>
class SpscRing {
  static_assert(N > 0 && (N & (N - 1)) == 0, "N must be a power of two");
  // The reader gets a copy of the bytes. A pointer inside T would mean nothing in another process.
  static_assert(std::is_trivially_copyable_v<T>, "T must be plain bytes");
  static_assert(std::atomic<std::size_t>::is_always_lock_free, "a hidden lock would not be shared");

 public:
  // Writer only. Returns false if the ring is full.
  bool try_push(const T& item) {
    const std::size_t written = written_.load(std::memory_order_relaxed);  // only we change it
    // acquire: the reader has finished with the slot before we use it again
    if (written - read_.load(std::memory_order_acquire) == N) return false;
    slots_[written & (N - 1)] = item;
    // release: whoever sees the new count also sees the data in the slot
    written_.store(written + 1, std::memory_order_release);
    return true;
  }

  // Reader only. Returns false if the ring is empty.
  bool try_pop(T& item) {
    const std::size_t read = read_.load(std::memory_order_relaxed);  // only we change it
    // acquire: pairs with the writer's release, so the slot is completely written
    if (written_.load(std::memory_order_acquire) == read) return false;
    item = slots_[read & (N - 1)];
    // release: we are done with the slot
    read_.store(read + 1, std::memory_order_release);
    return true;
  }

 private:
  // Both only count up. "& (N - 1)" turns a count into a slot, so all N slots can be used.
  // Each has its own cache line, so that the writer and the reader do not slow each other down.
  alignas(Align) std::atomic<std::size_t> written_{0};
  alignas(Align) std::atomic<std::size_t> read_{0};
  alignas(Align) alignas(T) T slots_[N];
};
