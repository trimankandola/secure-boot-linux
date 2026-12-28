# L3b: a changed byte in the root filesystem is caught, and one signature covers all of it

## What it does

The root filesystem is read-only, and Linux checks every block it reads from it with dm-verity. The root hash that all those checks depend on is inside the initramfs, and the initramfs is signed together with the kernel. Each A/B slot has its own signed boot file and its own root hash, so the two slots can hold different versions.

## How it works

```mermaid
flowchart LR
  KEY["Public key<br/>in U-Boot's device tree"] --> SIG["Signature<br/>in the FIT"]
  SIG --> FIT["Kernel + initramfs<br/>partition bootA / bootB"]
  FIT --> HASH["Root hash<br/>inside the initramfs"]
  HASH --> TREE["Hash tree<br/>after the data in rootA / rootB"]
  TREE --> BLOCK["Every 1 KB block<br/>of the root filesystem"]
```

1. **Build order:** root filesystem, hash tree, initramfs with the root hash, signed FIT, disk image. The FIT cannot be inside the root filesystem, because it holds that filesystem's hash.
2. **Disk:** `bootA`, `bootB` (64 MB each, the FIT without a filesystem), `rootA`, `rootB` (256 MB each) and `data` (128 MB).
3. **U-Boot** checks one signature. It covers the hashes of the kernel and the initramfs.
4. **The initramfs** opens the slot's root partition with the root hash and mounts it read-only. If anything fails, it stops, the kernel panics and restarts, and U-Boot can count the failed boot.
5. **The kernel** hashes each block when it is read from the disk and checks it up to the root hash. A wrong block gives an I/O error, so bad data never reaches a program.
6. **`boot-ok`** also requires that verity is on and has found no corruption.
7. **`ab-update`** writes the boot file and the root filesystem of the other slot. They must come from the same build.

This lab starts at U-Boot. TF-A does not verify U-Boot in this build, so U-Boot and its key are trusted without a check.

| Part | File |
|---|---|
| Kernel option | [linux-yocto_%.bbappend](../../meta-triman/recipes-kernel/linux/linux-yocto_%25.bbappend) |
| Initramfs | [dm-verity-image-initramfs.bbappend](../../meta-triman/recipes-core/images/dm-verity-image-initramfs.bbappend), [fatal-reboot.patch](../../meta-triman/recipes-core/initrdscripts/files/fatal-reboot.patch) |
| Signing | [fit.its](../../meta-triman/recipes-kernel/signed-fit/files/fit.its), [signed-fit_1.0.bb](../../meta-triman/recipes-kernel/signed-fit/signed-fit_1.0.bb) |
| Disk layout, slot logic | [ab-qemuarm64.wks.in](../../meta-triman/wic/ab-qemuarm64.wks.in), [ab-boot.env](../../meta-triman/recipes-bsp/u-boot/files/ab-boot.env) |
| Update, health check | [ab-update.sh](../../meta-triman/recipes-bsp/boot-ok/files/ab-update.sh), [boot-ok.sh](../../meta-triman/recipes-bsp/boot-ok/files/boot-ok.sh) |

## How to run

