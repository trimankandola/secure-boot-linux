#!/usr/bin/env bash
# Get Yocto's layers in the versions this project was tested with, and set up the build folder.
#   setup.sh [YOCTO_DIR] [KEY_DIR]      defaults: ~/yocto and ~/lab3/keys
# Never changes a layer that is already there, and can be run again.
set -euo pipefail

repo=$(cd "$(dirname "$0")/.." && pwd)
yocto=$(realpath -m "${1:-$HOME/yocto}")
keys=$(realpath -m "${2:-$HOME/lab3/keys}")

layers="
poky              https://git.yoctoproject.org/poky                    e306fa0fec72c6182e3e514ed3d1959ecaee8432
meta-arm          https://git.yoctoproject.org/meta-arm                0a4b911d9fd63ab29c4532a907fae3282dbdcfe4
meta-openembedded https://git.openembedded.org/meta-openembedded       4cfdccb464215941c86909ed2539908d6e264adb
meta-security     https://git.yoctoproject.org/meta-security           12c1ddce4f839e37fd0de32f51edaf932c039286
"

missing=
for tool in git python3 dtc mkimage openssl zstd gcc chrpath; do
    command -v "$tool" >/dev/null || missing="$missing $tool"
done
python3 -c 'import pexpect' 2>/dev/null || missing="$missing python3-pexpect"
[ -z "$missing" ] || { echo "setup: please install first:$missing (see docs/BUILD.md)" >&2; exit 1; }

mkdir -p "$yocto"
while read -r name url commit; do
    [ -n "$name" ] || continue
    if [ ! -e "$yocto/$name" ]; then
        echo "setup: getting $name"
        git clone -q -b scarthgap "$url" "$yocto/$name"
        git -C "$yocto/$name" -c advice.detachedHead=false checkout -q "$commit"
    elif [ "$(git -C "$yocto/$name" rev-parse HEAD)" != "$commit" ]; then
        echo "setup: $yocto/$name is there in another version than $commit; not touched" >&2
        exit 1
    fi
done <<< "$layers"

cd "$yocto"
set +u  # Yocto's script uses unset variables
. poky/oe-init-build-env build >/dev/null
set -u

bitbake-layers add-layer ../meta-arm/meta-arm-toolchain ../meta-arm/meta-arm ../meta-openembedded/meta-oe \
    ../meta-security "$repo/meta-triman" >/dev/null
if ! grep -q '^require conf/secure-boot.conf' conf/local.conf; then
    printf '\n# secure-boot-linux\nrequire conf/secure-boot.conf\nFIT_SIGN_KEYDIR = "%s"\n' "$keys" >> conf/local.conf
fi

echo "setup: ready"
echo "  build folder: $yocto/build"
[ -f "$keys/dev.key" ] && echo "  signing key:  $keys" || echo "  signing key:  none yet, run scripts/signing-key.sh create $keys"
