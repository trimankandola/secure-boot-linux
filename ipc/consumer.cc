// Creates the ring, reads the messages and checks each one.
//   consumer NAME COUNT
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <thread>

#include "message.h"
#include "shared_object.h"

int main(int argc, char** argv) try {
  if (argc != 3) return std::fprintf(stderr, "usage: consumer NAME COUNT\n"), 2;
  const std::uint64_t count = std::strtoull(argv[2], nullptr, 10);
  auto ring = SharedObject<MessageRing>::create(argv[1]);
  std::uint64_t wrong_order = 0, incomplete = 0;
  for (std::uint64_t i = 0; i < count; ++i) {
    Message message;
    auto waiting_since = std::chrono::steady_clock::now();
    while (!ring->try_pop(message)) {
      std::this_thread::yield();
      if (std::chrono::steady_clock::now() - waiting_since > std::chrono::seconds(3)) {
        std::printf("consumer %d: nothing for 3 seconds, is the producer gone? got %llu of %llu\n", getpid(),
                    static_cast<unsigned long long>(i), static_cast<unsigned long long>(count));
        return 1;
      }
    }
    if (message.sequence != i) ++wrong_order;
    if (!message.complete()) ++incomplete;
  }
  std::printf("consumer %d: got %llu messages, %llu out of order, %llu incomplete\n", getpid(),
              static_cast<unsigned long long>(count), static_cast<unsigned long long>(wrong_order),
              static_cast<unsigned long long>(incomplete));
  return wrong_order || incomplete;
} catch (const std::exception& e) {
  std::fprintf(stderr, "consumer: %s\n", e.what());
  return 1;
}
