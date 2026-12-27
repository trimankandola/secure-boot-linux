# L6: a button press wakes up a program, through a driver whose device is in the signed device tree

## What it does

A Linux platform driver finds its device in the device tree, handles a real interrupt, and lets programs wait for it on `/dev/triman-demo`. The interrupt is QEMU's power button, a pulse on a GPIO line. The device tree is now part of the signed boot file, together with the kernel and the initramfs.

## How it works

```mermaid
flowchart LR
  DT["Device tree<br/>compatible = triman,demo<br/>(signed in the FIT)"] -->|"same name"| DRV["Driver triman-demo<br/>loaded by udev"]
  BTN["QEMU power button"] --> GPIO["GPIO chip<br/>line 3"] --> HARD["Hard handler<br/>counts, takes the time"]
  HARD --> THR["Thread<br/>irq/40-demo"] -->|"wait queue"| PROG["Programs sleeping in<br/>read() or poll()"]
  DRV --- HARD
```

1. **The device tree** says that a device `triman,demo` exists and which interrupt it has. The driver knows neither before.
2. **Loading:** the kernel announces the device by name, udev finds the name in `modules.alias`, loads the module, and the kernel calls `probe`.
3. **The interrupt is split in two.** The hard handler runs at once, with interrupts off on that CPU, and only counts and takes the time. The thread wakes up the programs and may take its time.
4. **`read()`** sleeps until the next interrupt. Every open file remembers what it has already reported, so several programs all get every interrupt.
5. **`poll()`** waits with a time limit, **`ioctl`** reads the count or resets it.
6. **Leaving:** `rmmod` is refused while a program has the file open. If the device itself goes away, waiting programs get an error, and the driver's memory stays until the last one has let go.

| Part | File |
|---|---|
| Driver, header for programs | [triman-demo.c](../../meta-triman/recipes-kernel/triman-demo/files/triman-demo.c), [triman-demo.h](../../meta-triman/recipes-kernel/triman-demo/files/triman-demo.h) |
| Program and tests | [demo-wait.cpp](../../meta-triman/recipes-apps/demo-wait/files/demo-wait.cpp), [demo-wait-test.cpp](../../meta-triman/recipes-apps/demo-wait/files/demo-wait-test.cpp) |
| Signed device tree | [qemu-virt-demo.dts](../../meta-triman/recipes-kernel/signed-fit/files/qemu-virt-demo.dts), [fit.its](../../meta-triman/recipes-kernel/signed-fit/files/fit.its) |
| Check of the device tree against QEMU's | [compare_dtb.py](compare_dtb.py) |

## How to run

