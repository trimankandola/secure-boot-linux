# L4: a stolen disk no longer gives away the data, and known bugs are checked against the real build

## What it does

`/data/secure` is encrypted with fscrypt, and a service unlocks it at boot. The key comes from a second disk, a stand-in for a key kept by OP-TEE. The build also produces a CVE report and an SBOM, and five serious CVEs were judged against the real configuration. The OP-TEE Trusted Application is a separate lab.

## How it works

```mermaid
flowchart LR
  KEY["64-byte key<br/>on the key disk"] --> SVC["data-unlock<br/>at boot"]
  SVC --> KERNEL["Kernel keeps the key<br/>in memory only"]
  POLICY["Folder's policy on /data:<br/>only the key's identifier"] --> KERNEL
  KERNEL --> FILES["/data/secure<br/>readable names and contents"]
  SVC -->|"fails"| BOOTOK["boot-ok: unhealthy,<br/>an update rolls back"]
```

1. **ext4** is made with the `encrypt` feature. ext4 refuses to encrypt its top directory, so the encrypted folder is `/data/secure`.
2. **`data-unlock`** reads the key from the disk with serial `datakey` and passes it to the kernel through a pipe. On first use it creates and encrypts the folder.
3. **The policy** stores an identifier made from the key, never the key. A wrong key has another identifier, so it opens nothing.
4. **Contents** use AES-256-XTS and **names** use AES-256-CTS.
5. **An A/B update** replaces only the boot file and the root filesystem. The key and the encrypted files are outside the slots, so they stay.

| Key at boot | No update running | Update on trial |
|---|---|---|
| Right key | unlocked, healthy | unlocked, update confirmed |
| Wrong key or empty key disk | locked, unhealthy | locked, rolled back |
| No key disk, folder encrypted | locked, healthy | locked, rolled back |
| No key disk, no encrypted folder | healthy | update confirmed |

### What the encryption protects against

| Attack | Protected? |
|---|---|
| The disk is stolen without the key disk | **Yes**: names and contents are unreadable |
| Both disks are stolen | **No**: a product needs a key that never leaves OP-TEE or a security chip |
| Someone has root on a running, unlocked device | **No**: the files are open |
| Learning the number of files, sizes, dates, permissions | **No**: they stay visible |
| Someone changes the encrypted data on the disk | **No**: fscrypt hides data, it does not detect changes |
| A file was saved unencrypted first and moved in later | **No**: the old copy stays on the disk until it is overwritten |

| Part | File |
|---|---|
| Unlock service | [data-unlock](../../meta-triman/recipes-security/data-unlock/) |
| Disk layout | [ab-qemuarm64.wks.in](../../meta-triman/wic/ab-qemuarm64.wks.in) |
| CVE settings and verdicts | [cve-check.conf](cve-check.conf), [cve-status.inc](../../meta-triman/conf/cve-status.inc) |
| Report scripts | [cve_summary.py](cve_summary.py), [sbom_summary.py](sbom_summary.py) |

## How to run

