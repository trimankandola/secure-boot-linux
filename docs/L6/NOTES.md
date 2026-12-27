# L6 notes: a Linux driver, and its device in the signed device tree

## Step 1: the device tree goes into the signed boot file
**Before:** Linux got its device tree from QEMU through U-Boot, without a check. With a tree in which only the model name was changed, U-Boot reported a good signature for kernel and initramfs, and Linux printed "Machine model: changed-by-an-attacker". Evidence: `logs/01a-unsigned-device-tree.log`
**Change:** `qemu-virt-demo.dts` is compiled and put into the FIT as `fdt-1`, and the signature now covers "kernel", "ramdisk" and "fdt". U-Boot takes all three from the FIT. Evidence: `logs/02-build-signed-device-tree.log`
The file comes from the tree of a running device. `compare_dtb.py` checks it: 105 properties in both, none different. Left out on purpose: devices of the secure world, 32 empty virtio-mmio slots, the power button, U-Boot's public key, and what U-Boot adds itself. New: the node `demo` for our driver, and the GPIO chip as an interrupt controller. Evidence: `logs/01b-compare-with-qemu-tree.log`
**After:** the same changed tree has no effect on Linux. OP-TEE, 4 CPUs and 1 GB are still there, and `boot-ok` reports a healthy slot. Evidence: `logs/03-boot-signed-device-tree.log`, `logs/04-attacker-tree-ignored.log`
The software TPM works too, but `/dev/tpm0` appears late, about 14 seconds after `tee-supplicant` starts on this slow day. In log 03 it was not there yet. Evidence: `logs/03c-software-tpm.log`
One changed byte in the signed tree: "Bad hash value" for `fdt-1`. With the hash corrected too: "Failed to verify required signature". Evidence: `logs/05a-byte-changed.log`, `logs/05b-byte-changed-hash-corrected.log`
**Still not signed:** U-Boot's own device tree, which holds the public key. Checking U-Boot and its key is TF-A's job, and that is still off.
**A small cost:** QEMU's tree has a fresh random seed at every boot, and a signed file cannot. The kernel's random generator is now ready after about 2 seconds instead of at once.
`/sys/bus/platform/devices/demo` exists now, and waits for a driver.

## Step 2: a tiny driver that finds its device
New recipe `triman-demo`, a kernel module outside the kernel source. Its `probe` function only prints a line. The kernel has the driver for the GPIO chip now (`gpio-pl061.cfg`). Evidence: `logs/06b-build-driver.log`
Nobody asks for the module by name. The device tree has `compatible = "triman,demo"`, the kernel announces it as `of:NdemoT(null)Ctriman,demo`, udev finds the matching line in `modules.alias`, which the build made from the driver's table, and loads the module. Then the kernel calls `probe`.
On the device: "found my device" during the boot, "removed" after `rmmod`, and "found my device" again after `modprobe`. Evidence: `logs/07-driver-finds-device.log`
"taints kernel" in the log means that the module does not come from the kernel's own source. It is a note for people who read bug reports, not an error.

## Step 3: the interrupt
The path of one press: QEMU's `system_powerdown` pulses line 3 of the GPIO chip (PL061), the chip raises its own interrupt at the GIC, the kernel's PL061 driver passes it on, and our driver gets number 40. Which line and which edge is in the device tree, not in the driver.
The driver splits the work (`devm_request_threaded_irq`). The hard handler runs at once, with interrupts off on that CPU, and only takes the time. The rest runs in a kernel thread, `irq/40-demo`, which may sleep and take locks. It started 0.4 to 1.3 ms after the interrupt in this run (QEMU on a slow PC; not a value for real hardware).
Three presses: `/proc/interrupts` counts 1, 2, 3, with one event each. After `rmmod` the interrupt is free. Evidence: `logs/09-interrupt.log`
A press while the driver was unloaded was not lost: the GPIO chip remembers an edge, and the driver got it right after `modprobe`. So the first event after loading can be an old one.
The test harness can press the button: `--cmd monitor:system_powerdown`.
Because the memory and the interrupt were requested with `devm_` functions, the driver has no clean-up code of its own.

## Step 4: `/dev/triman-demo`, and a program that sleeps until the interrupt
The driver creates a device file. `read()` waits for the next interrupt and returns a small structure (time, count, missed). `poll()` waits with a time limit. `ioctl` reads the count or sets it to 0. The program `demo-wait` uses all of it, and shares one header with the driver, `triman-demo.h`. Evidence: `logs/10-build-device-file.log`
While it waits, the program is in state S (sleeping) in `triman_demo_read`, with a single context switch in 3 seconds: it does not ask again and again. A press wakes it through the wait queue, here 1 to 7 ms after the interrupt (QEMU on a slow PC).
Two programs at once both get every interrupt, because each open file remembers what it has already reported. Evidence for all of this: `logs/11-program-waits.log`
Counting moved from the thread to the hard handler. If a second interrupt comes before the thread has run, the thread runs only once, and step 3's version would have missed one.
A program that opens the file gets only interrupts from then on, so the old event from step 3 does not reach it.
The driver's memory is counted (`kref`): it stays until the driver and every open file have let go of it.

## Step 5: break it on purpose
**Bad input:** six googletest cases, run with `ptest-runner demo-wait`: forbidden addresses (EFAULT), a buffer that is too small (EINVAL), unknown commands (ENOTTY), a reset without write access (EPERM), writing and seeking. A seventh case needs a button press: a real event is not written to a kernel address. All pass. Evidence: `logs/12-build-tests.log`, `logs/13a-bad-input.log`
**`rmmod` while a program waits:** refused, "Module triman_demo is in use". After Ctrl-C (SIGINT) to the program it works. Evidence: `logs/13a-bad-input.log`
**The device disappears while two programs wait** (`unbind`, like pulling out a USB device): the one in `read()` gets "No such device", the one in `poll()` hears that the device is gone, and the file disappears. 50 rounds of this, each with a waiting program and with the kernel's check for freed memory (`slub_debug=FZPU`): no kernel error, and the interrupt still works afterwards. Evidence: `logs/13b-device-removed-while-waiting.log`
**The same with a simple driver** (`simple-driver.diff`: memory that belongs only to the device, and no word to waiting programs):
- First run: the program slept on, and stopping it looked harmless. Evidence: `logs/13c-simple-driver.log`
- Second run, with a new device created in between: the kernel crashed inside `triman_demo_read` (Oops), because it used memory that had been given back. The check also found that this memory had been used by the graphics driver in the meantime, and that somebody had written into it. Evidence: `logs/13e-simple-driver-crash.log`

So the same bug may show nothing, or break a part of the kernel that has nothing to do with it.
**A device tree entry without an interrupt:** "IRQ index 0 not found", no device file, no driver attached, and a clean unload. The entry was changed at U-Boot's prompt after the signature check, which is only possible because that prompt is still open. Evidence: `logs/13d-entry-without-interrupt.log`

## Step 6: update and README
An A/B update still works with the device tree in the boot file: slot B starts, is confirmed, and the driver reports a button press there. Both versions in this test were built after the change. Evidence: `logs/14-ab-update.log`
The README's commands work as written. Evidence: `logs/15-readme-commands.log`
