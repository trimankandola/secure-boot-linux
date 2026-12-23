// Performance counter helpers, separate from main() so they can be unit tested.
#pragma once
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <cerrno>
#include <cstdint>
#include <functional>

namespace pmu {

inline int open_counter(uint32_t type, uint64_t config) {
    perf_event_attr attr{};
    attr.size = sizeof(attr);
    attr.type = type;
    attr.config = config;
    attr.disabled = 1;
    attr.exclude_kernel = 1;
    attr.exclude_hv = 1;
    return static_cast<int>(syscall(SYS_perf_event_open, &attr, 0, -1, -1, 0));
}

struct Counter {
    int fd;            // < 0 if no counter could be opened (errno is set)
    const char* name;
    int hw_errno;      // why the hardware counter was refused, 0 if it was not
};

using Opener = std::function<int(uint32_t, uint64_t)>;

// Prefers the hardware instruction counter, falls back to the software task clock.
inline Counter open_best_counter(const Opener& open = open_counter) {
    int fd = open(PERF_TYPE_HARDWARE, PERF_COUNT_HW_INSTRUCTIONS);
    if (fd >= 0) return {fd, "instructions (hardware PMU)", 0};
    const int hw_errno = errno;
    fd = open(PERF_TYPE_SOFTWARE, PERF_COUNT_SW_TASK_CLOCK);
    return {fd, "task-clock ns (software)", hw_errno};
}

// Counts while running a loop of the given length. Returns false if the read fails.
inline bool count_loop(int fd, uint64_t iterations, uint64_t& count) {
    ioctl(fd, PERF_EVENT_IOC_RESET, 0);
    ioctl(fd, PERF_EVENT_IOC_ENABLE, 0);
    volatile uint64_t sum = 0;
    for (uint64_t i = 0; i < iterations; ++i) sum = sum + i;
    ioctl(fd, PERF_EVENT_IOC_DISABLE, 0);
    return read(fd, &count, sizeof(count)) == sizeof(count);
}

}  // namespace pmu
