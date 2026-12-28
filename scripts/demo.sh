#!/usr/bin/env bash
# Shows the whole project on a virtual device, in six scenes that check themselves.
#   demo.sh build    build version 1 for the device and version 2 as the update
#   demo.sh          run the demo
# Works on copies in ~/demo. Every run has its own log folder there. Other folders: DEMO_DIR, YOCTO_DIR, QEMU_KEY_DTB.
set -uo pipefail

repo=$(cd "$(dirname "$0")/.." && pwd)
work=${DEMO_DIR:-$HOME/demo}
yocto=${YOCTO_DIR:-$HOME/yocto}
key_dtb=${QEMU_KEY_DTB:-$HOME/lab3/qemu-key.dtb}
logs=$work/logs-$(date +%Y%m%d-%H%M%S)
image=core-image-minimal-qemuarm64-secureboot.rootfs

die() { echo "demo: $1" >&2; exit 1; }

build() {
    mkdir -p "$work"
    echo 'AB_IMAGE_VERSION = "2"' > "$work/version2.conf"
    set +u
    cd "$yocto" && . poky/oe-init-build-env build >/dev/null || die "no Yocto build folder in $yocto, see docs/BUILD.md"
    set -u
    images=tmp/deploy/images/qemuarm64-secureboot
    for version in 2 1; do  # version 1 last, so that it stays in the build folder
        echo "demo: building version $version"
        if [ $version = 2 ]; then bitbake -R "$work/version2.conf" core-image-minimal; else bitbake core-image-minimal; fi ||
            die "the build failed"
        cp "$images/fitImage" "$work/boot-v$version.img"
        cp "$images/$image.ext4.verity" "$work/root-v$version.img"
    done
    cp --sparse=always "$images/$image.wic" "$work/device.wic"
    echo "demo: ready, now run scripts/demo.sh"
}

# --- the device -------------------------------------------------------------------------------------------------------

# extra_disk FILE NAME PCI_ADDRESS
extra_disk() { echo "-drive file=$1,if=none,id=$2,format=raw,readonly=on -device virtio-blk-pci,drive=$2,serial=$2,addr=$3"; }
key_disk() { extra_disk "$work/data-key.img" datakey 0x10; }
update_disks() { echo "$(key_disk) $(extra_disk "$1" newboot 0x11) $(extra_disk "$2" newroot 0x12)"; }
sha() { sha256sum < "$1" | cut -d' ' -f1; }

device() {  # device LOG_NAME ARGUMENTS...
    local name=$1; shift
    "$repo/scripts/qemu-run.py" --yocto "$yocto" --dtb "$key_dtb" --cmd-timeout 150 --log "$logs/$name.log" "$@" > "$logs/$name.result" 2>&1
}

wait_for_boot_ok='for i in $(seq 90); do s=$(systemctl show -p ActiveState --value boot-ok); case $s in active|failed) break;; esac; sleep 1; done; true'
diary=/data/secure/diary.txt

# change_byte DISK OFFSET: flip one bit, and prove it
change_byte() {
    python3 - "$1" "$2" <<'P'
import sys
with open(sys.argv[1], "r+b") as disk:
    disk.seek(int(sys.argv[2])); old = disk.read(1)
    disk.seek(int(sys.argv[2])); disk.write(bytes([old[0] ^ 1])); disk.flush()
    disk.seek(int(sys.argv[2])); new = disk.read(1)
assert new != old
print(f"byte {sys.argv[2]} changed from 0x{old.hex()} to 0x{new.hex()}")
P
}
partition_start() { /sbin/sfdisk -d "$1" | sed -n "s/.*start= *\([0-9]*\).*name=\"$2\".*/\1/p"; }

# --- checks -----------------------------------------------------------------------------------------------------------

ok() { printf '   ok      %-46s %s\n' "$1" "${2:-}" | sed 's/ *$//'; }
failed() { printf '   FAILED  %s\n' "$1"; }

