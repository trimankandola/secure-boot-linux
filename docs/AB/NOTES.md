# A/B update notes

## Step 2: does U-Boot's environment persist?
Not yet: `saveenv` itself fails with "Flash buffer write timeout", with or without a flash file, so the setting is lost even on a reset. Evidence: `logs/01a` to `logs/02b`

First change: U-Boot probed the flash as 16 bits wide (`flinfo`: 16 x 16, 32 MB). QEMU's bank is 32 bits wide. `CONFIG_SYS_FLASH_CFI_WIDTH_32BIT=y` corrects that (32 x 16, 64 MB), but `saveenv` still fails. Evidence: `logs/03-flinfo-before.log`, `logs/05a` to `logs/06b`

Root cause: U-Boot saves in 4 KB chunks and sends each chunk's word count to the start of the sector (`flash_write_cfibuffer` in `drivers/mtd/cfi_flash.c`). QEMU takes that address as the block being written (`pflash_blk_write_start` in `hw/block/pflash_cfi01.c`), so the second chunk is out of range and is aborted. Only the first 4 KB of 256 KB is stored and the checksum does not match. Evidence: `logs/07-qemu-flash-trace.log`

Tried first: `CONFIG_SYS_FLASH_USE_BUFFER_WRITE` off, so U-Boot writes 4 bytes at a time. Nothing is rejected, but 60 seconds covered only 105776 of 262144 bytes, so one save would take about 2.5 minutes. The counter is saved on every update attempt, so this is too slow to use. A smaller environment does not help: `env_flash_save` rewrites the whole 256 KB sector. Evidence: `logs/08-build-uboot-unbuffered.log`, `logs/09a-no-file-save-reset.log`, `logs/10a-file-save-reset.log`

Fix: buffered writes back on, plus a U-Boot patch that sends the "write to buffer" command and the word count to the chunk's own address, as Linux does. `saveenv` now ends with `done`/`OK`, and the environment checksum in the flash file is correct. Evidence: `logs/11-build-uboot-patched.log`, `logs/12a` to `logs/13b`

Result: without a flash file the setting survives a reset but not a power-off, because QEMU holds the flash in its own memory. With `--flash FILE` it survives both. Every A/B test must use a flash file. Evidence: `logs/12a`, `12b`, `13a`, `13b`

Regression check with the new U-Boot: normal boot, signed FIT and tampered FIT. Evidence: `logs/14a`, `14b`, `14c`

## Step 3: U-Boot, kernel and systemd config
Written, not built yet. Checked with U-Boot's and the kernel's `olddefconfig` in a scratch copy, and by parsing the recipes. Evidence: `logs/15-config-check.log`
- U-Boot (`ab-env.cfg`): boot counter in the environment, limit 3, and a second environment copy at 0x4040000, the next flash sector.
- Kernel (`mtd-flash.cfg`): flash drivers, so Linux can reach the environment.
- Image: `libubootenv-bin` for `fw_printenv` and `fw_setenv`.
- `local.conf` (not in this repo): `INIT_MANAGER = "systemd"`. Previous version: `~/yocto/build/conf/local.conf.before-day1`

Not verified until the build: that systemd boots, and that Linux can read and write this flash.
Problems met in this lab are in `ISSUES.md`.

## Step 4: full build with systemd
The first build took 1 h 51 min and failed in two recipes because of the WSL clock (`ISSUES.md`, 8). The second took 9 minutes and succeeded. Evidence: `logs/17-build1-summary.log`, `logs/18-build2-summary.log`
First boot with a blank flash file: systemd is running with no failed units, Linux sees the flash as `mtd0` (64 MB, 256 KB sectors), and the `pmu-hello` tests still pass (4 pass, 1 skipped). Evidence: `logs/19-first-boot-systemd.log`
U-Boot now keeps two copies of its environment: `logs/20a`, `20b`. Signed and tampered FIT rechecked: `logs/21a`, `21b`
Not verified yet: `fw_printenv` and `fw_setenv` are installed but need `/etc/fw_env.config` (step 7).

## Step 5: A/B disk layout with signed kernels
`wic/ab-qemuarm64.wks`: `rootA` 256 MB, `rootB` 256 MB, `data` 128 MB. Each slot has its own signed kernel in `/boot/fitImage`, so one slot can be replaced without touching the other.
`signed-fit_1.0.bb` signs the kernel with the L3 key, whose folder is set in `local.conf`. Without a key the build stops. Evidence: `logs/22-no-signing-key.log`
Built in 4 min 23 s. Both slots and the update file (`.ext4`) hold the same signed kernel, and its signature matches the L3 public key. Evidence: `logs/23-build-ab-image.log`, `logs/24-image-check.log`
Each slot boots its own signed kernel with its own root filesystem, `/data` mounted and no failed services. A kernel changed in memory after loading is refused with "Bad Data Hash". Evidence: `logs/25a`, `25b`, `25d`
Kernel from slot B with slot A as root also boots: the signature covers the kernel, not the command line that names the root filesystem. Evidence: `logs/25c`. Day 2 puts the root hash under the signature.
Not done yet: the slot is chosen by hand at the U-Boot prompt, and the default boot is still unsigned (`logs/25e`). Step 6 changes both.
Files in `/data` surviving a power-off and an update: checked in step 8.

