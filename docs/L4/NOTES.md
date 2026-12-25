# L4 notes

## Step 1: what a stolen disk gives away today
Two files with fake secrets were written to `/data`, and one was deleted before the power-off. Searching the raw partition on Ubuntu, without mounting it, finds both names and both contents. Deleting a file only removes the entry, not the data. Evidence: `logs/01a-write-secrets.log`, `logs/01b-stolen-disk-before.log`
dm-verity does not help here: it protects the root filesystem against changes, not `/data` against reading.

## Step 1b: the CVE database
Downloaded from NVD in 31.5 minutes: 434409 CVEs, 446 MB. It is kept in the shared `downloads` folder; later runs only fetch what changed. Evidence: `logs/02-cve-download-summary.log`

## Step 2: an encrypted folder, by hand
The image has `fscryptctl` now, and `/data` is made with ext4's `encrypt` feature. The kernel already supported it. Evidence: `logs/03-build-fscrypt.log`
ext4 refuses to encrypt its top directory (`ext4_set_context` in `fs/ext4/crypto.c`), so the encrypted folder is `/data/secure`.
The key is 64 random bytes from a second disk. The kernel prints an identifier made from the key, and the folder's policy (version 2) stores only that identifier.
With the key: normal files. Without it: `ls` still works but shows encrypted names, and opening or creating a file gives "Required key not available". File size, date and permissions stay visible.
A wrong key is accepted without an error, but it gets another identifier, so the folder stays locked.
Removing the key while a program had the file open: "Incompletely removed", and the kernel names the busy file. After the program ended, a second removal gave "Absent". Evidence for all of these: `logs/04-encrypt-by-hand.log`

## Step 3: unlock at boot
New recipe `data-unlock`: a service that runs after `/data` is mounted, reads the key from the disk with serial `datakey`, and gives it to the kernel through a pipe. The first time, it creates `/data/secure` and encrypts it. Evidence: `logs/05-build-data-unlock.log`
First boot: "is now encrypted", then "is unlocked". After a reboot the file written before is readable without any manual step. Evidence: `logs/06a-first-boot-and-reboot.log`
Without the key the boot finishes, `boot-ok` calls the slot healthy, and the folder is locked. On a device that never had a key, the folder is not created. Evidence: `logs/06b-new-device-without-key.log`, `logs/06c-key-disk-removed.log`
Decision: a missing key is not unhealthy, because the other slot would not have it either, so a rollback would not help. A key that is there but does not work makes the service fail. That failing case is not tested yet (step 4).

## Step 4: stolen disk, bad keys, A/B updates
Stolen disk: the search from step 1 finds neither the name nor the content of the encrypted file, and the key is not on the system disk. As a control, the same search still finds a plain file. Size, date, owner and permissions stay visible. Evidence: `logs/08-stolen-disk-after.log`
Wrong key, and an empty key disk: the folder stays locked, `data-unlock` fails, and `boot-ok` reports the system as unhealthy. No update was in progress, so it did not reboot. Evidence: `logs/09a-wrong-key.log`, `logs/09b-empty-key-disk.log`
Good update from version 1 to 2: slot B unlocks the folder, reads the file version 1 wrote, and is confirmed. This works because the key and the folder's policy are both outside the slots. Evidence: `logs/10-build-updates.log`, `logs/11a-update-keeps-encrypted-files.log`
Bad update to version 3, whose script reads 32 of the 64 key bytes: three tries, then U-Boot goes back to slot A. The old file is still readable there. Evidence: `logs/11b-update-that-cannot-unlock.log`

