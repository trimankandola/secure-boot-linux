// Sends messages through a ring from one thread to another and checks each one.
// Threads instead of processes, because ThreadSanitizer only sees one process.
#pragma once

#include <cstdint>
#include <memory>
#include <thread>

#include "message.h"

struct Result {
  std::uint64_t wrong_number = 0;
  std::uint64_t incomplete = 0;
};

template <typename Ring>
Result send_between_threads(std::uint64_t count) {
  auto ring = std::make_unique<Ring>();
  std::thread writer([&ring, count] {
    for (std::uint64_t i = 0; i < count; ++i) {
      const Message message = Message::make(i);
      while (!ring->try_push(message)) std::this_thread::yield();
    }
  });
  Result result;
  for (std::uint64_t i = 0; i < count; ++i) {
    Message message;
    while (!ring->try_pop(message)) std::this_thread::yield();
    if (message.sequence != i) ++result.wrong_number;
    if (!message.complete()) ++result.incomplete;
  }
  writer.join();
  return result;
}
