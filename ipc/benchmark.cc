// Compares the ring with and without alignas(64), between two processes on two CPUs.
//   benchmark WRITER_CPU READER_CPU ROUNDS
#include <sched.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "shared_object.h"
#include "spsc_ring.h"

namespace {

constexpr std::uint64_t kDelayMessages = 1'000'000;
constexpr std::uint64_t kFastMessages = 20'000'000;
constexpr std::int64_t kPauseNs = 1000;  // between two messages, so that the ring stays almost empty

using Apart = SpscRing<std::int64_t, 1024, 64>;
using Together = SpscRing<std::int64_t, 1024, alignof(std::atomic<std::size_t>)>;

std::int64_t now_ns() {
  // The same clock for both processes
  return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

void relax() {
#if defined(__x86_64__)
  __builtin_ia32_pause();
#elif defined(__aarch64__)
  asm volatile("yield");
#endif
}

void run_on(int cpu) {
  cpu_set_t set;
  CPU_ZERO(&set);
  CPU_SET(cpu, &set);
  if (sched_setaffinity(0, sizeof(set), &set) != 0) std::perror("sched_setaffinity"), std::exit(1);
}

// How often does the PC stop a program that only reads the clock? Without any ring.
void print_pauses(int cpu) {
  run_on(cpu);
  std::int64_t longest = 0, lost = 0;
  int count = 0;
  const std::int64_t start = now_ns();
  std::int64_t last = start;
  while (last - start < 3'000'000'000) {
    const std::int64_t now = now_ns();
    if (now - last > 5'000) ++count, lost += now - last, longest = std::max(longest, now - last);
    last = now;
  }
  std::printf("CPU %d alone for 3 s: %d pauses over 5 us, %.2f %% of the time, longest %.0f us\n", cpu, count,
              static_cast<double>(lost) / 3e7, static_cast<double>(longest) / 1e3);
}

struct Round {
  double p50, p99, p999;  // ns
  double ns_per_message;
};

template <typename Ring>
Round measure(int writer_cpu, int reader_cpu) {
  const std::string name = "/spsc_benchmark_" + std::to_string(getpid());
  auto ring = SharedObject<Ring>::create(name);
  const pid_t writer = fork();
  if (writer < 0) std::perror("fork"), std::exit(1);
  if (writer == 0) {
    run_on(writer_cpu);
    std::int64_t next = now_ns();
    for (std::uint64_t i = 0; i < kDelayMessages; ++i) {
      next += kPauseNs;
      while (now_ns() < next) relax();
      const std::int64_t sent = now_ns();  // once: waiting for a free slot is part of the delay
      while (!ring->try_push(sent)) relax();
    }
    for (std::uint64_t i = 0; i < kFastMessages; ++i) {
      while (!ring->try_push(static_cast<std::int64_t>(i))) relax();
    }
    _exit(0);  // without cleaning up: the memory belongs to the reader
  }

  run_on(reader_cpu);
  std::vector<std::int64_t> delay(kDelayMessages);
  std::int64_t value = 0;
  for (auto& d : delay) {
    while (!ring->try_pop(value)) relax();
    d = now_ns() - value;
  }
  while (!ring->try_pop(value)) relax();
  const std::int64_t start = now_ns();
  bool in_order = value == 0;
  for (std::uint64_t i = 1; i < kFastMessages; ++i) {
    while (!ring->try_pop(value)) relax();
    in_order &= value == static_cast<std::int64_t>(i);
  }
  const std::int64_t time = now_ns() - start;
  int status = 0;
  waitpid(writer, &status, 0);
  if (!in_order || status != 0) std::fprintf(stderr, "messages were lost\n"), std::exit(1);

  std::sort(delay.begin(), delay.end());
  const auto percentile = [&](double p) { return static_cast<double>(delay[static_cast<std::size_t>(p * (delay.size() - 1))]); };
  return {percentile(0.50), percentile(0.99), percentile(0.999), static_cast<double>(time) / (kFastMessages - 1)};
}

void print(const char* name, std::vector<Round> rounds) {
  const auto column = [&](double Round::*field) {
    std::sort(rounds.begin(), rounds.end(), [&](const Round& a, const Round& b) { return a.*field < b.*field; });
    char text[64];
    std::snprintf(text, sizeof(text), "%.1f (%.1f-%.1f)", rounds[rounds.size() / 2].*field, rounds.front().*field,
                  rounds.back().*field);
    return std::string(text);
  };
  std::printf("| %s | %s | %s | %s | %s |\n", name, column(&Round::p50).c_str(), column(&Round::p99).c_str(),
              column(&Round::p999).c_str(), column(&Round::ns_per_message).c_str());
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) return std::fprintf(stderr, "usage: benchmark WRITER_CPU READER_CPU ROUNDS\n"), 2;
  const int writer = std::atoi(argv[1]), reader = std::atoi(argv[2]), rounds = std::atoi(argv[3]);
  print_pauses(writer);
  print_pauses(reader);
  std::vector<Round> apart, together;
  for (int i = 0; i < rounds; ++i) {  // alternate, so that a slow moment of the PC hits both
    apart.push_back(measure<Apart>(writer, reader));
    together.push_back(measure<Together>(writer, reader));
  }
  std::printf("\nwriter on CPU %d, reader on CPU %d, %d rounds: median (lowest-highest), in ns\n\n", writer, reader, rounds);
  std::printf("| counters | delay p50 | delay p99 | delay p99.9 | time per message, full speed |\n|---|---|---|---|---|\n");
  print("alignas(64)", apart);
  print("next to each other", together);
}
