# L2: a Yocto layer with a C++ program that is tested on the device

## What it does

The layer `meta-triman` adds a small C++ program to a Yocto image for ARM64. `pmu-hello` counts CPU instructions with the kernel's `perf_event_open`, and falls back to a software counter if the hardware one is missing. Its googletest cases run on the device with `ptest-runner`.

## How it works

1. A **recipe** says how to build and install the program. `inherit ptest` puts its tests into a package of their own.
2. A **bbappend** for the kernel turns on the performance counters with a small file, `pmu.cfg`, without copying the kernel recipe.
3. The logic that chooses a counter gets the function that opens it from outside, so that the tests can pretend that no counter exists.

| Part | File |
|---|---|
| Program, counter, tests | [pmu-hello.cpp](../../meta-triman/recipes-apps/pmu-hello/files/pmu-hello.cpp), [pmu_counter.hpp](../../meta-triman/recipes-apps/pmu-hello/files/pmu_counter.hpp), [pmu-hello-test.cpp](../../meta-triman/recipes-apps/pmu-hello/files/pmu-hello-test.cpp) |
| Recipe, kernel options | [pmu-hello_1.0.bb](../../meta-triman/recipes-apps/pmu-hello/pmu-hello_1.0.bb), [pmu.cfg](../../meta-triman/recipes-kernel/linux/files/pmu.cfg) |

## How to run

Set up the build as in [docs/BUILD.md](../BUILD.md). After the build:

```bash
cd ~/secure-boot-linux
scripts/qemu-run.py --log ptest.log --cmd 'ptest-runner pmu-hello' --cmd pmu-hello
```

## Evidence

| Test | Result | Log |
|---|---|---|
| Default | 4 pass, the hardware counter test is skipped | [02](logs/02-ptest-default.log) |
| Hardware counter required (`PMU_REQUIRE_HW=1`) | **fails**, as it should: QEMU does not offer it by default | [03](logs/03-ptest-hw-required.log) |
| The same with QEMU's `-icount` | all 5 pass | [04](logs/04-ptest-hw-required-icount.log) |
| The commands above | 4 pass, 1 skipped, and a software counter | [05](logs/05-readme-commands.log) |

**Not verified:** real hardware. The numbers come from QEMU's simulated counter.

## What I learned

A skipped test is not a passed test. Without `PMU_REQUIRE_HW=1`, the missing hardware counter would have looked like success. The reason was not the kernel but QEMU, which counts instructions only in a special mode. More in [NOTES.md](NOTES.md).
