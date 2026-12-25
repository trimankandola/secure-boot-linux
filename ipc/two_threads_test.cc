#include "two_threads.h"

#include <gtest/gtest.h>

// Most useful with the race detector: bazelisk test --config=tsan //:two_threads_test
TEST(TwoThreads, MessagesArriveCompleteAndInOrder) {
  const Result result = send_between_threads<MessageRing>(300'000);
  EXPECT_EQ(result.wrong_number, 0u);
  EXPECT_EQ(result.incomplete, 0u);
}
