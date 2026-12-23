// pmu-hello: counts instructions (hardware PMU) for a loop,
// falling back to task-clock (software) if no hardware counter exists
#include "pmu_counter.hpp"
#include <cstring>
#include <iostream>

int main() {
    const pmu::Counter counter = pmu::open_best_counter();
    const int err = errno;
    if (counter.hw_errno) {
        std::cerr << "hardware counter unavailable: " << std::strerror(counter.hw_errno) << "\n";
    }
    if (counter.fd < 0) {
        std::cerr << "perf_event_open failed: " << std::strerror(err)
                  << " (is CONFIG_PERF_EVENTS set?)\n";
        return 1;
    }
    uint64_t count = 0;
    if (!pmu::count_loop(counter.fd, 10000000, count)) {
        std::cerr << "read failed\n";
        return 1;
    }
    close(counter.fd);
    std::cout << "pmu-hello: " << counter.name << " = " << count << "\n";
    return 0;
}
