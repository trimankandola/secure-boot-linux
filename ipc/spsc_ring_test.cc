#include "spsc_ring.h"

#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <random>
#include <string>
#include <system_error>
#include <thread>

#include <gtest/gtest.h>

#include "message.h"
#include "shared_object.h"

namespace {

using namespace std::chrono_literals;

TEST(SpscRing, EmptyRingHasNothingToRead) {
  SpscRing<int, 4> ring;
  int value = 7;
  EXPECT_FALSE(ring.try_pop(value));
  EXPECT_EQ(value, 7);
}

TEST(SpscRing, FullRingRefusesOneMoreAndLosesNothing) {
  SpscRing<int, 4> ring;
  for (int i = 0; i < 4; ++i) EXPECT_TRUE(ring.try_push(i));
  EXPECT_FALSE(ring.try_push(99));
  int value = -1;
  for (int i = 0; i < 4; ++i) {
    ASSERT_TRUE(ring.try_pop(value));
    EXPECT_EQ(value, i);
  }
  EXPECT_FALSE(ring.try_pop(value));
}

TEST(SpscRing, KeepsTheOrderWhenItStartsAgainAtTheFirstSlot) {
  SpscRing<int, 4> ring;
  int next_in = 0, next_out = 0, value = -1;
  // Three in, three out: every round starts at another slot
  for (int round = 0; round < 100; ++round) {
    for (int i = 0; i < 3; ++i) ASSERT_TRUE(ring.try_push(next_in++));
    for (int i = 0; i < 3; ++i) {
      ASSERT_TRUE(ring.try_pop(value));
      ASSERT_EQ(value, next_out++);
    }
  }
}

// Not the process number: in Bazel's sandbox every test has the same one, but they all share /dev/shm.
std::string unique_name() {
  std::random_device random;
  return "/spsc_test_" + std::to_string(random()) + "_" + std::to_string(random());
}

TEST(SharedObject, SecondCreatorIsRefusedAndTheNameIsRemoved) {
  const std::string name = unique_name();
  {
    auto first = SharedObject<MessageRing>::create(name);
    EXPECT_THROW(SharedObject<MessageRing>::create(name), std::system_error);
  }
  EXPECT_THROW(SharedObject<MessageRing>::open(name, 10ms), std::runtime_error);
}

TEST(SharedObject, AnotherLayoutIsRefused) {
  const std::string name = unique_name();
  auto ring = SharedObject<SpscRing<int, 4>>::create(name);
  EXPECT_THROW((SharedObject<SpscRing<int, 1024>>::open(name, 10ms)), std::runtime_error);
}

TEST(TwoProcesses, AMillionMessagesArriveCompleteAndInOrder) {
  constexpr std::uint64_t kCount = 1'000'000;
  const std::string name = unique_name();
  auto ring = SharedObject<MessageRing>::create(name);

  const pid_t child = fork();
  ASSERT_GE(child, 0);
  if (child == 0) {
    // Opens the memory by name, like an unrelated program. _exit: no test output from this process.
    try {
      auto mine = SharedObject<MessageRing>::open(name, 1000ms);
      for (std::uint64_t i = 0; i < kCount; ++i) {
        const Message message = Message::make(i);
        while (!mine->try_push(message)) std::this_thread::yield();
      }
    } catch (...) {
      _exit(1);
    }
    _exit(0);
  }

  std::uint64_t received = 0;
  const auto deadline = std::chrono::steady_clock::now() + 30s;
  Message message;
  while (received < kCount && std::chrono::steady_clock::now() < deadline) {
    if (!ring->try_pop(message)) {
      std::this_thread::yield();
      continue;
    }
    if (message.sequence != received || !message.complete()) {
      ADD_FAILURE() << "message " << received << " has number " << message.sequence
                    << (message.complete() ? "" : " and is incomplete");
      break;
    }
    ++received;
  }
  if (received < kCount) kill(child, SIGKILL);
  int status = -1;
  ASSERT_EQ(waitpid(child, &status, 0), child);
  EXPECT_EQ(received, kCount);
  EXPECT_TRUE(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

}  // namespace
