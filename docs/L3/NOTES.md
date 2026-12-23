# L3 notes

## Step 4: boot the good signed FIT
Command that works: `bootm 0x50000000#conf-1 - ${fdtcontroladdr}`. U-Boot verifies the configuration signature (`sha256,rsa2048:dev+ OK`) and the kernel hash (`sha256+ OK`), then Linux reaches login.
Two failures came first, both because the FIT contains no device tree:
- `bootm 0x50000000`: "Could not find configuration node". With `CONFIG_FIT_BEST_MATCH=y`, U-Boot picks a configuration by matching its device tree, not by `default` (`boot/image-fit.c`, `fit_image_load`). Evidence: `logs/01a-good-fit-no-config-name.log`
- `bootm 0x50000000#conf-1`: verification passes, then "FDT and ATAGS support not compiled in" and a reset (`arch/arm/lib/bootm.c`). Autoboot then started the **unsigned** kernel. Evidence: `logs/01b-verified-then-reset-to-unsigned.log`. Its last line says "ok" because the harness missed the reset; that is fixed, and `logs/01c-reset-detected.log` shows the same command failing as it should.

Limits: the device tree and the kernel command line come from QEMU and are not covered by the signature. The unsigned boot path is still open.
Evidence for the good boot: `logs/01d-good-boot.log` (one firmware banner, so no reset in between)

## Step 5: boot the tampered FIT
Same command as the good boot, on two images. No kernel started in either run; U-Boot stayed at its prompt.
- One kernel byte changed after signing (offset 65536, 0x1f to 0xff): the signature check passes and the **hash** check fails ("Bad hash value for 'hash-1'"). Evidence: `logs/02a-tampered-kernel.log`
- Same change, with the stored SHA-256 replaced by the new kernel's hash: the **signature** check fails ("Failed to verify required signature 'key-dev'"). Evidence: `logs/02b-tampered-kernel-rehashed.log`

Why: the signature covers the configuration and the kernel's hash node, not the kernel bytes themselves (`fit_config_get_hash_list` in `boot/image-fit-sig.c`). The hash ties the bytes to the signed node, so both checks are needed.
Limits: this shows that `bootm` refuses a tampered FIT. It does not show that U-Boot can only boot signed images; the default `bootcmd` still starts an unsigned kernel (`docs/day0/logs/03a-boot1-marker.log`).

## Step 6: README and corrected claims
Wrote `README.md` from the logs. The root README no longer says the signed FIT is enforced on every boot, or that BL2 verifies the next stages.
Evidence: `logs/01d-good-boot.log`, `logs/02a-tampered-kernel.log`, `docs/day0/logs/01-layers-and-tfa.log`, `docs/day0/logs/03a-boot1-marker.log`

## Checkpoint question 2: no public key in U-Boot's device tree
Prediction: refused. Result: the tampered kernel **boots to login**. The board's device tree was a copy of `qemu-key.dtb` with the `/signature` node removed.
- Kernel changed, stored hash updated: boots. The signature line reads only "OK", with no `sha256,rsa2048:dev+`, because nothing was checked. Evidence: `logs/03a-no-key-tampered-rehashed.log`
- Kernel changed, hash not updated: refused by the hash check. Evidence: `logs/03b-no-key-tampered-only.log`

Why: `fit_config_verify_required_keys` in U-Boot's `boot/image-fit-sig.c` returns 0 (success) when it finds no signature node. The requirement to verify lives with the key, so a missing key fails open.
Consequence: a build must check that `/signature/key-dev` has `required = "conf"`, and whatever loads U-Boot must verify that device tree.
