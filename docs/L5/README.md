# L5: two programs pass 5 million messages through shared memory, without a lock

## What it does

A C++17 ring buffer for one writer and one reader, placed in POSIX shared memory so that two separate programs can use it. It is built and tested with Bazel and googletest, checked with ThreadSanitizer, and measured with and without `alignas(64)`. It runs on the development PC, not on the QEMU device.

## How it works

```mermaid
flowchart LR
  P["producer<br/>(process 1)"] -->|"1. write the message<br/>2. written + 1, release"| M
  subgraph M["Shared memory /dev/shm/NAME"]
    W["written"]
    R["read"]
    S["slots 0 ... N-1"]
  end
  M -->|"1. load written, acquire<br/>2. copy the message<br/>3. read + 1, release"| C["consumer<br/>(process 2)"]
```

1. **Two counters that only count up.** Only the writer changes `written`, only the reader changes `read`. The difference is the number of messages waiting: 0 is empty, N is full.
2. **`count & (N - 1)`** gives the slot. This needs N to be a power of two, and it lets all N slots be used.
3. **First the data, then the counter.** `release` on the counter makes the data visible first, and `acquire` on the other side makes sure it is seen. The same pair protects a slot before the writer uses it again.
4. **`alignas(64)`** puts each counter in its own cache line, so that the two sides do not slow each other down.
5. **Plain bytes only.** A pointer would mean nothing in the other process, so the ring accepts only trivially copyable types.
6. **The second process waits** for a "ready" flag, so it never sees a half-made ring, and refuses memory of another size.

| Part | File |
|---|---|
| Ring buffer, shared memory | [spsc_ring.h](../../ipc/spsc_ring.h), [shared_object.h](../../ipc/shared_object.h) |
| The two programs | [producer.cc](../../ipc/producer.cc), [consumer.cc](../../ipc/consumer.cc) |
| Tests | [spsc_ring_test.cc](../../ipc/spsc_ring_test.cc), [two_threads_test.cc](../../ipc/two_threads_test.cc), [platform_test.cc](../../ipc/platform_test.cc) |
| Rings broken on purpose | [broken_rings_demo.cc](../../ipc/broken_rings_demo.cc), made from the real header in [BUILD.bazel](../../ipc/BUILD.bazel) |
| Benchmark | [benchmark.cc](../../ipc/benchmark.cc) |

## How to run

