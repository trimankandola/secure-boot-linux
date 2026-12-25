// The message that the example programs and the tests send.
#pragma once

#include <cstdint>

#include "spsc_ring.h"

struct Message {
  std::uint64_t sequence;
  std::uint64_t data[6];
  std::uint64_t checksum;

  static Message make(std::uint64_t sequence) {
    Message m{sequence, {}, 0};
    for (std::uint64_t i = 0; i < 6; ++i) m.data[i] = sequence * 31 + i;
    m.checksum = m.sum();
    return m;
  }
  // False if parts of the message are missing or come from another message.
  bool complete() const { return checksum == sum(); }

 private:
  std::uint64_t sum() const {
    std::uint64_t s = sequence ^ 0x5a5a5a5a5a5a5a5a;
    for (std::uint64_t d : data) s = s * 1099511628211u + d;
    return s;
  }
};

using MessageRing = SpscRing<Message, 1024>;
