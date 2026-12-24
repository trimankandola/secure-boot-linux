#!/bin/sh
# Write a new root filesystem to the slot that is not running, then have U-Boot try it.
#   ab-update IMAGE SHA256        IMAGE is a .ext4 file, or a disk that holds one
# The running slot is never touched. U-Boot's settings change last, in one write, so a power
# cut before that point leaves the device on the running slot.
set -eu

die() { echo "ab-update: $1" >&2; exit 1; }
sum() { sha256sum | cut -d' ' -f1; }

[ $# = 2 ] || die "usage: ab-update IMAGE SHA256"
image=$1
want=$2
[ -r "$image" ] || die "cannot read $image"

running=$(sed -n 's/.*root=PARTLABEL=root\([AB]\) .*/\1/p' /proc/cmdline)
case $running in
    A) target=B ;;
    B) target=A ;;
    *) die "cannot tell which slot is running" ;;
esac
[ "$(fw_printenv -n upgrade_available)" != 1 ] || die "slot $running is still on trial, or an update is waiting for a reboot"

part=$(readlink -f "/dev/disk/by-partlabel/root$target")
[ -b "$part" ] || die "no partition for slot $target"
! grep -q "^$part " /proc/mounts || die "$part is mounted"

size=$(wc -c < "$image")
room=$(($(cat "/sys/class/block/${part##*/}/size") * 512))
[ $((size % 1024)) = 0 ] || die "$image is not an ext4 image: $size bytes is not a whole number of 1 KB blocks"
[ "$size" -gt 0 ] && [ "$size" -le "$room" ] || die "image is $size bytes, slot $target holds $room"
[ "$(sum < "$image")" = "$want" ] || die "wrong checksum, nothing written"

echo "ab-update: running from slot $running, writing $size bytes to slot $target ($part)"
dd if="$image" of="$part" bs=1M || die "write failed, still on slot $running"
# BusyBox sync does not report errors, so read the slot back from the disk, not from memory
sync
echo 3 > /proc/sys/vm/drop_caches
[ "$(dd if="$part" bs=1024 count=$((size / 1024)) 2>/dev/null | sum)" = "$want" ] || die "slot $target reads back wrong, still on slot $running"

fw_setenv boot_slot "$target" upgrade_available 1 bootcount 0 || die "cannot save U-Boot's settings"
echo "ab-update: slot $target is ready, reboot to try it"
