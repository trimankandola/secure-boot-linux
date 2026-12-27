# L6 problems and fixes

## 1. The plan said that a random number in the device tree protects the kernel
- **What happened:** the first look at the device tree found `kaslr-seed`, and the plan said that it helps to protect the kernel.
- **Cause:** not checked first. This kernel is built without `CONFIG_RANDOMIZE_BASE`, so nothing uses that number. The seed that is used is `rng-seed`: the kernel removes it after reading, so it is not visible on a running device.
- **Fix:** both are left out of the signed file. Turning on address randomisation, with a seed that U-Boot makes at every boot, would be a separate improvement.
- **Evidence:** the kernel's `.config`; `logs/01a-unsigned-device-tree.log` ("crng init done" at 0.00 s) and `logs/03-boot-signed-device-tree.log` (at 2.18 s)

## 2. Boots took twice as long
- **What happened:** the first boot with the signed device tree took 106 seconds instead of about 45.
- **Cause:** the PC, not the device tree. On the same day the old image was slow too: `boot-ok` after 48 s, against 50 s with the new one. The day before it was 22 s.
- **Fix:** none needed. The two were compared one at a time.
- **Evidence:** `logs/01a-unsigned-device-tree.log` (old image), `logs/03b-boot-alone.log` (new image)

## 3. OPEN: U-Boot and the boot files now belong together
- **What happened:** noticed while changing the boot script. The new U-Boot takes the device tree from the boot file. A slot that still has a boot file from before this lab has none, so it should not boot with it. Not tested.
- **Cause:** `ab-update` replaces the slots, but not U-Boot, which is in the flash.
- **Fix:** for the lab, both slots are written new. A product needs an update for U-Boot too, and first boot files that both versions accept.
- **Evidence:** `meta-triman/recipes-bsp/u-boot/files/ab-boot.env`

## 4. The image could not find the driver's package
- **What happened:** after 35 minutes the build stopped: "No match for argument: kernel-module-triman-demo". The driver had not been built at all.
- **Cause:** the name of a module's package is made during its build. Until then BitBake has to guess, and the kernel recipe claims every name that starts with `kernel-module-`.
- **Fix:** `RPROVIDES` in the driver's recipe. A dry look at the plan (`bitbake -g`) shows in under two minutes whether a recipe is part of a build, and is worth it before a long one.
- **Evidence:** `logs/06a-driver-not-found.log`, `logs/06b-build-driver.log`

## 5. The kernel build took 33 minutes instead of 10
- **What happened:** the estimate was 10 to 20 minutes.
- **Cause:** it came from an earlier kernel build on a faster day. This time all of the kernel was compiled again, and the PC was about half as fast.
- **Evidence:** `logs/06a-driver-not-found.log` (whole build: 35 min 10 s)

## 6. The second build of the driver failed, twice
- **What happened:** first "No rule to make target 'clean'". With such a rule, packaging the driver stopped with code 134.
- **Cause:** BitBake calls `make clean` before it builds a changed version, and the Makefile had no such rule. The new rule then deleted too much: the kernel's `clean` removes every `.ko` file below the source folder (`Makefile`, line 1942). The recipe had `S = "${WORKDIR}"`, so BitBake's own copies of the driver were below it. Its record of these files (pseudo) no longer matched, and it stopped.
- **Fix:** the source has a folder of its own, `S = "${WORKDIR}/src"`.
- **Evidence:** `logs/08a-build-no-clean-rule.log`, `logs/08b-build-clean-deleted-too-much.log`, `logs/08c-build-interrupt.log`

## 7. The driver could have missed an interrupt
- **What happened:** noticed while planning step 4. Not seen in a test.
- **Cause:** the thread did the counting. Linux only marks the thread as "to be run", so two interrupts before it runs start it once, not twice.
- **Fix:** the hard handler counts. `read()` also reports how many interrupts came since the last one it told the program about.
- **Evidence:** `triman-demo.c`; the older version was only used in `logs/09-interrupt.log`.

## 8. A test stopped because the PC went to sleep
- **What happened:** the first run of the device file test ended with a timeout while waiting for the login, and 42 minutes had passed.
- **Cause:** most likely the PC slept: the harness said "180 seconds", but its own clock had counted 61. The driver had already reported that it was ready.
- **Fix:** run again. That log replaced the interrupted one.
- **Evidence:** `logs/11-program-waits.log` (second run)

## 9. The first test of the simple driver used the real one
- **What happened:** the "simple" driver behaved perfectly, although the code for that had been removed from it.
- **Cause:** BitBake did not build the changed version (959 of 960 steps were up to date), and the old file was copied. Why it did not notice the other source folder was not found out. The check before the test was useless: it searched for a word that is in both versions.
- **Fix:** the simple driver is built directly with the kernel's build system, and the test first makes sure that a function of the real driver is missing from it. The wrong log was deleted.
- **Evidence:** `simple-driver.diff`, `logs/13c-simple-driver.log`

## 10. A count of "errors" that were none
- **What happened:** two logs end with 2 and one with 4 "errors".
- **Cause:** the search for "BUG" ignored upper and lower case, so it also found "Debug File System" and `slub_debug`.
- **Fix:** the logs were searched again for "Oops", "BUG:", "WARNING:" and "Unable to handle". The real driver's logs have none.
- **Evidence:** `logs/13a-bad-input.log`, `logs/13b-device-removed-while-waiting.log`, `logs/13d-entry-without-interrupt.log`
