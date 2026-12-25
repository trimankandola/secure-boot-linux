#!/bin/sh
# Unlock the encrypted folder /data/secure with the key from a second disk, a stand-in for a key kept by OP-TEE.
# No key: the folder stays locked, but the system is healthy, because the other slot would not have the key either.
# No key while an update is on trial: fail if the folder is encrypted, because the new version may be what lost the key.
# A key that does not work: always fail, so that boot-ok can send a bad update back.
set -eu

dir=/data/secure
keydisk=/dev/disk/by-id/virtio-datakey

fail() { echo "data-unlock: $1"; exit 1; }
# The key goes straight from the disk into the kernel: never into a file, an argument or the log
readkey() { dd if="$keydisk" bs=64 count=1 2>/dev/null; }
policy() { fscryptctl get_policy "$dir" 2>/dev/null | sed -n 's/.*Master key identifier: //p'; }

grep -q " /data ext4 rw" /proc/mounts || fail "/data is not mounted"

tries=0
while [ ! -b "$keydisk" ] && [ "$tries" -lt 5 ]; do sleep 1; tries=$((tries + 1)); done
if [ ! -b "$keydisk" ]; then
    if [ -n "$(policy)" ] && [ "$(fw_printenv -n upgrade_available)" != 0 ]; then
        fail "no key during an update, $dir stays locked"
    fi
    echo "data-unlock: no key, $dir stays locked"
    exit 0
fi
[ "$(readkey | tr -d '\000' | wc -c)" -gt 0 ] || fail "the key disk is empty"
id=$(readkey | fscryptctl add_key /data) || fail "the kernel did not accept the key"

# First use. The kernel only encrypts an empty folder, so existing files can never be left readable by mistake.
mkdir -p "$dir"
if [ -z "$(policy)" ]; then
    fscryptctl set_policy "$id" "$dir" || fail "$dir is not encrypted and cannot be"
    chmod 700 "$dir"
    sync
    echo "data-unlock: $dir is now encrypted"
fi

if [ "$(policy)" != "$id" ]; then
    fscryptctl remove_key "$id" /data || true
    fail "wrong key, $dir stays locked"
fi
echo "data-unlock: $dir is unlocked"
