#!/bin/sh
# Write a new system to the slot that is not running, then have U-Boot try it.
#   ab-update BOOT SHA256 ROOT SHA256
#     BOOT  fitImage: the signed kernel and initramfs
#     ROOT  .ext4.verity: the root filesystem with its hash tree
#   Each is a file, or a disk that holds one. They must come from the same build: the initramfs in
#   BOOT holds the root hash of ROOT.
# The running slot is never touched. U-Boot's settings change last, in one write, so a power
# cut before that point leaves the device on the running slot.
set -eu

die() { echo "ab-update: $1" >&2; exit 1; }
sum() { sha256sum | cut -d' ' -f1; }
partition() { readlink -f "/dev/disk/by-partlabel/$1"; }

# check IMAGE SHA256 PARTITION: everything that can be checked before writing
check() {
    [ -r "$1" ] || die "cannot read $1"
    [ -b "$3" ] || die "no partition for slot $target"
    ! grep -q "^$3 " /proc/mounts || die "$3 is mounted"
    size=$(wc -c < "$1")
    room=$(($(cat "/sys/class/block/${3##*/}/size") * 512))
    [ $((size % 1024)) = 0 ] || die "$1 is $size bytes, not a whole number of 1 KB blocks"
    [ "$size" -gt 0 ] && [ "$size" -le "$room" ] || die "$1 is $size bytes, $3 holds $room"
    [ "$(sum < "$1")" = "$2" ] || die "wrong checksum for $1, nothing written"
}

# write IMAGE SHA256 PARTITION
write() {
    size=$(wc -c < "$1")
    echo "ab-update: writing $size bytes to $3"
    dd if="$1" of="$3" bs=1M || die "write failed, still on slot $running"
    # BusyBox sync does not report errors, so read it back from the disk, not from memory
    sync
    echo 3 > /proc/sys/vm/drop_caches
    [ "$(dd if="$3" bs=1024 count=$((size / 1024)) 2>/dev/null | sum)" = "$2" ] || die "$3 reads back wrong, still on slot $running"
}

[ $# = 4 ] || die "usage: ab-update BOOT SHA256 ROOT SHA256"

running=$(sed -n 's/.*root=PARTLABEL=root\([AB]\) .*/\1/p' /proc/cmdline)
case $running in
    A) target=B ;;
    B) target=A ;;
    *) die "cannot tell which slot is running" ;;
esac
[ "$(fw_printenv -n upgrade_available)" != 1 ] || die "slot $running is still on trial, or an update is waiting for a reboot"

boot=$(partition "boot$target")
root=$(partition "root$target")
check "$1" "$2" "$boot"
check "$3" "$4" "$root"

echo "ab-update: running from slot $running, updating slot $target"
write "$3" "$4" "$root"
write "$1" "$2" "$boot"

fw_setenv boot_slot "$target" upgrade_available 1 bootcount 0 || die "cannot save U-Boot's settings"
echo "ab-update: slot $target is ready, reboot to try it"