The build is described in [docs/BUILD.md](../BUILD.md), the update commands in [docs/AB](../AB/README.md#how-to-run). After the build, change one byte on a copy of the disk and boot it:

```bash
cd ~/secure-boot-linux && mkdir -p ~/lab-l3b
cp --sparse=always ~/yocto/build/tmp/deploy/images/qemuarm64-secureboot/core-image-minimal-qemuarm64-secureboot.rootfs.wic ~/lab-l3b/tampered.wic
python3 docs/L3b/flip_byte.py ~/lab-l3b/tampered.wic rootA /usr/bin/pmu-hello
scripts/qemu-run.py --log tamper.log --disk ~/lab-l3b/tampered.wic \
  --cmd 'veritysetup status rootfs' --cmd 'dmsetup status rootfs' \
  --cmd '! cat /usr/bin/pmu-hello > /dev/null' --cmd 'dmsetup status rootfs'
```

The device boots, reading the file fails with an I/O error, and the status changes from `V` to `C`.

## Evidence

| Test | Expected | Actual | Log |
|---|---|---|---|
| Clean boot, both slots | verity on, root hash from the build | `verified`, same root hash | [12a](logs/12a-verity-slot-a.log), [12b](logs/12b-verity-slot-b.log) |
| One boot with a read-only root | nothing on the slot changes | 0 of 65536 blocks (267 with a writable root) | [04](logs/04-bytes-changed-by-one-boot.log) |
| Byte changed in the initramfs | U-Boot refuses it | `Bad hash value` | [09c](logs/09c-initramfs-one-byte-changed.log) |
| Same, with the stored hash corrected | refused by the signature | `Failed to verify required signature` | [09d](logs/09d-initramfs-changed-hash-corrected.log) |
| Byte changed in an unused file | boots; reading the file fails | `Input/output error`, status `V` to `C` | [15a](logs/15a-unused-file.log) |
| Byte changed in `systemd`, during an update | back to the old slot | count 1, 2, 3, then slot A | [15c](logs/15c-systemd-during-update.log) |
| Good update, A to B and B to A | version 2 confirmed, `/data` kept | as expected | [14a](logs/14a-good-update-a-to-b.log), [14e](logs/14e-good-update-b-to-a.log) |
| Boot file and root filesystem from different builds | refused, back to the old slot | count 1, 2, 3, then slot A | [14b](logs/14b-new-root-old-boot.log), [14c](logs/14c-new-boot-old-root.log) |
| Root hash per slot | each boot file fits only its own root filesystem | as expected | [14f](logs/14f-root-hash-per-version.log) |
| Read-write mount with no edits | the slot no longer boots | 6 blocks changed, panic at every boot | [18b](logs/18b-blocks-changed.log), [18c](logs/18c-slot-a-after-mount.log) |
| "Restart" policy instead of an I/O error (without U-Boot) | restart when the block is read | as expected | [16](logs/16-restart-policy-summary.log) |
| The commands above, and the update commands | work as written | as expected | [17b](logs/17b-readme-tamper.log), [17a](logs/17a-readme-update.log) |

**Not verified:** a power cut while the new `ab-update` writes its two images (the first version was tested in [docs/AB](../AB/README.md)), a system that hangs, and U-Boot failing to find a boot partition.

## What broke and why

The most useful ones; all 10 are in [ISSUES.md](ISSUES.md).

| Symptom | Root cause | Fix | Log |
|---|---|---|---|
| The initramfs waits forever if the root partition is missing | Yocto's `fatal()` sleeps in an endless loop | a patch: stop, so the kernel panics and restarts | [before](logs/06-initramfs-no-disk-old.log), [after](logs/06-initramfs-no-disk.log) |
| The initramfs held a script that mounts a disk without verity | Yocto installs it as a recommended package | `BAD_RECOMMENDATIONS` | [06a](logs/06a-initramfs-contents.log) |
| **Open:** verity can be left out at the U-Boot prompt | the signature covers the FIT's contents, not the boot command or the kernel command line | none yet | [10](logs/10-initramfs-left-out.log) |
| **Open:** a slot that breaks without an update restarts forever | U-Boot only counts boots during an update | none yet | [15b](logs/15b-systemd-no-update.log) |

## What I learned

Before this lab only the kernel was signed, so anyone who could write to the disk could change any program on it. Now the signature also covers an initramfs, which holds the root hash of a hash tree over the whole root filesystem, so one signature protects every block. Linux checks a block when it reads it: a changed block gives an I/O error, and if the system cannot run without it, the device restarts and an update rolls back. Because verity protects blocks and not files, even a read-write mount without any edits breaks a slot. Whoever controls U-Boot's prompt or settings can still start the kernel without verity, so those have to be locked next.

## Interview questions

1. **How does one signature protect every block?** The signature covers the initramfs, the initramfs holds the root hash, and the root hash depends on every block below it. The hash tree itself needs no signature, because its top must match the root hash.
2. **Why not hash the whole root filesystem once at boot?** That only proves the disk was good at one moment, and the wait grows with its size. Verity checks each block when it is read. The simple way finds all damage before Linux starts, so it suits a small system that is loaded completely into memory.
3. **What does the status `V` mean?** No check has failed so far. It does not mean that the whole disk was checked.
4. **I/O error or restart on corruption?** Both refuse the bad data. With an I/O error, damage to an unimportant file does not take the device down. A restart is better when running with a missing part is more dangerous than being offline.
5. **Why is the FIT not inside the root filesystem?** It holds the root hash of that filesystem. A hash cannot be inside what it covers.

## Next steps

- Lock U-Boot's prompt and protect its settings, so that nobody can leave the initramfs out.
- Count failed boots outside an update too, so that a slot that breaks later falls back.
- ~~Put the device tree inside the signed FIT.~~ Done in [L6](../L6/README.md).
- Ship the boot file and the root filesystem as one signed update, and refuse older versions.
- Let TF-A verify U-Boot (Trusted Board Boot).
