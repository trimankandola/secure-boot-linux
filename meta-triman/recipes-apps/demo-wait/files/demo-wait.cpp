// Uses the driver behind /dev/triman-demo.
//   demo-wait wait [N]   sleep until the next N interrupts, one line for each
//   demo-wait poll MS    is there an interrupt within MS milliseconds?
//   demo-wait count      interrupts so far
//   demo-wait reset      start counting at 0 again
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <triman-demo.h>

namespace {

int fail(const char* what) {
  std::fprintf(stderr, "demo-wait: %s: %s\n", what, std::strerror(errno));
  return 1;
}

std::int64_t now_ns() {
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);  // the clock that the driver uses
  return t.tv_sec * 1'000'000'000LL + t.tv_nsec;
}

int wait_for(int fd, int events) {
  for (int i = 0; i < events; ++i) {
    triman_demo_event event{};
    const ssize_t size = read(fd, &event, sizeof(event));  // sleeps here
    if (size < 0) return fail("read");
    const auto delay_us = (now_ns() - static_cast<std::int64_t>(event.time_ns)) / 1000;
    std::printf("interrupt %u, woken up %lld us later, missed %u\n", event.count, static_cast<long long>(delay_us),
                event.missed);
    std::fflush(stdout);
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  const std::string command = argc > 1 ? argv[1] : "";
  const int number = argc > 2 ? std::atoi(argv[2]) : 1;
  const int fd = open("/dev/triman-demo", command == "reset" ? O_RDWR : O_RDONLY);
  if (fd < 0) return fail("/dev/triman-demo");

  if (command == "wait") return wait_for(fd, number);
  if (command == "poll") {
    pollfd p{fd, POLLIN, 0};
    const int ready = poll(&p, 1, number);
    if (ready < 0) return fail("poll");
    std::printf("%s\n", ready == 0 ? "nothing happened" : p.revents & POLLIN ? "an interrupt is waiting" : "the device is gone");
    return 0;
  }
  if (command == "count") {
    std::uint32_t count = 0;
    if (ioctl(fd, TRIMAN_DEMO_GET_COUNT, &count) != 0) return fail("get count");
    std::printf("%u\n", count);
    return 0;
  }
  if (command == "reset") return ioctl(fd, TRIMAN_DEMO_RESET) == 0 ? 0 : fail("reset");
  std::fprintf(stderr, "usage: demo-wait wait [N] | poll MS | count | reset\n");
  return 2;
}
