# L4 problems and fixes

## 1. OPEN: root has an empty password
- **What happened:** found while comparing the image with its SBOM. `common-auth` had been changed to accept empty passwords, and root has none.
- **Cause:** `debug-tweaks` is on in `local.conf`, Yocto's default for development. The test harness logs in this way.
- **Fix:** none yet. A production image must leave it out.
- **Evidence:** `logs/07-sbom-summary.log` (the changed file); the password entry was checked by hand, no log saved.

## 2. The image's SBOM leaves out the boot chain
- **What happened:** TF-A, OP-TEE and the signed FIT are missing from the image's SBOM.
- **Cause:** it lists the packages installed in the root filesystem. The boot chain is built next to it, not installed in it.
- **Fix:** documented. The initramfs has its own SBOM, and Yocto also writes one for each recipe under `tmp/deploy/spdx`.
- **Evidence:** `logs/07-sbom-summary.log`

## 3. The device did not boot with the key disk attached
- **What happened:** U-Boot printed "slot A did not boot" and stopped at its prompt, and the test timed out waiting for the login. The no-key test that followed used the same disk, which had never been set up, so its result was thrown away and the test was run again.
- **Cause:** the boot script reads the boot slots from the first virtio disk. The extra QEMU options come before the system disk on the command line, so the key disk got the first place.
- **Fix:** the key disk has a fixed, later PCI address in the test (`addr=0x10`). In Linux the service finds it by its serial number, not by a name such as `vdb`. The boot script still depends on the disk order.
- **Evidence:** `logs/05b-key-disk-took-first-place.log` (failed), `logs/06a-first-boot-and-reboot.log` (works)

## 4. An update that could not find the key disk was kept
- **What happened:** noticed by reading the script, then proved with a test version that looks for the key disk under a wrong name. The device confirmed the update, and the files stayed locked.
- **Cause:** `data-unlock` treats "no key disk" as healthy, and it cannot tell a missing disk from a new version that no longer sees the disk (for example, a missing driver). Such an update was confirmed with the folder locked.
- **Fix:** while an update is on trial, a missing key is a failure if `/data/secure` is already encrypted. The cost: if the key disk really is gone, a good update is rolled back.
- **Evidence:** `logs/17a-gap-before-the-fix.log`, `logs/17b-gap-after-the-fix.log`, and the cost in `logs/17d-good-update-key-disk-gone.log`

## 5. OPEN: two serious CVEs affect this build
- **What happened:** CVE-2026-43198 (kernel, TCP over IPv6) and CVE-2026-5450 (glibc `scanf`) are in the versions we build. Nothing we found on the device uses either one.
- **Cause:** our Poky is from 2026-10-16. Newer commits have both fixes.
- **Fix:** none yet. Update Poky, rebuild, and run all tests again.
- **Evidence:** `logs/13a-cve-facts.log`, `logs/13b-device-exposure.log`

## 6. A CVE that only looked open
- **What happened:** the report and Poky's list both have CVE-2025-37750 (kernel SMB client, 9.8) as open. The first guess, that the client is not built, was wrong: `CONFIG_CIFS=y`.
- **Cause:** the check compares versions. The bug needs an earlier change that made SMB channels share one key object, and that change is not in this kernel.
- **Fix:** recorded as `cpe-incorrect` with the reason. This is our own reading of the source, not confirmed by anyone else.
- **Evidence:** `logs/13a-cve-facts.log`