The build settings are in [docs/AB](../AB/README.md#how-to-run). After the build, let a program wait, press the button, and run the tests:

```bash
cd ~/secure-boot-linux
scripts/qemu-run.py --log button.log \
  --cmd 'sleep 10; demo-wait wait > /tmp/w & sleep 2' \
  --cmd monitor:system_powerdown \
  --cmd 'sleep 1; cat /tmp/w; grep demo /proc/interrupts' \
  --cmd 'ptest-runner demo-wait'
```

`monitor:system_powerdown` presses the power button. With this driver it does not switch the device off.

## Evidence

| Test | Expected | Actual | Log |
|---|---|---|---|
| Changed device tree, before | Linux believes it | "Machine model: changed-by-an-attacker" | [01a](logs/01a-unsigned-device-tree.log) |
| The same, with the signed tree | no effect | "Machine model: linux,dummy-virt" | [04](logs/04-attacker-tree-ignored.log) |
| One byte changed in the signed tree, then the hash corrected too | refused both times | "Bad hash value", "Failed to verify required signature" | [05a](logs/05a-byte-changed.log), [05b](logs/05b-byte-changed-hash-corrected.log) |
| Driver at boot | loads by itself, finds its device | as expected | [07](logs/07-driver-finds-device.log) |
| Three button presses | the count rises by one each time | 1, 2, 3 | [09](logs/09-interrupt.log) |
| Two programs wait | both sleep, both wake up each time | as expected | [11](logs/11-program-waits.log) |
| Bad input, 7 tests | an error code each time | all pass | [13a](logs/13a-bad-input.log) |
| `rmmod` while a program waits | refused | "Module triman_demo is in use" | [13a](logs/13a-bad-input.log) |
| Device removed while programs wait, then 50 rounds of it | programs get an error, no kernel error | as expected | [13b](logs/13b-device-removed-while-waiting.log) |
| The same with a [simple driver](simple-driver.diff) | a bug | nothing visible in the first run, a kernel crash in the second | [13c](logs/13c-simple-driver.log), [13e](logs/13e-simple-driver-crash.log) |
| Device tree entry without an interrupt | an error message, clean unload | as expected | [13d](logs/13d-entry-without-interrupt.log) |
| A/B update, then a button press in slot B | update confirmed, driver works | as expected | [14](logs/14-ab-update.log) |
| The commands above | work as written | as expected | [15](logs/15-readme-commands.log) |

**Not verified:** two devices of this kind at once, and very fast interrupts, one after the other.

## What broke and why

The most useful ones; all of them are in [ISSUES.md](ISSUES.md).

| Symptom | Root cause | Fix | Log |
|---|---|---|---|
| The image could not find the driver's package, after a 35-minute build | the package's name is made during its build, and the kernel recipe claims all such names | `RPROVIDES` in the driver's recipe | [06a](logs/06a-driver-not-found.log) |
| Packaging stopped with code 134 | `make clean` deletes every `.ko` file below the source folder, and BitBake's copies were there too | the source has a folder of its own | [08b](logs/08b-build-clean-deleted-too-much.log) |
| An interrupt could have been lost (found by reading, not by a test) | the thread did the counting, and two quick interrupts start it only once | the hard handler counts | [NOTES](NOTES.md) |
| The "simple" driver behaved perfectly | the test had used the real one by accident | check which driver it is before the test | [ISSUES](ISSUES.md), 9 |
| **Open:** a boot file from before this lab should not start with the new U-Boot | it has no device tree inside, and `ab-update` does not replace U-Boot | both slots are written new; a product needs an update for U-Boot | [ISSUES](ISSUES.md), 3 |

## What I learned

The device tree is the list that tells Linux which hardware exists, and Linux believes it completely, so it has to be signed together with the kernel. A driver and its device find each other by a shared name, and Linux then loads the driver by itself. A button press causes an interrupt: a very short first part of the driver counts it, a thread does the rest and wakes up the programs, which use no CPU time while they wait. When the device goes away, the driver has to tell the waiting programs and may only give back its memory when the last one is done. A simpler version without that looked fine once and crashed the kernel the next time, so "no crash" is not a proof.

## Interview questions

1. **How does a driver find its device?** Both have the same `compatible` string. The build writes the driver's table into `modules.alias`, so udev can load the module when the kernel announces such a device, and the kernel then calls `probe`.
2. **Why is an interrupt handler split in two?** The first part blocks that CPU and must not sleep, so it only does what cannot wait. The rest runs in a thread that can sleep and be interrupted.
3. **What is a wait queue?** A list of sleeping programs that the driver can wake up. The program uses no CPU time while it waits, unlike a program that asks again and again.
4. **How can a driver crash the kernel after its device is gone?** A program may still have the file open. If the memory was given back with the device (`devm_kzalloc`), the next access hits memory that may belong to somebody else. Here a counter (`kref`) keeps it until the last user is done.
5. **Why sign the device tree if the kernel is signed?** The kernel trusts it completely: which memory exists, which devices, which addresses. Whoever can change it can mislead a correctly signed kernel.
6. **Why is `copy_to_user` needed?** The address comes from the program. It may be wrong or point into the kernel. The function checks it and returns an error instead of writing there.

## Next steps

- Sign kernel modules too (`CONFIG_MODULE_SIG_FORCE`): dm-verity protects the file on the disk, but root can load another one.
- Lock U-Boot's prompt: today the device tree can be changed there after the signature check.
- Turn on the kernel's address randomisation, with a seed that U-Boot makes at every boot.
- Try the driver on a real board, with a real button.
