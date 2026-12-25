# L3b dm-verity: problems and fixes

## 1. The WSL clock jumps again
- **What happened:** the clock went back by almost a second twice in 70 seconds. This made the long build fail on Day 1 ([A/B issue 8](../AB/ISSUES.md)).
- **Cause:** WSL was restarted, and that starts Ubuntu's time sync again.
- **Fix:** stop it before the long build in step 3: `sudo systemctl stop systemd-timesyncd`
- **Evidence:** measured by hand, no log saved.

## 2. "Failed to create directory /root/.ssh" on a read-only root
- **What happened:** systemd prints this once at every boot. No service fails and the system state is `running`.
- **Cause:** `systemd-tmpfiles` tries to create the directory, but `/` is read-only. The message itself says "ignoring".
- **Fix:** none needed, the image has no SSH server.
- **Evidence:** `logs/02a-read-only-before.log`, `logs/03b-read-only-root.log`

## 3. The initramfs waits forever after a fatal error
- **What happened:** with a missing root partition, Yocto's initramfs prints "Root device resolution failed" and then does nothing.
- **Why it matters:** the device never gets back to U-Boot, so the boot counter cannot switch slots.
- **Cause:** `fatal()` in the `init` script of `initramfs-framework` sleeps in an endless loop. It can also open a root shell, if `init_fatal_sh` is on the kernel command line, which nobody signs.
- **Fix:** `fatal-reboot.patch`: stop instead, so the kernel panics and restarts (`panic=5`).
- **Evidence:** `logs/06-initramfs-no-disk-old.log` (Yocto's script, no restart in 60 s), `logs/06-initramfs-no-disk.log` (patched, restarts)

## 4. The initramfs could mount a disk without verity
- **What happened:** the first build contained `90-rootfs`, which mounts `root=` without any check if nothing else has mounted it. It never ran in our tests, because the verity script stops first on an error.
- **Cause:** `initramfs-framework-base` recommends that package, and Yocto installs recommended packages.
- **Fix:** `BAD_RECOMMENDATIONS` in `dm-verity-image-initramfs.bbappend`. The verity script is now the only way to the root filesystem.
- **Evidence:** `logs/06a-initramfs-contents.log` (list of scripts after the fix)

## 5. The build would go in a circle
- **What happened:** found while planning, before any build. The image contained the signed kernel, the signed kernel will contain the initramfs, and the initramfs needs the finished image's root hash.
- **Cause:** a hash cannot be inside what it covers.
- **Fix:** the signed kernel is no longer in the root filesystem. It gets its own partition in step 4.
- **Evidence:** none, no build was tried.

## 6. U-Boot could have read the wrong part of the disk
- **What happened:** found while reading the new boot script again. If looking up the partition failed, `virtio read` still ran, with whatever values were left from before.
- **Cause:** U-Boot runs the next command after a failed one.
- **Fix:** the commands are joined with `&&`, so any failure stops the boot of that slot.
- **Evidence:** the normal path is tested (`logs/09a-signed-slot-a.log`). The failing path is not verified.

## 7. OPEN: whoever controls U-Boot's settings can leave verity out
- **What happened:** at the U-Boot prompt, `bootm` with `-` instead of the initramfs and `root=/dev/vda3` boots the signed kernel on an unchecked root filesystem.
- **Cause:** the signature covers what is in the FIT, not which parts are used, and not the kernel command line. Both come from U-Boot's environment, which nobody signs.
- **Fix:** none yet. It needs a locked prompt and protected settings, or a kernel that always runs its own built-in initramfs and ignores the command line.
- **Partly covered:** `boot-ok` now reports a system without verity as unhealthy. That catches a mistake, but an attacker can also change `boot-ok`, because nothing checks that disk any more.
- **Evidence:** `logs/10-initramfs-left-out.log`, `logs/12c-no-verity-is-unhealthy.log`

## 8. Boot file and root filesystem can now be mismatched
- **What happened:** expected, and tested on purpose. Each root filesystem only works with the boot file from the same build. On Day 1 one image held both, so this could not happen.
- **Cause:** the root hash is in the boot file. `ab-update` checks each image on its own and cannot tell if they belong together.
- **Fix:** none needed for safety, verity refuses the slot and the boot counter goes back. A real product would ship both in one signed update file.
- **Evidence:** `logs/14b-new-root-old-boot.log`, `logs/14c-new-boot-old-root.log`

## 9. The first good-update test ran out of time
- **What happened:** no log after 570 seconds, while three other test devices ran next to it.
- **Cause:** most likely the test itself: three boots and two updates in one run on a busy computer. The harness was stopped before it saved a log, so this is not verified.
- **Fix:** one run per direction. Both passed in under 270 seconds.
- **Evidence:** `logs/14a-good-update-a-to-b.log`, `logs/14e-good-update-b-to-a.log`

## 10. OPEN: a slot that breaks without an update restarts forever
- **What happened:** with one changed byte in `systemd` and no update in progress, slot A panicked at every boot (three in a row, then the test stopped). Slot B was healthy and was never tried.
- **Cause:** U-Boot only counts boots while `upgrade_available=1` (Day 1 design), so `bootlimit` is never reached. The "restart" policy would not help.
- **Fix:** none yet. Counting every boot would do it, but then every good boot has to write to the flash to reset the counter.
- **Evidence:** `logs/15b-systemd-no-update.log`
