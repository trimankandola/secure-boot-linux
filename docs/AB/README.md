# A/B update with rollback: a bad update goes back to the old system by itself

## What it does

The disk holds two complete systems, slot A and slot B. An update is written to the slot that is not running, and U-Boot then tries it. If Linux does not confirm that it is healthy within three boots, U-Boot goes back to the old slot. Each slot has its own signed kernel, and U-Boot's default boot no longer starts an unsigned one.

This is not an "OTA" update: the new images come from extra disks attached to QEMU, not over a network.

> **Changed since this lab:** [L3b](../L3b/README.md) moved the signed kernel out of the root filesystem into a boot partition for each slot, and `ab-update` now writes both. The text and commands here describe the current state. The logs below are from the first version, where one image held both.

## How it works

```mermaid
flowchart TD
  UPD["ab-update (Linux, old slot)<br/>write the other slot, read it back,<br/>then boot_slot=B, upgrade_available=1, bootcount=0"] --> BOOT
  BOOT["U-Boot: bootcount + 1, saved in flash"] --> LIMIT{"bootcount over 3?"}
  LIMIT -->|no| KERNEL{"signed kernel accepted?"}
  KERNEL -->|no: reset| BOOT
  KERNEL -->|yes| LINUX["Linux starts from slot B"]
  LINUX -->|"kernel panic: reboot after 5 s"| BOOT
  LINUX --> OK{"boot-ok: healthy?"}
  OK -->|no: reboot| BOOT
  OK -->|yes| KEEP["upgrade_available=0, bootcount=0<br/>slot B stays"]
  LIMIT -->|yes: altbootcmd| BACK["boot_slot=A, upgrade_available=0<br/>slot A boots"]
```

1. **Disk:** each slot has a boot partition with its signed kernel (`bootA`, `bootB`, 64 MB each) and a root partition (`rootA`, `rootB`, 256 MB each). Both slots share `data` (128 MB).
2. **U-Boot's settings** live in flash, in two copies, so the counter survives resets and power-offs.
3. **`ab-update`** checks the checksums of both images, writes them to the other slot, reads them back, and changes the settings last, in one write. A power cut before that leaves the old slot in charge.
4. **U-Boot counts before it starts the kernel**, because a kernel that crashes cannot count its own failure. It counts only while `upgrade_available=1`.
5. **`boot-ok`** runs last. It checks that no service failed, that `/data` is mounted, that Linux runs from `boot_slot` and that dm-verity is on. Then it ends the trial. During an update it reboots an unhealthy system.
6. **`panic=5`** comes from U-Boot's command line, so a slot cannot remove it.
7. **Only signed kernels:** the boot script refuses to boot if U-Boot has no required public key, and the old `uImage` format, which has no signature, is turned off.

| Part | File |
|---|---|
| Slot logic | [ab-boot.env](../../meta-triman/recipes-bsp/u-boot/files/ab-boot.env) |
| Disk layout | [ab-qemuarm64.wks.in](../../meta-triman/wic/ab-qemuarm64.wks.in) |
| Signed kernel | [signed-fit_1.0.bb](../../meta-triman/recipes-kernel/signed-fit/signed-fit_1.0.bb) |
| Update, health check | [ab-update.sh](../../meta-triman/recipes-bsp/boot-ok/files/ab-update.sh), [boot-ok.sh](../../meta-triman/recipes-bsp/boot-ok/files/boot-ok.sh) |

## How to run

You need the signing key and `qemu-key.dtb` from [L3](../L3/README.md) in `~/lab3`, and these lines in `~/yocto/build/conf/local.conf`:

```
INIT_MANAGER = "systemd"
FIT_SIGN_KEYDIR = "/home/<you>/lab3/keys"
IMAGE_CLASSES += "dm-verity-img"
DM_VERITY_IMAGE = "core-image-minimal"
DM_VERITY_IMAGE_TYPE = "ext4"
```

Build version 2 as the update, then version 1 as the device's system:

```bash
mkdir -p ~/lab-ab && echo 'AB_IMAGE_VERSION = "2"' > ~/lab-ab/version2.conf
cd ~/yocto && source poky/oe-init-build-env build
bitbake -R ~/lab-ab/version2.conf core-image-minimal
cp tmp/deploy/images/qemuarm64-secureboot/fitImage ~/lab-ab/boot.img
cp tmp/deploy/images/qemuarm64-secureboot/core-image-minimal-qemuarm64-secureboot.rootfs.ext4.verity ~/lab-ab/root.img
bitbake core-image-minimal
```

Install the update, reboot into it and check it:

```bash
cd ~/secure-boot-linux
head -c 64M /dev/zero | tr '\0' '\377' > ~/lab-ab/demo.flash     # blank flash
BOOT=$(sha256sum < ~/lab-ab/boot.img | cut -d' ' -f1)
ROOT=$(sha256sum < ~/lab-ab/root.img | cut -d' ' -f1)
disk() { echo "-drive file=$1,if=virtio,format=raw,readonly=on"; }
scripts/qemu-run.py --log good-update.log --flash ~/lab-ab/demo.flash --cmd-timeout 100 \
  --qemu-params "$(disk ~/lab-ab/boot.img) $(disk ~/lab-ab/root.img)" \
  --cmd "ab-update /dev/vdb $BOOT /dev/vdc $ROOT" --cmd reboot --cmd 'sleep 30' \
  --cmd 'cat /etc/image-version' --cmd 'fw_printenv boot_slot upgrade_available bootcount'
```