The build settings are in [docs/AB](../AB/README.md#how-to-run). After the build, make a test key, write a secret on the device, and then search the raw disk for it:

```bash
cd ~/secure-boot-linux && mkdir -p ~/lab-l4
(umask 077 && head -c 64 /dev/urandom > ~/lab-l4/demo-key.img && truncate -s 4096 ~/lab-l4/demo-key.img)
cp --sparse=always ~/yocto/build/tmp/deploy/images/qemuarm64-secureboot/core-image-minimal-qemuarm64-secureboot.rootfs.wic ~/lab-l4/demo.wic
scripts/qemu-run.py --log encrypt.log --disk ~/lab-l4/demo.wic --persist \
  --qemu-params "-drive file=$HOME/lab-l4/demo-key.img,if=none,id=datakey,format=raw,readonly=on -device virtio-blk-pci,drive=datakey,serial=datakey,addr=0x10" \
  --cmd 'sleep 10; echo SECRET-ONE > /data/secure/a.txt; echo PLAIN-TWO > /data/b.txt; sync'
grep -c SECRET-ONE ~/lab-l4/demo.wic    # 0: encrypted
grep -c PLAIN-TWO ~/lab-l4/demo.wic     # 1 or more: not encrypted
```

The CVE report needs the internet and about 450 MB. The first download took about 30 minutes:

```bash
cd ~/yocto && source poky/oe-init-build-env build
bitbake -R ~/secure-boot-linux/docs/L4/cve-check.conf core-image-minimal
cd ~/secure-boot-linux && I=~/yocto/build/tmp/deploy/images/qemuarm64-secureboot/core-image-minimal-qemuarm64-secureboot.rootfs
python3 docs/L4/cve_summary.py $I.json
python3 docs/L4/sbom_summary.py $I.spdx.tar.zst $I.ext4
```

## Evidence

| Test | Expected | Actual | Log |
|---|---|---|---|
| Stolen disk, before | secrets found | both found, even the deleted file | [01b](logs/01b-stolen-disk-before.log) |
| Stolen disk, after | nothing found | 0 hits; the control file is found | [08](logs/08-stolen-disk-after.log) |
| Key removed on the running device | scrambled names, no access | `Required key not available` | [04](logs/04-encrypt-by-hand.log) |
| First boot, then a reboot | encrypted once, unlocked twice | as expected | [06a](logs/06a-first-boot-and-reboot.log) |
| Key disk removed, no update | locked, healthy | as expected | [06c](logs/06c-key-disk-removed.log) |
| Wrong key, empty key disk | locked, unhealthy | as expected | [09a](logs/09a-wrong-key.log), [09b](logs/09b-empty-key-disk.log) |
| Update that reads half of the key | back to the old slot, files readable | count 1, 2, 3, then slot A | [11b](logs/11b-update-that-cannot-unlock.log) |
| Good update | confirmed, old file readable | as expected | [17c](logs/17c-good-update-with-key.log) |
| Update that cannot find the key disk, before the fix | shows the problem | **kept**, files locked | [17a](logs/17a-gap-before-the-fix.log) |
| Same, after the fix | back to the old slot, files readable | count 1, 2, 3, then slot A | [17b](logs/17b-gap-after-the-fix.log) |
| Good update while the key disk is gone | rolled back, the accepted cost | count 1, 2, 3, then slot A | [17d](logs/17d-good-update-key-disk-gone.log) |
| Good update, device never had a key | confirmed | as expected | [17e](logs/17e-good-update-never-had-a-key.log) |
| CVE report, image | a list of open CVEs | 712 open, 686 of them kernel | [12a](logs/12a-cve-image.log) |
| CVE report, boot chain | TF-A and OP-TEE checked too | OP-TEE 8 open, TF-A 0 | [12b](logs/12b-cve-boot-chain.log) |
| Five CVEs judged | verdicts appear in the report | 3 not affected, 2 affected and left open | [13a](logs/13a-cve-facts.log), [14](logs/14-cve-after-verdicts.log) |
| SBOM against the image | checksums match | 1229 of 1232; the image build itself edits the other 3 | [07](logs/07-sbom-summary.log) |
| The commands above | work as written | as expected, 0 hits and 1 hit | [18](logs/18-readme-commands.log) |

**Not verified:** a power cut while the folder is being encrypted for the first time, a full `/data`, a device whose `/data` was made before this lab (it lacks the `encrypt` feature), and the roughly 700 open CVEs that were not judged.

### The five CVEs

| CVE | Score | Verdict | Reason |
|---|---|---|---|
| CVE-2026-29009, U-Boot | 8.8 | not affected | `CONFIG_CMD_NFS` is off |
| CVE-2026-40290, OP-TEE | 7.8 | not affected | `CFG_SECURE_PARTITION=n` |
| CVE-2025-37750, kernel | 9.8 | not affected | the SMB client is built, but each channel has its own key object. Our own reading of the source |
| CVE-2026-43198, kernel | 9.8 | **affected** | fixed in 6.6.157, we have 6.6.151. Nothing listened on IPv6 |
| CVE-2026-5450, glibc | 9.8 | **affected** | no program in the image contains the `scanf` format it needs |

These are not strictly the five highest scores: many share 9.8, so this is a mix across the system.

## What broke and why

The most useful ones; all of them are in [ISSUES.md](ISSUES.md).

| Symptom | Root cause | Fix | Log |
|---|---|---|---|
| The device did not boot with the key disk attached | U-Boot reads the slots from the first disk, and the key disk took that place | a fixed, later address for the key disk; Linux finds it by serial number | [05b](logs/05b-key-disk-took-first-place.log) |
| An update that could not find the key disk was kept, and its files stayed locked | the script took "no key disk" as healthy, also during an update | a missing key fails while an update is on trial, if the folder is encrypted | [before](logs/17a-gap-before-the-fix.log), [after](logs/17b-gap-after-the-fix.log) |
| **Open:** two serious CVEs affect this build | our Poky is older than the fixes | update Poky, then test again | [13a](logs/13a-cve-facts.log) |
| **Open:** root has an empty password | `debug-tweaks`, Yocto's development default | leave it out of a production image | [07](logs/07-sbom-summary.log) |

## What I learned

Before this lab, anyone who took the disk could read everything in `/data`, even deleted files. Now `/data/secure` is encrypted with fscrypt, and a small service unlocks it at boot with a key from a second disk; without that key, the names are scrambled and the files won't open. The second disk only stands in for a real key store: a thief who takes both disks can read everything, so a product would keep the key in OP-TEE. An A/B update keeps the encrypted files, because the key and the files are outside the two slots, and a version that can't unlock them is rolled back. The CVE report listed 712 open entries, but it only compares versions: of the five judged against the real build, three didn't apply, and the other two need a newer Poky.

## Interview questions

1. **What does the disk store about the key?** Only an identifier made from it. The kernel compares it with the keys it holds in memory, so a wrong key is accepted but opens nothing.
2. **Why encrypt before the first write?** Moving a file into an encrypted folder means copy and delete, and deleting leaves the readable data on the disk. On flash storage, overwriting it is not reliable either.
3. **fscrypt or dm-crypt?** fscrypt can use a key per folder, for example per user, and the rest of the system works before anyone unlocks it. dm-crypt hides everything on the partition, also sizes and dates, but with one key for all. Neither one detects changes by itself.
4. **Why is a missing key healthy at a normal boot but not during an update?** At a normal boot the other slot would not have the key either, so going back helps nobody. During an update, the new version may be what lost the key. The cost: a good update is rolled back if the key disk really is broken.
5. **Does "712 unpatched CVEs" mean 712 ways in?** No. The check compares names and versions. For each one that matters: is the code built, can it be reached, and by whom? The reverse is true too: 26 of the 58 recipes have no entry in the database at all, which does not make them safe.

## Next steps

- Keep the key in OP-TEE instead of on a second disk.
- Update Poky for the two open CVEs and run all tests again.
- Remove `debug-tweaks` for a production image.
- Go through the remaining open CVEs, starting with those in code that is built and reachable.
- Make U-Boot find the system disk by something other than its position.
