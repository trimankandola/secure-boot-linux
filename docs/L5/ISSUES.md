# L5 problems and fixes

## 1. ThreadSanitizer does not start on this PC
- **What happened:** found while planning. A program built with `-fsanitize=thread` stops at once with "unexpected memory mapping".
- **Cause:** most likely the compiler's older ThreadSanitizer (g++ 11.4) does not expect the memory addresses that this newer kernel hands out at random.
- **Fix:** start the program with `setarch -R`, which turns off random addresses for that one program. `--config=tsan` in `ipc/.bazelrc` does that for all tests.
- **Evidence:** `logs/08-broken-rings-tsan.log` (first lines: without it), `logs/10-tests-with-race-detector.log`

## 2. The test failed 86 out of 100 times when it ran in parallel
- **What happened:** the test passed alone. Repeated 100 times, three at a time, the tests with shared memory failed with "File exists".
- **Cause:** the name of the shared memory was made from the process number. In Bazel's sandbox every test sees itself as the same number (12), but `/dev/shm` is shared, so all runs used one name.
- **Fix:** random names. Then 100 out of 100 passed.
- **Evidence:** `logs/05a-same-name-in-every-run.log`, `logs/05b-hundred-runs.log`

## 3. OPEN: a killed consumer leaves its memory behind
- **What happened:** after `kill -9` on the consumer, `/dev/shm/demo` still exists, and the next consumer stops with "File exists".
- **Cause:** the consumer created the memory and removes the name when it ends. A killed process cannot clean up.
- **Fix:** none on purpose. Removing an existing name without asking could break another consumer that is still running. It has to be removed by hand, or by a service manager before a start.
- **Evidence:** `logs/04-two-programs.log`, parts 3 and 4

## 4. Bazel refused `includes = ["."]`
- **What happened:** the program with the broken rings did not build: "resolves to the workspace root".
- **Cause:** that line would let the program include any file in the project without declaring it.
- **Fix:** removed. Generated headers are found without it.
- **Evidence:** no log saved, the message is quoted above.

## 5. The first benchmark hid waiting time
- **What happened:** noticed while reading the code after the first run. If the ring was full, the writer took a new send time at every try.
- **Cause:** `try_push(now_ns())` inside the waiting loop. The time spent waiting for a free slot was never counted.
- **Fix:** the send time is taken once, before the loop.
- **Evidence:** `ipc/benchmark.cc`. The first run was not saved.

## 6. The slowest messages take milliseconds
- **What happened:** p50 is 161 ns, but p99.9 is about 5 ms.
- **Cause:** the PC, not the ring. A program that only reads the clock is stopped for 4 to 5 % of the time.
- **Fix:** none here. The benchmark prints these pauses first, and we compare only the median and the full speed.
- **Evidence:** `logs/11-benchmark.log`
