// Facts about this machine that the ring buffer relies on.
#include <unistd.h>

#include <atomic>
#include <cstddef>

#include <gtest/gtest.h>

// An atomic that hides a lock would not work between two processes: the lock would not be shared.
TEST(Platform, SizeTAtomicNeedsNoLock) {
  EXPECT_TRUE(std::atomic<std::size_t>::is_always_lock_free);
}

// Shared memory holds plain bytes. The atomic must not add anything of its own.
TEST(Platform, SizeTAtomicIsAsLargeAsSizeT) {
  EXPECT_EQ(sizeof(std::atomic<std::size_t>), sizeof(std::size_t));
}

// The ring buffer keeps its two counters 64 bytes apart, so that they are never in the same cache line.
TEST(Platform, CacheLineIs64Bytes) {
  EXPECT_EQ(sysconf(_SC_LEVEL1_DCACHE_LINESIZE), 64);
}
