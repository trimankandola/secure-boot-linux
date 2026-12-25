# L3b dm-verity notes

## Step 1: a hash tree by hand
On the PC, not on the device. `veritysetup` made a hash tree for the 128 MB root filesystem: 131278 data blocks of 1 KB, then 1026, 9 and 1 hash blocks of 4 KB. The tree is 4.2 MB, about 3% of the image. `verity_tree.py` calculates the same root hash with plain SHA-256. Evidence: `logs/01-hash-tree-by-hand.log`
One changed byte: the check fails at exactly that block (position 67108864 = 65536 x 1024).
A new tree for the changed image does not help, because its root hash is different: "Verification of root hash failed". So only the root hash needs protecting, and that is the signature's job.

## Step 2: read-only root filesystem, still without verity
Yocto's `read-only-rootfs` image feature is on, and U-Boot now passes `ro` instead of `rw`. Nothing else had to change: systemd's `volatile-binds` already puts `/var/lib`, `/var/cache` and `/var/spool` in memory when `/` is read-only.
Why it is needed: one boot with a writable root changed 267 of slot A's 65536 blocks (4 KB each). With a read-only root it changed 0, while `/data` changed by 10 in the same run. Verity would have refused those 267 blocks. The two runs used different builds of the image. Evidence: `logs/04-bytes-changed-by-one-boot.log`, `logs/03a-writable-root.log`, `logs/03b-read-only-root.log`
The A/B flow still works: an update in slot B was confirmed, and `ab-update` wrote slot A from there. Evidence: `logs/03c-update-with-read-only-slots.log`
The price: logs and everything else in `/var` are gone after a reboot. Only `/data` and U-Boot's settings stay.

## Step 3: dm-verity in the kernel, and an initramfs that uses it
One line turns on the kernel's dm-verity feature. Three lines in `local.conf` make the hash tree: the class `dm-verity-img`, the image, and its type (`ext4`). The build took 9.5 minutes. Evidence: `logs/05-build-dm-verity.log`
The initramfs (10 MB packed) holds the root hash of the image it was built with. Evidence: `logs/06a-initramfs-contents.log`
Tested on its own, with QEMU starting the kernel directly, so WITHOUT U-Boot and signatures (`initramfs_test.py`). The untouched image reaches the login prompt on `/dev/mapper/rootfs`. A changed hash tree and a missing partition both panic and restart. Evidence: `logs/06-initramfs-*.log`
The signed kernel left the root filesystem, because its initramfs holds that filesystem's root hash. Until step 4 the new disk image has no signed kernel and cannot boot through U-Boot.

## Step 4: one signature over the kernel and the initramfs
New layout: bootA, bootB (64 MB each), rootA, rootB (256 MB each), data. A boot partition holds the signed FIT raw, without a filesystem. The build order is root filesystem, hash tree, initramfs, FIT, disk image. Evidence: `logs/07-build-signed-layout.log`, `logs/08-signed-fit-on-host.log`
`bootm` now gets the FIT twice, for the kernel and for the initramfs. The old `-` means "no initramfs". U-Boot checks the signature again when it loads the initramfs.
Both slots boot with `/` on the verity device. Evidence: `logs/09a-signed-slot-a.log`, `logs/09b-signed-slot-b.log`. In 09b `boot-ok` reports "not running from slot A", because the test chose slot B without saving it.
One byte changed in the initramfs: signature OK, then "Bad hash value for 'hash-1'". The stored hash corrected too: "Failed to verify required signature". The signature covers the hashes, and the hashes cover the data. Evidence: `logs/09c-*.log`, `logs/09d-*.log`
`ab-update` still writes only the root filesystem, so it must not be used until step 6.

## Step 5: verity's state on the running device
Both slots boot through the signed chain, all services healthy. `veritysetup status rootfs` says "verified" for `/dev/vda3` (slot A) and `/dev/vda4` (slot B). The root hash in `dmsetup table` is the one from the build. Evidence: `logs/12a-verity-slot-a.log`, `logs/12b-verity-slot-b.log`
"V" in `dmsetup status` means that no check has failed so far, not that the whole disk was checked (`verity_status` in the kernel's `dm-verity-target.c`). Reading the whole device (98 MB) took 3.7 s and it stayed "V".
The table has no option after the salt, so a corrupted block gives an I/O error, the default. Step 7 decides if that is what we want.
`boot-ok` now needs verity on and "V". Without the initramfs it reports "the root filesystem is not checked by dm-verity". This catches mistakes, not an attacker who also controls the root filesystem. Evidence: `logs/12c-no-verity-is-unhealthy.log`

## Step 6: ab-update writes the boot and the root partition
New usage: `ab-update BOOT SHA256 ROOT SHA256`. It checks both images before it writes anything, writes both to the other slot, reads both back, and switches the slot last.
Good update from version 1 to 2: A to B and B to A both boot, get confirmed, and keep `/data`. Evidence: `logs/14a-good-update-a-to-b.log`, `logs/14e-good-update-b-to-a.log`
Each boot image holds its own root hash and only matches its own root image, so two slots can hold different versions: the stretch goal of this lab. Evidence: `logs/14f-root-hash-per-version.log`
Mismatched pairs (new root + old boot, and the reverse): U-Boot accepts the FIT, because its signature is valid. The initramfs then finds "metadata block 24978 is corrupted", which is the top of the hash tree. Three tries, then back to slot A. Evidence: `logs/14b-new-root-old-boot.log`, `logs/14c-new-boot-old-root.log`
Wrong checksum, swapped images and missing arguments are refused with nothing written. Evidence: `logs/14d-refused-inputs.log`
Not covered: a matching pair of an older version is accepted, because its signature is valid too. Stopping that needs a version counter the attacker cannot turn back.

## Step 7: one changed byte in a root filesystem
`flip_byte.py` changes one bit of one file straight on the disk image. Evidence: `logs/15-changed-bytes.log`
Unused file (`pmu-hello`): the device boots and `boot-ok` is happy, because nobody has read the block. Reading the file gives "data block 9538 is corrupted" and "Input/output error", and the status changes from V to C. The other file read afterwards is fine, the system stays up, and a second `boot-ok` reports the corruption. Evidence: `logs/15a-unused-file.log`
`systemd` itself: the kernel cannot give it the block, so it is killed (exit code 0x87 = SIGBUS) and the kernel panics and restarts. During an update: three tries, then back to slot A. Evidence: `logs/15c-systemd-during-update.log`
Without an update it restarts again and again, see issue 10. Evidence: `logs/15b-systemd-no-update.log`
The "restart" policy (`--restart-on-corruption`) turns the first case into a restart as soon as the file is read. Tested with QEMU starting the kernel directly, WITHOUT U-Boot and signatures. Evidence: `logs/16-restart-policy-*.log`
Choice: keep the default, an I/O error. Corrupted data is never used either way, and one damaged block in an unimportant file does not restart the whole device. Damage to an important file still ends in a restart.

## Step 8: README commands
The update and tamper commands in the README were run once as written, on the final build. Evidence: `logs/17a-readme-update.log`, `logs/17b-readme-tamper.log`
`docs/AB/README.md` now shows the new layout and the new `ab-update` usage.

## Checkpoint experiment: a read-write mount without any edits
Slot B mounted slot A's root partition read-write, listed it and unmounted it. That changed 6 blocks, the first one block 1, where ext4 keeps its superblock. Slot A then did not boot: "data block 1 is corrupted", "unable to read superblock", panic, restart, again and again, because no update was in progress. Evidence: `logs/18a-mount-read-write.log`, `logs/18b-blocks-changed.log`, `logs/18c-slot-a-after-mount.log`