You need g++ and [Bazelisk](https://github.com/bazelbuild/bazelisk). It downloads the Bazel version named in `.bazelversion`.

```bash
cd ~/secure-boot-linux/ipc
bazelisk test -c opt //...              # all tests
bazelisk test --config=tsan //...       # the same with the race detector
bazelisk build -c opt //...
./bazel-bin/consumer /demo 5000000 &    # two separate programs
./bazel-bin/producer /demo 5000000; wait
./bazel-bin/broken_rings_demo relaxed 5000000
./bazel-bin/broken_rings_demo counter_first 5000000
./bazel-bin/benchmark 2 4 3             # writer on CPU 2, reader on CPU 4, 3 rounds
```

## Evidence

| Test | Expected | Actual | Log |
|---|---|---|---|
| Empty, full, starting again at slot 0 | refused, refused, order kept | as expected | [03](logs/03-ring-tests.log) |
| Two processes, 1 million messages, 100 runs | complete and in order | 100 of 100 | [05b](logs/05b-hundred-runs.log) |
| Two separate programs, 5 million messages | complete and in order | 0 out of order, 0 incomplete | [04](logs/04-two-programs.log) |
| One side is killed | the other one does not wait forever | gives up after 3 seconds | [04](logs/04-two-programs.log) |
| ThreadSanitizer on the real ring | no report | no report | [10](logs/10-tests-with-race-detector.log), [12](logs/12-tests-after-benchmark-change.log) |
| Without `release` and `acquire` | a bug | **no error in 25 million messages**, but ThreadSanitizer reports a race | [07](logs/07-broken-rings-normal.log), [08](logs/08-broken-rings-tsan.log) |
| Counter before data | wrong messages | 106 to 228 wrong per 5 million | [07](logs/07-broken-rings-normal.log) |
| The commands above | work as written | as expected | [13](logs/13-readme-commands.log) |

### Why the relaxed ring passes on this PC

| | With `release` / `acquire` | Relaxed |
|---|---|---|
| Intel | `mov` | `mov`: the same program |
| ARM Cortex-A57 | `stlr`, `ldar` | `str`, `ldr` |

An Intel processor keeps this order by itself. An ARM processor may change it ([09](logs/09-instructions-intel-and-arm.log)).

### Speed

Two processes on two CPUs, 11 alternating rounds, median (lowest-highest) ([11](logs/11-benchmark.log)):

| Counters | Delay p50 | Delay p99 | Delay p99.9 | Time per message at full speed |
|---|---|---|---|---|
| `alignas(64)` | 161 ns (155-161) | 70 us (23-112) | 4.7 ms (1.0-9.8) | **8.8 ns** (7.8-11.0) |
| next to each other | 180 ns (174-183) | 71 us (20-231) | 6.9 ms (3.2-9.6) | **26.7 ns** (17.7-30.1) |

Compare only p50 and the full speed. This PC (WSL2, a virtual machine) stops any program for 4 to 5 % of the time, up to 12 ms at once, and that decides p99 and p99.9.

**Not verified:** the relaxed ring failing on a real ARM chip, the benchmark on real hardware without a virtual machine, and false sharing itself with hardware counters (it is the explanation that fits the numbers).

## What broke and why

The most useful ones; all of them are in [ISSUES.md](ISSUES.md).

| Symptom | Root cause | Fix | Log |
|---|---|---|---|
| The test passed alone and failed 86 of 100 times in parallel | the memory's name was made from the process number, which is the same in every Bazel sandbox | random names | [05a](logs/05a-same-name-in-every-run.log), [05b](logs/05b-hundred-runs.log) |
| ThreadSanitizer did not start | most likely this compiler's version cannot handle the random addresses of a recent kernel | `setarch -R` for the tests | [08](logs/08-broken-rings-tsan.log) |
| The slowest messages took milliseconds | the PC pauses programs | measure those pauses too, and do not compare the slowest cases | [11](logs/11-benchmark.log) |
| **Open:** a killed consumer leaves its memory behind | a killed process cannot clean up | none on purpose, remove it by hand | [04](logs/04-two-programs.log) |

## What I learned

A ring buffer lets one program pass messages to another through shared memory without a lock, because each of the two counters has only one owner. The writer puts the data into the slot first and moves its counter afterwards, and `release` and `acquire` make sure that the reader sees them in that order. When I removed those two words, 25 million messages still arrived correctly on my Intel PC, but the race detector reported the bug at once, and the ARM instructions show that the protection is gone. So a passing test does not prove that parallel code is right. With the two counters 64 bytes apart, the ring was three times faster at full speed, most likely because the two processor cores no longer fight over the same cache line.

## Interview questions

1. **Why are acquire and release enough here?** Each counter has only one writer, so the only thing to order is "data before counter". `release` and `acquire` on that counter do exactly that. Sequential consistency would add an order between different counters that nobody needs.
2. **What goes wrong with relaxed?** The reader may see the new count before the data and read an old or half-written message. On Intel it may never show, on ARM it can.
3. **What is false sharing?** Two cores change different variables in the same cache line, and the line travels between them each time. Putting them 64 bytes apart stops that.
4. **Why not a lock?** With a lock, a process that is stopped or dies while holding it blocks the other one. Here neither side ever holds anything. A lock is the better choice when there are several writers or readers, or when speed does not matter.
5. **What does this ring not do?** It does not wake a sleeping reader (both sides ask again and again), it does not check who writes, and only one writer and one reader are allowed.

## Next steps

- Run the tests and the benchmark on a real ARM board.
- Let the reader sleep and be woken up (futex) instead of asking all the time.
- Keep a copy of the other side's counter, so that it is loaded less often.