## Step 5: the CVE report
`cve-check` compares each recipe's name and version with the NVD database. It needs `cve-check.conf`, so normal builds do not change. The run took 3 min 10 s. Evidence: `logs/12-cve-check-run.log`
Image report: 58 recipes, 712 open entries (36 critical, 273 high, 390 medium, 13 low). 686 of them are the kernel's, then openssl 13, expat 7, glibc 3, u-boot 3. Evidence: `logs/12a-cve-image.log`
Why the kernel has so many: Poky's own list says 467 are fixed in a later kernel version, but not in this one. 172 are not on that list, which was made on 2026-09-10. No kernel configuration was looked at yet, so this does not say how many affect us. Evidence: `logs/12c-kernel-cves-by-reason.log`
The image report leaves out TF-A and OP-TEE. Their own reports: OP-TEE 8 open, TF-A none. Evidence: `logs/12b-cve-boot-chain.log`, `logs/12d-cve-coverage.log`
"Unpatched" only means that the name and version match. Step 6 looks at the real configuration.

## Step 6: five serious CVEs, judged by hand
Not strictly the five highest scores: many share 9.8 and nearly all of those are kernel CVEs, so this is a mix of glibc, kernel, U-Boot and OP-TEE. For each: is the code built, can it be reached, by whom? The verdicts are in `meta-triman/conf/cve-status.inc`. Evidence: `logs/13a-cve-facts.log`, `logs/13b-device-exposure.log`

| CVE | Score | What | Verdict |
|---|---|---|---|
| CVE-2026-29009 | 8.8 | U-Boot, NFS client | Not affected: `CONFIG_CMD_NFS` is off and no NFS file is built |
| CVE-2026-40290 | 7.8 | OP-TEE, secure partitions | Not affected: `CFG_SECURE_PARTITION=n` |
| CVE-2025-37750 | 9.8 | Kernel, SMB client | Not affected: the client is built, but the bug needs channels that share one key object, and here each has its own |
| CVE-2026-43198 | 9.8 | Kernel, TCP over IPv6 | **Affected**: built, not fixed. Nothing listened on IPv6 when we looked. Fixed in 6.6.157 |
| CVE-2026-5450 | 9.8 | glibc, `scanf` with `%mc` | **Affected**: no program in the image contains that format. Newer Poky has the patch |

The check was run again with the verdicts: `logs/14-cve-after-verdicts.log`. Both affected ones stay open in the report. The fix is a newer Poky (ours is from 2026-10-16, the newest seen is from 2026-12-16), which means a big rebuild. Not done.
For the SMB one, Poky's list says it needs a backport, and we disagree after reading the source. That verdict is ours alone: nobody else has confirmed it.

## Step 8: the key-disk gap
A test version that looks for the key disk under a wrong name was confirmed as healthy, with the files locked. So "no key" can also mean that the new version lost the key. Evidence: `logs/17a-gap-before-the-fix.log`
Fix: while an update is on trial, a missing key is a failure if the folder is already encrypted. The same kind of version now goes back to slot A after three tries. Evidence: `logs/15-build-key-disk-fix.log`, `logs/17b-gap-after-the-fix.log`
Still kept: a good update with the key, and one on a device that never had a key. Rolled back, as accepted: a good update while the key disk is gone. Evidence: `logs/17c-good-update-with-key.log`, `logs/17e-good-update-never-had-a-key.log`, `logs/17d-good-update-key-disk-gone.log`
The final image was checked with a first boot (`logs/16-first-boot-final.log`) and the README's commands (`logs/18-readme-commands.log`).

## Step 7 (done early, during the CVE download): the SBOM
Poky writes an SPDX 2.2 SBOM for every image without any setting. `sbom_summary.py` reads it. The final Day 3 image has 101 packages from 55 recipes and 1232 files with a checksum. Evidence: `logs/07-sbom-summary.log`
Compared with the real root filesystem, 1229 files match. Three differ, because the image build edits them after the packages are installed: `fstab` (our `/data` line), `nsswitch.conf`, and `common-auth` (`debug-tweaks` allows empty passwords). 21 files are not listed, for example `passwd` and `image-version`, which the image build creates.
The SBOM names products and versions such as `openssl:3.5.8`. The CVE check matches the same names and versions against the NVD database.
The image's SBOM covers the root filesystem only. TF-A, OP-TEE and the signed FIT are not in it. "u-boot: yes" only means the package with U-Boot's default settings.
