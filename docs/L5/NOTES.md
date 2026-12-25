# L5 notes: a ring buffer between two processes

Everything in this lab runs on the development PC (`ipc/`), not on the device.

## Step 6: Bazel and a first test
Bazelisk 1.31.0 is a small program that downloads the Bazel version named in `ipc/.bazelversion` (8.9.0). Its checksum was compared with the published one before it ran, and it checks Bazel's signature itself. Evidence: `logs/01-bazelisk-checksum.log`, `logs/02a-first-test.log`
`MODULE.bazel` names googletest and the C++ rules with exact versions, and `MODULE.bazel.lock` records what they resolve to.
The first test checks three facts that the ring buffer relies on: an atomic `size_t` needs no lock, it is as large as a plain `size_t`, and a cache line has 64 bytes. Evidence: `logs/02a-first-test.log`
What Bazel does again, from `logs/02b-what-bazel-repeats.log`:

| Change | Compiled again | Test run again |
|---|---|---|
| none | no | no, "(cached) PASSED" |
| only the file's date | no | no |
| only a comment | yes | no: the compiled program is the same |
| a wrong expectation | yes | yes, and it fails |

Bazel compares contents, not dates. BitBake works in a similar way for whole recipes, with signatures and sstate; Bazel does it for every single command. Each command runs in a sandbox that shows it only the files it has declared.

## Step 7: the ring buffer, between two programs
`spsc_ring.h` has two counters that only count up: `written_` (changed only by the writer) and `read_` (changed only by the reader). The difference is the number of messages waiting. `count & (N - 1)` gives the slot, which is why N must be a power of two.
The order is the point of it: first the data, then the counter with `release`. The reader loads the counter with `acquire`, so if it sees the new count, it also sees the data. The same pair protects the way back: the writer uses a slot again only after the reader has released it.
`shared_object.h` puts the ring into POSIX shared memory. A "ready" flag tells the second process that the first one has finished setting it up.
Six tests, one of them with a second process and a million messages, each with a number and a checksum. Evidence: `logs/03-ring-tests.log`, and 100 repeats in `logs/05b-hundred-runs.log`
Two separate programs: 5000000 messages, 0 out of order, 0 incomplete. If one side is killed, the other one gives up after 3 seconds. Evidence: `logs/04-two-programs.log`
This does not prove that the memory order is right: a test on this PC could pass by luck. Step 8 looks at that.

## Step 8: broken on purpose, and the race detector
Bazel makes two broken rings from the real header: "relaxed" (no `release` or `acquire`) and "counter first" (the counter goes up before the data is written). Evidence: `logs/06-what-is-broken.log`

| Ring | Normal run, 5 times 5000000 messages | ThreadSanitizer |
|---|---|---|
| right | no errors | no report |
| relaxed | **no errors** | data race |
| counter first | 106 to 228 wrong and 31 to 54 incomplete messages in each run | data race |

Evidence: `logs/07-broken-rings-normal.log`, `logs/08-broken-rings-tsan.log`
Why the relaxed ring gets away with it here: an Intel processor keeps the order of stores among themselves, and of loads among themselves. So `release` and `acquire` need no special instruction, and both versions compile to the same instructions. ARM allows itself more reordering, so there the right version uses `ldar` and `stlr`, and the relaxed one plain `ldr` and `str`. Evidence: `logs/09-instructions-intel-and-arm.log`
On Intel the words still matter to the compiler, which may otherwise swap the steps itself.
**Not verified:** the relaxed ring failing on a real ARM chip. We have none here, and QEMU runs ARM code on this Intel processor, so it is no proof either way.
ThreadSanitizer only sees one process, so its test uses two threads (`two_threads_test`). All tests pass with it. Evidence: `logs/10-tests-with-race-detector.log`

## Step 9: speed, with and without `alignas(64)`
`benchmark.cc` runs two processes on two CPUs: 1 million messages, one per microsecond, for the delay, then 20 million as fast as possible. The two versions alternate, 11 rounds. Median, and in brackets the lowest and highest round. Evidence: `logs/11-benchmark.log`

| Counters | Delay p50 | Delay p99 | Delay p99.9 | Time per message at full speed |
|---|---|---|---|---|
| `alignas(64)` | 161 ns (155-161) | 70 us (23-112) | 4.7 ms (1.0-9.8) | 8.8 ns (7.8-11.0) |
| next to each other | 180 ns (174-183) | 71 us (20-231) | 6.9 ms (3.2-9.6) | 26.7 ns (17.7-30.1) |

At full speed the ring with `alignas(64)` is about 3 times faster, and the median delay is about 10 % lower. In both columns the ranges do not overlap.
The explanation is false sharing: the processor moves memory between cores in lines of 64 bytes. With both counters in one line, each write by one side takes the line away from the other side. We did not measure this with hardware counters. In the version without `alignas`, the first messages also share that line.
**p99 and p99.9 say nothing about the ring here.** A program that only reads the clock is stopped for 4 to 5 % of the time on this PC (WSL2, a virtual machine on Windows), up to 12 ms at once. For the slowest cases one needs a quiet machine with reserved CPUs.
Two threads that Linux shows on the same core gave nearly the same numbers as two cores. WSL's picture of the cores may not match the real ones, so we draw no conclusion from that.

## Step 10: the README's commands
All commands were run as written and give the results the README describes. The benchmark, this time with 3 rounds, gave 8.3 ns against 26.8 ns per message. Evidence: `logs/13-readme-commands.log`
