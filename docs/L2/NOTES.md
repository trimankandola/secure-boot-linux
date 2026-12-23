# L2 notes

## Day 0, step 8: gtest for pmu-hello, run through ptest
No earlier tests were found locally, so they are new. The counter code moved from `main()` into `pmu_counter.hpp`; `pmu-hello-test` has 5 gtests: 3 check the fallback logic with a fake opener, 2 use real counters. `inherit ptest` packages them as `pmu-hello-ptest`.
Build: 90 seconds, no errors. Evidence: `logs/01-build.log`

| Run | Hardware instruction test | Log |
|---|---|---|
| default | SKIP, other 4 pass | `logs/02-ptest-default.log` |
| `PMU_REQUIRE_HW=1` | **FAIL**, `ptest-runner` returns 1 | `logs/03-ptest-hw-required.log` |
| `PMU_REQUIRE_HW=1`, QEMU `-icount shift=1` | PASS, all 5 pass | `logs/04-ptest-hw-required-icount.log` |

Why the counter was missing: the kernel's PMU driver is fine ("7 counters available"). QEMU offers the instructions event (0x008) only when it counts instructions precisely, which needs `-icount` (`instructions_supported` in `target/arm/helper.c`). With it, `pmu-hello` reports 60297998 instructions for 10 million loop iterations.
Limit: this is QEMU's emulated PMU. Nothing here was measured on real hardware.

Build config: `CORE_IMAGE_EXTRA_INSTALL += "pmu-hello-ptest"` was added to `local.conf`. `docs/L2/local.conf` is the October version, without that line.