# expect LOG_NAME TEXT PATTERN: the pattern must be in the log. The first line, our own command, does not count.
expect() {
    local line
    # Not "grep -m1": it stops early, tail then fails with a long log, and pipefail turns a match into an error
    line=$(tail -n +2 "$logs/$1.log" 2>/dev/null | grep -aE -- "$3" | sed -n 1p)
    if [ -n "$line" ]; then
        ok "$2" "$(sed -E 's/^\[ *[0-9.]+\] ?//; s/^[a-z-]+\[[0-9]+\]: //; s/^ +//' <<< "$line" | cut -c1-80)"
    else
        failed "$2"
    fi
}
finished() { if grep -q '^RESULT: ok' "$logs/$1.result"; then ok "the device ran as planned"; else failed "$(head -1 "$logs/$1.result")"; fi; }

# --- the scenes -------------------------------------------------------------------------------------------------------

scene_1() {
    device 1-signed-start --disk "$work/story.wic" --persist --flash "$work/story.flash" --qemu-params "$(key_disk)" \
        --cmd "$wait_for_boot_ok" --cmd 'dmsetup status rootfs' \
        --cmd "echo 'SECRET-OF-THE-DEMO pin=4711' > $diary; echo NOT-A-SECRET > /data/plain.txt; sync; cat $diary" \
        --cmd 'optee_example_hello_world' \
        --cmd 'demo-wait wait > /tmp/w & sleep 2' --cmd monitor:system_powerdown --cmd 'sleep 1; cat /tmp/w'
    finished 1-signed-start
    expect 1-signed-start "U-Boot accepts the signature" 'Verifying Hash Integrity \.\.\. sha256,rsa2048:dev\+ OK'
    expect 1-signed-start "dm-verity checks the root filesystem" '^0 [0-9]+ verity V'
    expect 1-signed-start "the health check is happy" 'boot-ok: slot A is healthy'
    expect 1-signed-start "the encrypted folder is unlocked" 'data-unlock: /data/secure is unlocked'
    expect 1-signed-start "an application inside OP-TEE answers" '^TA incremented value to 43'
    expect 1-signed-start "a button press wakes up a program" '^interrupt 1, woken up'
}

scene_2() {
    local disk=$work/changed-kernel.wic
    cp --sparse=always "$work/device.wic" "$disk"
    change_byte "$disk" $(($(partition_start "$disk" bootA) * 512 + 10000000)) | sed 's/^/   /'
    device 2-changed-kernel --disk "$disk" --until uboot --uboot-cmd 'run ab_boot'
    finished 2-changed-kernel
    expect 2-changed-kernel "U-Boot notices" "Bad hash value for 'hash-1' hash node in 'kernel-1'"
    expect 2-changed-kernel "and does not start it" 'A/B: slot A did not boot'
}

scene_3() {
    local disk=$work/changed-file.wic
    cp --sparse=always "$work/device.wic" "$disk"
    python3 "$repo/docs/L3b/flip_byte.py" "$disk" rootA /usr/bin/pmu-hello | sed 's/^/   /'
    device 3-changed-file --disk "$disk" --cmd 'dmsetup status rootfs' --cmd 'cat /usr/bin/pmu-hello > /dev/null; true' --cmd 'dmsetup status rootfs'
    finished 3-changed-file
    expect 3-changed-file "the device starts, nothing noticed yet" '^0 [0-9]+ verity V'
    expect 3-changed-file "the kernel notices when the file is read" 'verity: .*data block [0-9]+ is corrupted'
    expect 3-changed-file "the program gets an error, not wrong data" 'cat: .*Input/output error|cat: .*I/O error'
    expect 3-changed-file "the status says corrupted" '^0 [0-9]+ verity C'
}

scene_4() {
    local disk=$work/stolen.wic
    cp --sparse=always "$work/story.wic" "$disk"
    if grep -aq NOT-A-SECRET "$disk"; then ok "searching the disk finds the normal file"; else failed "the search does not even find the normal file"; fi
    if grep -aq SECRET-OF-THE-DEMO "$disk"; then failed "the secret is readable on the disk"; else ok "but not the secret"; fi
    device 4-stolen-disk --disk "$disk" --cmd "$wait_for_boot_ok" --cmd 'ls /data/secure; cat /data/secure/*; true'
    finished 4-stolen-disk
    expect 4-stolen-disk "without the key, the name is scrambled" '^[A-Za-z0-9_-]{40,}$'
    expect 4-stolen-disk "and the file cannot be opened" 'cat: .*Required key not available'
}

