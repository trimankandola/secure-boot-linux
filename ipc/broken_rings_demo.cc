// Runs the ring and two versions of it that are broken on purpose.
//   broken_rings_demo right|relaxed|counter_first COUNT
#include <cstdio>
#include <cstdlib>
#include <string>

#include "counter_first_ring.h"
#include "relaxed_ring.h"
#include "two_threads.h"

int main(int argc, char** argv) {
  if (argc != 3) return std::fprintf(stderr, "usage: broken_rings_demo right|relaxed|counter_first COUNT\n"), 2;
  const std::string which = argv[1];
  const std::uint64_t count = std::strtoull(argv[2], nullptr, 10);
  Result result;
  if (which == "right") {
    result = send_between_threads<SpscRing<Message, 1024>>(count);
  } else if (which == "relaxed") {
    result = send_between_threads<RelaxedRing<Message, 1024>>(count);
  } else if (which == "counter_first") {
    result = send_between_threads<CounterFirstRing<Message, 1024>>(count);
  } else {
    return 2;
  }
  std::printf("%s: %llu messages, %llu with a wrong number, %llu incomplete\n", which.c_str(),
              static_cast<unsigned long long>(count), static_cast<unsigned long long>(result.wrong_number),
              static_cast<unsigned long long>(result.incomplete));
  return result.wrong_number || result.incomplete;
}
