# L3: U-Boot verifies a signed FIT and refuses tampered ones

## What it does

U-Boot checks an RSA-2048 signature and a SHA-256 hash before it starts the kernel. A correctly signed image boots to login; both tampered images are refused and no kernel starts.

This is a manual `bootm` demo. The default boot path does **not** use the signed FIT yet: it starts an unsigned kernel.

> Update from the [A/B lab](../AB/README.md): the default boot now loads only a signed FIT. That lab also found that U-Boot accepted unsigned kernels in the old `uImage` format, and closed it. The good and tampered boots below were run again with the new U-Boot ([good](../AB/logs/38a-l3-good-fit.log), [tampered](../AB/logs/38b-l3-tampered-fit.log)).

## How it works

```mermaid
flowchart LR
  KEY["Public key in U-Boot's device tree<br/>required = conf"] --> SIG
  subgraph FIT["Signed FIT (image.itb)"]
    SIG[RSA signature] -->|covers| CONF[conf-1 and the hash-1 node]
    CONF -->|SHA-256 must match| KERNEL[kernel data]
  end
  KERNEL --> LINUX[Linux boots]
```

1. `mkimage` hashes the kernel, signs the configuration together with the kernel's hash node, and writes the public key into a device tree.
2. QEMU loads the FIT into RAM at `0x50000000` and hands that device tree to U-Boot.
3. The key is marked `required = "conf"`, so `bootm` refuses any configuration without a valid signature from it. If the key is missing, U-Boot skips the signature check.
4. `bootm` checks the signature first, then the kernel's hash.
5. The signature does not cover the kernel bytes directly. It covers their hash, and the hash covers the bytes.

## How to run

Create the inputs in `~/lab3`. These are the original commands from October. They have not been re-run since, so a rebuild from scratch is **not verified**. The key stays outside the repo.

```bash
mkdir -p ~/lab3/keys && cd ~/lab3
openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out keys/dev.key
openssl req -batch -new -x509 -key keys/dev.key -out keys/dev.crt -subj "/CN=lab-l3-dev"
cp -L ~/yocto/build/tmp/deploy/images/qemuarm64-secureboot/Image .
cp ~/secure-boot-linux/docs/L3/fit.its .

# QEMU's own device tree, which will carry the public key
(cd ~/yocto && source poky/oe-init-build-env build && \
  runqemu nographic slirp qemuparams="-machine dumpdtb=$HOME/lab3/qemu.dtb")

mkimage -f fit.its -k keys -K qemu.dtb -r image.itb   # sign; -r marks the key as required
dtc -q -I dtb -O dtb -o qemu-key.dtb qemu.dtb         # drop the 1 MB of padding

cp image.itb image-bad.itb                            # tampered copy: change one kernel byte
printf '\xff' | dd of=image-bad.itb bs=1 seek=65536 conv=notrunc
```

For the two extra tests, make a tampered image with a matching hash, and a device tree without the key:

```bash
cp image-bad.itb image-bad-rehashed.itb
dumpimage -T flat_dt -p 0 -o kernel-bad.bin image-bad.itb
fdtput -t bx image-bad-rehashed.itb /images/kernel-1/hash-1 value \
  $(sha256sum kernel-bad.bin | cut -c1-64 | sed 's/../& /g')
cp qemu-key.dtb qemu-nokey.dtb && fdtput -r qemu-nokey.dtb /signature
```

Boot the good image (use `image-bad.itb` with `--until uboot` and no `--cmd` for the tampered one):

```bash
cd ~/secure-boot-linux
scripts/qemu-run.py --log good.log \
  --qemu-params="-dtb $HOME/lab3/qemu-key.dtb -device loader,file=$HOME/lab3/image.itb,addr=0x50000000,force-raw=on" \
  --uboot-cmd 'fdt addr ${fdtcontroladdr}' \
  --uboot-cmd 'bootm 0x50000000#conf-1 - ${fdtcontroladdr}' \
  --cmd 'uname -a'
```

## Evidence

