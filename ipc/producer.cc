// Writes numbered messages into the ring that the consumer created.
//   producer NAME COUNT
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <thread>

#include "message.h"
#include "shared_object.h"

int main(int argc, char** argv) try {
  if (argc != 3) return std::fprintf(stderr, "usage: producer NAME COUNT\n"), 2;
  const std::uint64_t count = std::strtoull(argv[2], nullptr, 10);
  auto ring = SharedObject<MessageRing>::open(argv[1], std::chrono::seconds(5));
  std::uint64_t full = 0;
  for (std::uint64_t i = 0; i < count; ++i) {
    const Message message = Message::make(i);
    auto waiting_since = std::chrono::steady_clock::now();
    while (!ring->try_push(message)) {
      ++full;
      std::this_thread::yield();
      if (std::chrono::steady_clock::now() - waiting_since > std::chrono::seconds(3)) {
        std::printf("producer %d: ring full for 3 seconds, is the consumer gone? stopped at %llu\n", getpid(),
                    static_cast<unsigned long long>(i));
        return 1;
      }
    }
  }
  std::printf("producer %d: sent %llu messages, found the ring full %llu times\n", getpid(),
              static_cast<unsigned long long>(count), static_cast<unsigned long long>(full));
} catch (const std::exception& e) {
  std::fprintf(stderr, "producer: %s\n", e.what());
  return 1;
}
