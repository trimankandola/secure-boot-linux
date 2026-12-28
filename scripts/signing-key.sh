#!/usr/bin/env bash
# The key that signs the boot file, and the device tree that gives U-Boot the public half of it.
#   signing-key.sh create KEY_DIR                 make a new key (never replaces one)
#   signing-key.sh dtb KEY_DIR YOCTO_DIR OUTPUT   after the first build: QEMU's device tree plus the public key
# For development only. The private key is a plain file; a product keeps it in a hardware module.
set -euo pipefail

usage() { sed -n '3,4s/^# *//p' "$0" >&2; exit 2; }

create() {
    [ ! -e "$1/dev.key" ] || { echo "signing-key: $1/dev.key exists, nothing changed" >&2; exit 1; }
    umask 077
    mkdir -p "$1"
    openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out "$1/dev.key" 2>/dev/null
    openssl req -batch -new -x509 -days 3650 -key "$1/dev.key" -out "$1/dev.crt" -subj "/CN=secure-boot-dev"
    echo "signing-key: new key in $1. Keep it out of the repository."
}

dtb() {
    keys=$(realpath "$1") yocto=$(realpath "$2") output=$(realpath -m "$3")
    [ -f "$keys/dev.key" ] || { echo "signing-key: no key in $keys" >&2; exit 1; }
    work=$(mktemp -d)
    trap 'rm -r "$work"' EXIT

    # QEMU writes its device tree and stops
    (cd "$yocto" && set +u && . poky/oe-init-build-env build >/dev/null &&
        runqemu nographic slirp qemuparams="-machine dumpdtb=$work/qemu.dtb") >"$work/log" 2>&1 </dev/null || true
    [ -s "$work/qemu.dtb" ] || { cat "$work/log" >&2; echo "signing-key: QEMU gave no device tree. Is the image built?" >&2; exit 1; }

    # mkimage writes the public key into a device tree when it signs something, so sign a small dummy
    echo dummy > "$work/dummy"
    cat > "$work/dummy.its" <<ITS
/dts-v1/;
/ {
    description = "Only signed to get the public key";
    #address-cells = <1>;
    images {
        kernel-1 {
            data = /incbin/("$work/dummy");
            type = "kernel"; arch = "arm64"; os = "linux"; compression = "none";
            load = <0>; entry = <0>;
            hash-1 { algo = "sha256"; };
        };
    };
    configurations {
        default = "conf-1";
        conf-1 {
            kernel = "kernel-1";
            signature-1 { algo = "sha256,rsa2048"; key-name-hint = "dev"; sign-images = "kernel"; };
        };
    };
};
ITS
    # -r: U-Boot must refuse everything that is not signed with this key
    mkimage -f "$work/dummy.its" -k "$keys" -K "$work/qemu.dtb" -r "$work/dummy.itb" >/dev/null
    [ "$(fdtget "$work/qemu.dtb" /signature/key-dev required)" = conf ] || { echo "signing-key: the key is not marked as required" >&2; exit 1; }
    dtc -q -I dtb -O dtb -o "$output" "$work/qemu.dtb"
    echo "signing-key: $output holds the public key, marked as required"
}

case "${1:-}" in
    create) [ $# = 2 ] || usage; create "$2" ;;
    dtb) [ $# = 4 ] || usage; dtb "$2" "$3" "$4" ;;
    *) usage ;;
esac