| Test | Expected | Actual | Log |
|---|---|---|---|
| Good FIT | verified, boots to login | signature OK, hash OK, login | [01d](logs/01d-good-boot.log) |
| One kernel byte changed | refused | signature OK, **hash error**, no kernel started | [02a](logs/02a-tampered-kernel.log) |
| Kernel byte changed and stored hash recalculated | refused | **signature error**, no kernel started | [02b](logs/02b-tampered-kernel-rehashed.log) |
| Same image as above, but **no public key** in U-Boot's device tree | shows a weakness | **tampered kernel boots to login** | [03a](logs/03a-no-key-tampered-rehashed.log) |
| One kernel byte changed, no public key | refused | hash error, no kernel started | [03b](logs/03b-no-key-tampered-only.log) |
| Default boot, no U-Boot commands | shows the open gap | unsigned kernel boots to login | [03a](../day0/logs/03a-boot1-marker.log) |

Input checksums, certificate dates and U-Boot options: [00-inputs](logs/00-inputs.log).

## What broke and why

| Symptom | Root cause | Fix | Log |
|---|---|---|---|
| `bootm 0x50000000`: "Could not find configuration node" | With `CONFIG_FIT_BEST_MATCH=y`, U-Boot picks a configuration by matching device trees and ignores `default`. This FIT has no device tree. | Name the configuration: `#conf-1` | [01a](logs/01a-good-fit-no-config-name.log) |
| Verification passes, then "FDT and ATAGS support not compiled in", a reset, and the **unsigned** kernel boots | No device tree was given to the kernel; after the reset, autoboot ran the default `bootcmd` | Pass U-Boot's device tree: `- ${fdtcontroladdr}` | [01b](logs/01b-verified-then-reset-to-unsigned.log) |
| The test harness reported that run as "ok" | It waited for a login prompt and did not notice the reset | Any unexpected reset is now a failure | [01c](logs/01c-reset-detected.log) |

## What I learned

U-Boot uses a public key from its own device tree to check the signature on the FIT, and then checks the kernel against the signed hash. If the kernel is tampered with, the signature still passes but the hash fails. If the hash is recalculated to match, the signature fails.

What surprised me is that U-Boot still boots when there is no public key. The rule that a signature is required is stored with the key, so losing the key also loses the rule. The build has to check that the key is there, and an earlier boot stage has to verify U-Boot.

I also learned about rollback protection: an old image can have a valid signature and a known security hole, so a system also needs a minimum version that cannot be lowered. This lab does not implement that.

## Interview questions

1. **What does the FIT signature actually cover?** The configuration and the hash nodes of the images it uses, not the image data. The hash then ties the data to the signed part.
2. **Why did the signature check pass on a tampered kernel?** Only the kernel data changed, so the signed nodes were still intact. The hash check caught it. Changing the hash as well broke the signature.
3. **What does `required = "conf"` do?** Every configuration must carry a valid signature from that key. The rule lives with the key, so if the key is missing U-Boot skips the check and boots a tampered kernel ([log](logs/03a-no-key-tampered-rehashed.log)). It fails open.
4. **Is this a complete chain of trust?** No. TF-A does not verify U-Boot in this build ([log](../day0/logs/01-layers-and-tfa.log)), the public key arrives in a device tree passed by QEMU, and the default boot path is unsigned.
5. **The signing certificate expired in November 2026. Why does the image still boot?** `mkimage` stores only the public key's numbers in the device tree, not the certificate, so U-Boot has no expiry date to check. Retiring a key means replacing it in the bootloader.

## Next steps

- Put the device tree inside the signed FIT. The dm-verity root hash will travel on the kernel command line, so that must be signed too.
- Make the default `bootcmd` load only the signed FIT, and never fall back to an unsigned kernel.
- Make the build fail if U-Boot's device tree has no key marked `required = "conf"`.
- Add rollback protection, so an old signed image with known holes is refused.
- Turn on Trusted Board Boot in TF-A, so U-Boot and its public key are verified as well.
