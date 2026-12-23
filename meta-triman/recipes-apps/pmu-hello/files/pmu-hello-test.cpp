#include "pmu_counter.hpp"
#include <gtest/gtest.h>
#include <cstdlib>
#include <cstring>

namespace {

// Fallback logic, checked with a fake opener so it does not depend on the machine.

TEST(OpenBestCounter, PrefersHardware) {
    int calls = 0;
    const auto c = pmu::open_best_counter([&](uint32_t type, uint64_t) {
        ++calls;
        return type == PERF_TYPE_HARDWARE ? 42 : 7;
    });
    EXPECT_EQ(c.fd, 42);
    EXPECT_EQ(c.hw_errno, 0);
    EXPECT_EQ(calls, 1);
}

TEST(OpenBestCounter, FallsBackToSoftware) {
    const auto c = pmu::open_best_counter([](uint32_t type, uint64_t) {
        if (type == PERF_TYPE_SOFTWARE) return 7;
        errno = ENOENT;
        return -1;
    });
    EXPECT_EQ(c.fd, 7);
    EXPECT_EQ(c.hw_errno, ENOENT);
}

TEST(OpenBestCounter, ReportsWhenNothingOpens) {
    const auto c = pmu::open_best_counter([](uint32_t, uint64_t) {
        errno = EACCES;
        return -1;
    });
    EXPECT_LT(c.fd, 0);
    EXPECT_EQ(c.hw_errno, EACCES);
}

// Real counters, on the running kernel.

TEST(RealCounter, SoftwareClockGrowsWithWork) {
    const int fd = pmu::open_counter(PERF_TYPE_SOFTWARE, PERF_COUNT_SW_TASK_CLOCK);
    ASSERT_GE(fd, 0) << std::strerror(errno);
    uint64_t small = 0, large = 0;
    ASSERT_TRUE(pmu::count_loop(fd, 100000, small));
    ASSERT_TRUE(pmu::count_loop(fd, 20000000, large));
    close(fd);
    EXPECT_GT(small, 0u);
    EXPECT_GT(large, small);
}

// Skipped where the event does not exist. PMU_REQUIRE_HW=1 makes that a failure,
// for boards where a missing hardware counter is a real defect.
TEST(RealCounter, HardwareInstructionsCoverTheLoop) {
    const int fd = pmu::open_counter(PERF_TYPE_HARDWARE, PERF_COUNT_HW_INSTRUCTIONS);
    if (fd < 0) {
        const char* why = std::strerror(errno);
        if (std::getenv("PMU_REQUIRE_HW")) FAIL() << "hardware counter required: " << why;
        GTEST_SKIP() << "no hardware instruction counter: " << why;
    }
    constexpr uint64_t iterations = 1000000;
    uint64_t count = 0;
    ASSERT_TRUE(pmu::count_loop(fd, iterations, count));
    close(fd);
    EXPECT_GT(count, iterations);  // every iteration needs several instructions
}

}  // namespace