scene_5() {
    device 5-good-update --disk "$work/story.wic" --persist --flash "$work/story.flash" --qemu-params "$(update_disks "$work/boot-v2.img" "$work/root-v2.img")" \
        --cmd "$wait_for_boot_ok" \
        --cmd "ab-update /dev/disk/by-id/virtio-newboot $(sha "$work/boot-v2.img") /dev/disk/by-id/virtio-newroot $(sha "$work/root-v2.img")" \
        --cmd reboot --cmd "$wait_for_boot_ok" --cmd "echo now version \$(cat /etc/image-version); cat $diary"
    finished 5-good-update
    expect 5-good-update "slot B gets a trial start" 'A/B: booting slot B \(upgrade_available=1, bootcount=1\)'
    expect 5-good-update "the new version confirms itself" 'boot-ok: update confirmed, keeping slot B'
    expect 5-good-update "it is really version 2" '^now version 2'
    expect 5-good-update "and can still read the old secret" '^SECRET-OF-THE-DEMO pin=4711'
}

scene_6() {
    # A bad update: the boot file of version 1 with the root filesystem of version 2. The root hash does not fit.
    device 6-bad-update --disk "$work/story.wic" --persist --flash "$work/story.flash" --reboots 3 --qemu-params "$(update_disks "$work/boot-v1.img" "$work/root-v2.img")" \
        --cmd "$wait_for_boot_ok" \
        --cmd "ab-update /dev/disk/by-id/virtio-newboot $(sha "$work/boot-v1.img") /dev/disk/by-id/virtio-newroot $(sha "$work/root-v2.img")" \
        --cmd reboot --cmd "$wait_for_boot_ok" --cmd "echo now version \$(cat /etc/image-version) in slot \$(fw_printenv -n boot_slot); cat $diary"
    finished 6-bad-update
    expect 6-bad-update "slot A gets three tries" 'A/B: booting slot A \(upgrade_available=1, bootcount=3\)'
    expect 6-bad-update "U-Boot gives up on it" 'A/B: too many failed boots, going back to slot B'
    expect 6-bad-update "the device works again by itself" '^now version 2 in slot B'
    expect 6-bad-update "and the secret is still there" '^SECRET-OF-THE-DEMO pin=4711'
}

titles=("" "A signed start" "Somebody changes the kernel" "Somebody changes a system file" "Somebody steals the disk" "A good update" "A bad update")

# Scenes that do not depend on each other run together, and are shown in order
play() {
    local n
    for n in "$@"; do "scene_$n" > "$logs/$n-scene.txt" 2>&1 & done
    wait
    for n in "$@"; do echo; echo "$n. ${titles[$n]}"; cat "$logs/$n-scene.txt"; done
}

run() {
    local file checks bad start=$SECONDS
    for file in device.wic boot-v1.img boot-v2.img root-v2.img; do
        [ -f "$work/$file" ] || die "$work/$file is missing, run: scripts/demo.sh build"
    done
    [ -f "$key_dtb" ] || die "$key_dtb is missing, see step 4 in docs/BUILD.md"
    mkdir -p "$logs"
    cp --sparse=always "$work/device.wic" "$work/story.wic"
    head -c 67108864 /dev/zero | tr '\0' '\377' > "$work/story.flash"
    # A new key for the encrypted folder each time. It only exists for this demo.
    (umask 077; head -c 64 /dev/urandom > "$work/data-key.img"; truncate -s 4096 "$work/data-key.img")

    echo "Six scenes on a virtual device. Logs: $logs"
    play 1 2 3
    play 4 5
    play 6
    checks=$(cat "$logs"/*-scene.txt | grep -cE '^   (ok|FAILED)')
    bad=$(cat "$logs"/*-scene.txt | grep -c '^   FAILED')
    echo
    echo "$((checks - bad)) of $checks checks passed, $((SECONDS - start)) seconds"
    [ "$bad" = 0 ]
}

case "${1:-run}" in
    build) build ;;
    run) run ;;
    *) sed -n '2,5s/^# *//p' "$0" >&2; exit 2 ;;
esac