## Step 6: slot logic in U-Boot
`ab-boot.env` replaces U-Boot's default "boot whatever is found": `bootcmd` boots the signed kernel of `boot_slot`, and `altbootcmd` switches back and ends the update. Evidence: `logs/27b-build-slot-logic.log`, `logs/28a`, `28b`
Rollback: with a changed kernel in slot B, `bootcount` goes 1, 2, 3, each boot is refused and resets, and the fourth boot prints "Bootlimit (3) exceeded" and starts slot A. Slot A is still chosen after a power-off. Evidence: `logs/28c`, `28h`
Without an update in progress a refused kernel stops at the prompt instead of resetting forever. Evidence: `logs/28d`
Never unsigned: a changed kernel, an unsigned FIT, an old-format kernel and a U-Boot without a public key are all refused. Evidence: `logs/28d` to `28g`
Harness: `--reboots N` expects exactly N crashes or resets, `--disk` boots another disk file, and the device tree with the public key is now the default.
Limits: the settings in flash are not signed, and the U-Boot prompt is open, so someone who can write the flash or use the console can change `bootcmd`. A system that hangs is not reset, because there is no watchdog.
Not verified: rollback when the kernel starts but Linux fails (steps 7 and 9).

## Step 7: Linux confirms a good boot
`fw_env.config` tells Linux where U-Boot's two settings copies are, and `u-boot-env` supplies the defaults for blank flash. Linux and U-Boot read each other's writes, also after a power-off. Evidence: `logs/29-build-boot-ok.log`, `logs/30b`, `30c`, `30d`
`boot-ok.service` runs after everything else and checks: no failed units, `/data` mounted, and running from `boot_slot`. During an update it then clears `upgrade_available` and `bootcount` in one write. Slot B was confirmed this way. Evidence: `logs/30a`, `logs/31-flash-file-contents.log`
It must run last: clearing the counter early would confirm a system that fails later, and U-Boot would never go back.
Both unhealthy cases tried (no `/data`, wrong slot) are reported, and without an update in progress nothing is rebooted. Evidence: `logs/30c`
Not verified: the reboot of an unhealthy system during an update (step 9). A boot that hangs before `boot-ok` runs is not covered, because there is no watchdog.
In QEMU, each save from Linux damages the older settings copy (`ISSUES.md`, 15). A half-finished save, simulated by editing the flash file, still leaves U-Boot with the previous settings. Evidence: `logs/32-write-cut-off-halfway.log`

## Step 8: ab-update.sh and a good update
`ab-update IMAGE SHA256` checks the image, writes it to the slot that is not running, reads it back from the disk, and only then switches `boot_slot` in one write. The script is in the image (`recipes-bsp/boot-ok`), not in `scripts/`, because it runs on the device. The update came from a second disk attached to QEMU, so nothing was sent over a network.
Two images were built that differ in `/etc/image-version`. Evidence: `logs/33a`, `33b`
Version 1 in slot A updated slot B, version 2 booted there and was confirmed (`bootcount` 1, then 0), and version 2 then updated slot A the same way. A file in `/data` survived both updates. Evidence: `logs/34a`, `34b`, `34c`
Refused: a wrong checksum, and a second update before the first one has booted. Evidence: `logs/34a`
Power lost while slot B was being written: slot B was left as a mix of old and new blocks, and the device booted slot A as before. Evidence: `logs/34d` (QEMU stopping early is intended), `34e`, `34f`
Limits: the checksum catches a damaged image, not a malicious one, because whoever supplies the image also supplies the checksum. Only the kernel is signed until dm-verity covers the root filesystem (Day 2). The slots were switched by power-off and power-on, not by `reboot`.

## Step 9: rollback when Linux starts but is unhealthy
Two bad updates were made by editing the version 2 image with `debugfs` (not built with Yocto). Both keep the genuine signed kernel, so U-Boot accepts them. Each was installed with `ab-update` and started with `reboot`; the device then recovered without any input.
A service that always fails: Linux comes up, `boot-ok` finds `broken.service` and reboots, three times. Evidence: `logs/36a-rollback-unhealthy-service.log`
A bad init: the first program exits, the kernel panics, and `panic=5` on the command line reboots it after 5 seconds, three times. `boot-ok` never runs. Evidence: `logs/36b-rollback-bad-init.log`
In both, `bootcount` goes 1, 2, 3, the fourth boot prints "Bootlimit (3) exceeded", and version 1 in slot A is healthy again with the file in `/data` intact.
`panic=5` comes from U-Boot, not from the slot, so a bad update cannot remove it. Without it the kernel would wait forever after a panic.
Harness: `--cmd reboot` follows a reboot and logs in again; with `--reboots N` it first waits for N more resets.
Limits: nothing reboots a system that hangs, or one where `boot-ok` is missing or disabled. Such a slot is only given up after someone resets it, up to three times. A hardware watchdog started by U-Boot would cover this (not tested).

## Step 10: write-up
`README.md` written. Its update commands were run once as written, with a real `reboot` into slot B. Evidence: `logs/37-readme-commands.log`
L3's good and tampered boots were run again with the new U-Boot and harness, with the same results. Evidence: `logs/38a-l3-good-fit.log`, `logs/38b-l3-tampered-fit.log`
