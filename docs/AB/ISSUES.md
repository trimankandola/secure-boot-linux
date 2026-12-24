# A/B update: issues and fixes

Every problem met in this lab: what happened, why, how it was fixed, and the log that shows it. New ones are added as they come up. Earlier labs: [L3](../L3/README.md#what-broke-and-why), [day 0](../day0/NOTES.md).

| # | Issue | Status |
|---|---|---|
| 1 | A BitBake dry run deleted the deployed images | Fixed: restored from cache |
| 2 | U-Boot saw only half of the flash | Fixed: config |
| 3 | `saveenv` failed after 4 KB | Fixed: U-Boot patch |
| 4 | Unbuffered writes made one save take about 2.5 minutes | Rejected; replaced by the patch in 3 |
| 5 | Saved settings are lost when QEMU exits | Fixed: use a flash file |
| 6 | Parsing alone removed the output of two recipes | Accepted: not needed with systemd |
| 7 | The config check looked at EDK2 instead of U-Boot | Fixed: check `u-boot` by name |
| 8 | The full build failed in two recipes because the WSL clock jumps | Fixed: Ubuntu's time sync stopped, two recipes rebuilt |
| 9 | New messages on the first boot look like errors | Harmless, explained |

## 1. A BitBake dry run deleted the deployed images
- **What happened:** `bitbake -n` with systemd switched on was used to estimate the build. Afterwards the harness failed with "no such image", because `tmp/deploy/images` was empty.
- **Cause:** a dry run builds nothing, but it still cleans up outputs that do not match the config it is given (`sstate_eventhandler_stalesstate` in `sstate.bbclass`).
- **Fix:** `bitbake core-image-minimal` with the unchanged config. 969 of 972 items came from the cache, in 2 minutes, and the kernel's checksum was the same as before.
- **Rule since then:** no dry run with a changed config without asking first.
- **Evidence:** [00](logs/00-bitbake-cleanup.log)

## 2. U-Boot saw only half of the flash
- **What happened:** `flinfo` showed 32 MB, 16 bits wide. QEMU's bank is 64 MB, 32 bits wide.
- **Cause:** U-Boot starts probing at the 8-bit default and accepts the first width that answers, which was 16.
- **Fix:** `CONFIG_SYS_FLASH_CFI_WIDTH_32BIT=y` in `flash.cfg`. On its own this did not fix `saveenv` (see 3).
- **Evidence:** [before](logs/03-flinfo-before.log), [after](logs/06a-file-save-reset.log)

## 3. `saveenv` failed after 4 KB
- **What happened:** "Flash buffer write timeout", then "bad CRC, using default environment" on the next start. A boot counter would have been lost on every reset.
- **Cause:** U-Boot writes in 4 KB chunks but sends each chunk's word count to the start of the sector. QEMU takes that address as the block being written and aborts the second chunk.
- **Fix:** a patch to `flash_write_cfibuffer()` that uses the chunk's own address, as Linux does.
- **Evidence:** [failure](logs/02a-file-save-reset.log), [QEMU trace](logs/07-qemu-flash-trace.log), [fixed](logs/13a-file-save-reset.log). Normal, signed and tampered boots rechecked: [14a](logs/14a-regress-normal-boot.log), [14b](logs/14b-regress-signed-fit.log), [14c](logs/14c-regress-tampered-fit.log)

## 4. Unbuffered writes were too slow
- **What happened:** the first fix tried for 3 was to turn buffered writes off. `saveenv` hit the 60-second test limit.
- **Cause:** U-Boot then writes 4 bytes at a time. 105776 of 262144 bytes were written in 60 seconds, so a full save would take about 2.5 minutes (calculated, not measured to the end).
- **Fix:** buffered writes back on, with the patch from 3.
- **Evidence:** [10a](logs/10a-file-save-reset.log)

## 5. Saved settings are lost when QEMU exits
- **What happened:** a saved setting survived a reset but not a power-off.
- **Cause:** without a file, QEMU keeps the flash only in its own memory.
- **Fix:** the harness option `--flash FILE`. Every A/B test must use it.
- **Evidence:** lost [12b](logs/12b-no-file-after-poweroff.log), kept [13b](logs/13b-file-after-poweroff.log)

## 6. Parsing alone removed the output of two recipes
- **What happened:** after switching to systemd, `bitbake -e` was used because it only parses. The deployed images were untouched, but 14 stamp files of `eudev` and `sysvinit` were gone.
- **Cause:** when parsing ends, BitBake sends a `ReachableStamps` event (`cooker.py`), and `sstate.bbclass` removes the output of recipes the new config no longer allows.
- **Fix:** none needed. systemd replaces both recipes.
- **Rule since then:** any BitBake command after a config change can clean up old output, even one that only parses.
- **Evidence:** [00](logs/00-bitbake-cleanup.log)

## 7. The config check looked at the wrong bootloader
- **What happened:** `bitbake -e virtual/bootloader` showed EDK2's sources, not U-Boot's.
- **Cause:** more than one recipe provides `virtual/bootloader`, and BitBake picked EDK2 for that name.
- **Fix:** ask for `u-boot` by name. All three files from `meta-triman` are in its `SRC_URI`.
- **Evidence:** [15](logs/15-config-check.log)

## 8. The full build failed in two recipes because the WSL clock jumps
- **What happened:** `python3-pygobject` stopped with "Clock skew detected", and `libidn2` failed in `do_install` when it recompiled a file that was already built. Everything else kept building (`bitbake -k`).
- **Cause:** the WSL clock runs about 5% fast, and Ubuntu's `systemd-timesyncd` moves it back by about 1.8 seconds every 32 seconds. Build tools compare file times to decide what is out of date, so a jump back can make a finished file look old. For `pygobject` the error says so. For `libidn2` this is the likely cause: its log ends in the same second as a clock jump.
- **Why:** two programs were steering the same clock. With `systemd-timesyncd` stopped, the jumps ended and `tick` settled at 10000 within 30 seconds. The other one was not identified; it is probably on the WSL side.
- **Fix:** `sudo systemctl stop systemd-timesyncd`, which lasts until WSL restarts. Then `bitbake -c clean libidn2 python3-pygobject` and the same build again: 9 minutes, all 5407 tasks succeeded.
- **Watch out:** time sync starts again with WSL. Check the clock before the next big build.
- **Evidence:** [16](logs/16-build1-clock-errors.log), [first build](logs/17-build1-summary.log), [second build](logs/18-build2-summary.log)

## 9. New messages on the first boot look like errors
- **"bad CRC, using default environment":** the flash file was blank, so there was no saved environment to load.
- **"some problems detected reading environment; recovered successfully":** new with two copies. Blank flash reads as 0xff, which U-Boot takes for a half-finished save, so it repairs one flag byte (`env_flash_load` in `env/flash.c`). Nothing was recovered.
- **"Flash device refused suspend due to active operation (state 20)", at power-off:** state 20 is `FL_SHUTDOWN`. The Linux flash driver had already shut the chip down when it was asked to suspend it.
- **Evidence:** [19](logs/19-first-boot-systemd.log)

## 10. The default disk image holds unsigned kernels
- **What happened:** checking the image before the A/B change showed the same unsigned `Image` in two places: on the boot partition, next to an `extlinux.conf` boot menu that names it, and in `/boot` of the root filesystem.
- **Cause:** meta-arm's `qemuarm64.wks` copies `IMAGE_BOOT_FILES` to a boot partition, and Yocto's `kernel-base` package recommends the `kernel-image` package.
- **Why it matters:** U-Boot's default `bootflow scan` looks for exactly that boot menu, so a signed kernel elsewhere on the disk would not stop an unsigned one from booting.
- **Fix:** no boot partition in `ab-qemuarm64.wks`, and `PACKAGE_EXCLUDE` for `kernel-image-*`. U-Boot can still get an unsigned kernel from QEMU itself until `bootcmd` changes in step 6.
- **Evidence:** the old image was inspected by hand, with no log saved. New image: three partitions, and only `fitImage` in each `/boot` ([24](logs/24-image-check.log)). The default boot still takes an unsigned kernel from QEMU ([25e](logs/25e-default-boot.log)).

## 11. U-Boot booted an unsigned kernel in the old image format
- **What happened:** with the public key present and marked as required, `bootm` still booted an unsigned kernel packed as an old-format `uImage`. The L3 setup used the same default config, so it very likely had the same hole (not tested there).
- **Cause:** the required key only applies to FIT images. The old format has a checksum but no signature. U-Boot turns it off by default when FIT signatures are on, but `qemu_arm64_defconfig` turns it back on (`CONFIG_LEGACY_IMAGE_FORMAT=y`).
- **Fix:** turn it off in `ab-boot.cfg`. The same file in a slot now gives "Wrong Image Format for bootm command".
- **Evidence:** before [26](logs/26-legacy-image-before.log), after [28e](logs/28e-old-format-in-slot.log)

## 12. U-Boot did not build with the new settings file
- **What happened:** `fatal error: qemu-arm.env: No such file or directory`.
- **Cause:** U-Boot copies the settings file to `include/generated/env.txt` before processing it, so an include relative to the original folder is not found.
- **Fix:** include it as `<../board/emulation/qemu-arm/qemu-arm.env>`, which is found from U-Boot's `include/` folder.
- **Evidence:** [27a](logs/27a-build-include-error.log), [27b](logs/27b-build-slot-logic.log)

## 13. The harness could not start from another disk file
- **What happened:** the new `--disk` option stopped with "Unknown path arg", so four tests did not start.
- **Cause:** `runqemu` only accepts disk files whose name contains `-image-` or `.rootfs.`.
- **Fix:** pass the file in the `ROOTFS` variable instead. All four tests were run again.
- **Evidence:** the failed runs were overwritten; [28c](logs/28c-update-fails-rollback.log) shows the chosen disk in its `ROOTFS` line.

## 14. "Cannot read environment, using default" from fw_printenv
- **What happened:** on a blank flash file, `fw_printenv` and `boot-ok` print this message, but still work.
- **Cause:** same as issue 9: nothing has been saved yet. The tools fall back to U-Boot's defaults in `/etc/u-boot-initial-env`.
- **Why it matters:** `fw_setenv` then saves those defaults plus the new value. Without that file it would have no boot command to save, so `boot-ok` pulls in the `u-boot-env` package.
- **Fix:** none needed. The message goes away after the first `fw_setenv`.
- **Evidence:** [30c](logs/30c-blank-flash-and-writes.log), [30d](logs/30d-uboot-reads-linux-writes.log)

## 15. The older settings copy is damaged after Linux saves
- **What happened:** after `fw_setenv`, the active copy is correct but the older one fails its checksum: the three bytes after its flag byte are `0xff`. Putting the original bytes back makes the checksum correct again.
- **Cause:** a difference between QEMU and real flash. To change the one flag byte, Linux writes a 4-byte word with `0xff` in the other three (`cfi_intelext_write_words`). Real flash can only turn 1 bits into 0, so `0xff` changes nothing. QEMU stores the whole word as written (`pflash_data_write` in `hw/block/pflash_cfi01.c`). U-Boot writes the existing bytes back, so its own saves are not affected.
- **Effect:** small. A save always overwrites the older copy and touches the active one only when the new copy is complete, so a power cut during a save still leaves one good copy. What is lost is a second copy to fall back on if the active one goes bad later.
- **Fix:** none, documented. Patching QEMU to behave like real flash would solve it.
- **Evidence:** [31](logs/31-flash-file-contents.log); a simulated half-finished save, where U-Boot keeps the previous settings: [32](logs/32-write-cut-off-halfway.log)

## 16. ab-update failed twice because of BusyBox
- **What happened:** the first try stopped with "write failed", the second with "reads back wrong". Both times the device stayed on slot A and U-Boot's settings were not changed.
- **Cause:** Yocto's BusyBox has smaller versions of common commands. Its `dd` has no `conv=fsync`, and its `head` has no `-c`. The first error was hard to read because the script hid `dd`'s message.
- **Fix:** plain `dd` followed by `sync`, `dd` with a block count instead of `head -c`, and `dd`'s messages are shown. BusyBox `sync` does not report errors, so reading the slot back is what proves the write.
- **Lesson:** check each command against the device's BusyBox, and try a script on a copy of the disk before rebuilding the image.
- **Evidence:** [first try](logs/34-first-try-dd-failed.log), [dd's message](logs/35-dd-error.log), [second try](logs/34-second-try-head-failed.log), [working](logs/34a-update-a-to-b.log)

## 17. The file system check rejected the broken test images
- **What happened:** `e2fsck` exited with code 12 on both broken images, which looked like damage.
- **Cause:** Ubuntu 22.04's `e2fsck` 1.46.5 does not know a feature that Yocto's newer `mke2fs` turns on, so it did not check anything.
- **Fix:** use Yocto's own `e2fsck` from `e2fsprogs-native`. The good image and the "unhealthy" image are clean. The "bad init" image has one wrong link count, caused by editing it with `debugfs`. It did not affect the test: the log shows the bad init running and exiting before the panic.
- **Evidence:** the checks were run by hand, with no log saved; [36b](logs/36b-rollback-bad-init.log)