For a rollback, break the update first and tell the harness to expect three more reboots with `--reboots 3`. How the two broken updates were made is in [NOTES.md](NOTES.md), step 9.

## Evidence

| Test | Expected | Actual | Log |
|---|---|---|---|
| Good update, A to B | version 2 boots, count returns to 0 | count 1, confirmed, 0 | [34a](logs/34a-update-a-to-b.log), [34b](logs/34b-boots-b-then-update-to-a.log) |
| Good update, B to A | same | same; the file in `/data` is still there | [34c](logs/34c-boots-a-version-2.log) |
| The commands above, with a real `reboot` | version 2 in slot B, confirmed | as expected | [37](logs/37-readme-commands.log) (first version), [17a](../L3b/logs/17a-readme-update.log) (current) |
| Update with a failing service | back to A after three tries | count 1, 2, 3, then slot A | [36a](logs/36a-rollback-unhealthy-service.log) |
| Update with a broken init | same, by kernel panic | count 1, 2, 3, then slot A | [36b](logs/36b-rollback-bad-init.log) |
| Update with a changed kernel | refused three times, then back to A | `Bad Data Hash` three times, then slot A | [28c](logs/28c-update-fails-rollback.log) |
| Power lost while writing slot B | old system still boots | slot B half written, slot A boots | [34d](logs/34d-power-lost-during-write.log), [34e](logs/34e-boot-after-power-loss.log), [34f](logs/34f-slot-b-after-power-loss.log) |
| Settings after a power-off | kept, if flash is backed by a file | kept | [13b](logs/13b-file-after-poweroff.log) |
| Half-finished save (simulated) | the previous settings are used | as expected | [32](logs/32-write-cut-off-halfway.log) |
| Unsigned FIT, unsigned `uImage`, or no public key | refused | refused | [28f](logs/28f-unsigned-fit-in-slot.log), [28e](logs/28e-old-format-in-slot.log), [28g](logs/28g-no-public-key.log) |

**Not verified:** a system that hangs, a slot where `boot-ok` is missing or disabled, and power cuts in the middle of a boot.

## What broke and why

The most useful ones; all 17 are in [ISSUES.md](ISSUES.md).

| Symptom | Root cause | Fix | Log |
|---|---|---|---|
| `saveenv` fails with "buffer write timeout" | U-Boot sends each 4 KB chunk's word count to the start of the sector; QEMU takes that as the block address and rejects the second chunk | a U-Boot patch that uses the chunk's own address | [07](logs/07-qemu-flash-trace.log), [13a](logs/13a-file-save-reset.log) |
| U-Boot boots an unsigned kernel although a key is required | the key only covers FIT images, and QEMU's default config also allows the old `uImage` format | `CONFIG_LEGACY_IMAGE_FORMAT` off | [26](logs/26-legacy-image-before.log), [28e](logs/28e-old-format-in-slot.log) |
| `ab-update` fails twice on the device | BusyBox `dd` has no `conv=fsync`, and its `head` has no `-c` | plain `dd`, `sync`, and a read-back check | [35](logs/35-dd-error.log), [34](logs/34-second-try-head-failed.log) |
| The older settings copy fails its checksum after Linux saves | Linux changes one byte by writing four; real flash ignores the `0xff` filler, QEMU stores it | none, documented; the active copy is not affected | [31](logs/31-flash-file-contents.log) |

## What I learned

An update can leave a device unbootable, so this lab keeps two complete systems and only ever writes to the one that is not running. A new slot is on trial: U-Boot counts each try in flash before it starts the kernel, and only a healthy Linux, checked by `boot-ok` at the end of the boot, can end the trial. If nobody confirms the boot, for example because a service fails or the kernel panics, U-Boot goes back to the old slot after three tries.

A signature does not replace this. Both broken updates had a genuine signed kernel, so only the rollback saved the device. The main limit is that a system that hangs is never reset, because there is no watchdog.

## Interview questions

1. **Why does the boot counter live in flash and not in RAM?** It has to survive the resets and power cuts it is counting.
2. **Why does U-Boot count, and not Linux?** A system that crashes early cannot record its own failure. U-Boot counts before it hands over control, so silence counts as a failure.
3. **What happens if `boot-ok` clears the counter too early?** A system that fails later is already confirmed, so U-Boot keeps starting the broken slot.
4. **Can a good update be rolled back?** Yes. Three power cuts before `boot-ok` runs look the same as three crashes. That is the safe mistake: the old system still works and the update can be run again.
5. **Why A/B and not one slot with a recovery system?** The running system is never touched, so the device stays usable during the update and returns to a complete, known system. The cost is storage for a second system. With little flash and some downtime allowed, recovery is the better choice.

## Next steps

- Done in [L3b](../L3b/README.md): the root filesystem is protected by dm-verity, with its root hash under the FIT signature.
- Count failed boots outside an update too. Today a slot that breaks later restarts forever.
- Sign the update package. The checksum catches damage, not a malicious image.
- Start a hardware watchdog in U-Boot, so that a system that hangs is reset and counted.
- Protect U-Boot's settings and prompt: whoever can write the flash or use the console can change the boot command.
- Refuse older signed versions (rollback protection).
