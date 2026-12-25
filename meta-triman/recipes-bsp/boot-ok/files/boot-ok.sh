#!/bin/sh
# Tell U-Boot that this boot worked, so that it keeps the slot after an update.
# During an update an unhealthy system reboots: U-Boot counts the try and goes back after bootlimit.

fail() {
    echo "boot-ok: unhealthy: $1"
    if [ "$trial" = 1 ]; then
        echo "boot-ok: update in progress, rebooting (try $(fw_printenv -n bootcount))"
        systemctl reboot
    fi
    exit 1
}

# If the settings cannot be read, do nothing: U-Boot's counter still decides.
trial=$(fw_printenv -n upgrade_available) || { echo "boot-ok: cannot read U-Boot's settings"; exit 1; }
slot=$(fw_printenv -n boot_slot)

failed=$(systemctl list-units --state=failed --plain --no-legend | cut -d' ' -f1 | tr '\n' ' ')
[ -z "$failed" ] || fail "failed units: $failed"
grep -q " /data ext4 rw" /proc/mounts || fail "/data is not mounted"
grep -q "root=PARTLABEL=root$slot " /proc/cmdline || fail "not running from slot $slot"
# "V" means that no block read so far was corrupted
grep -q "^/dev/mapper/rootfs / " /proc/mounts || fail "the root filesystem is not checked by dm-verity"
dmsetup status rootfs | grep -q " verity V" || fail "dm-verity found a corrupted block"

if [ "$trial" = 1 ]; then
    # One write for both settings, so a power cut cannot leave only one of them changed
    fw_setenv upgrade_available 0 bootcount 0 || fail "cannot save U-Boot's settings"
    echo "boot-ok: update confirmed, keeping slot $slot"
else
    echo "boot-ok: slot $slot is healthy, no update in progress"
fi
