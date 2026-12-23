# Day 0 notes

## Step 2: .gitignore
Added Yocto outputs, disk images, FIT images, key files and Bazel output links before creating any logs or images.
Why: a key or image that is committed once stays in git history, so the ignore rules come first.
Evidence: `logs/02-gitignore.log`

## Step 1: layers and TF-A trusted boot
Six layers are active, all scarthgap. Trusted Board Boot is **off**: the recipe never passes `TRUSTED_BOARD_BOOT`, and TF-A's default is 0.
The built `flash.bin` holds five firmware images and no certificates, so BL1/BL2 load the next stages without checking signatures.
Why it matters: the root README says BL2 verifies BL31, OP-TEE and U-Boot. That is not true yet and gets corrected in step 6.
Evidence: `logs/01-layers-and-tfa.log` (unrelated `PREFERRED_VERSION` lines removed)

## Step 3: QEMU harness
`scripts/qemu-run.py` drives `runqemu` through pexpect: every stage has a timeout, crashes are detected at once, and QEMU is always stopped. Disk writes are discarded unless `--persist` is given.
Tested: two normal boots (a marker file from boot 1 is gone in boot 2), stopping at the U-Boot prompt, and three forced failures (timeout, failing command, kernel panic), each with its own exit code.
Why: every later claim needs a repeatable boot and a full console log behind it.
Evidence: `logs/03a-boot1-marker.log` to `logs/03f-forced-panic.log`

## Step 3 follow-up: harness missed a reset
In L3 step 4 the board reset after a failed `bootm`, autoboot started another kernel, and the harness reported success for the wrong boot. A second firmware banner or `resetting ...` now fails the run with exit code 3.
Evidence: `docs/L3/logs/01b-*.log` (before), `docs/L3/logs/01c-reset-detected.log` (after), `logs/03g-retest-normal-boot.log` (normal boot still passes)

## Step 7: meta-oe and meta-security
Added `meta-openembedded/meta-oe` and `meta-security` (scarthgap, shallow clones; commits are in the log). `meta-security` on its own is refused: it declares `LAYERDEPENDS_security = "core openembedded-layer"`, and the second name is `meta-oe`. `bblayers.conf` was unchanged after the refusal.
All 1984 recipe files parse with 0 errors. Other meta-openembedded layers are left out until a lab needs them. BitBake warns that `security` is not in `DISTRO_FEATURES`; left off on purpose for now, and to be checked again on Day 2.
Evidence: `logs/07-add-layers.log`. Previous config: `~/yocto/build/conf/bblayers.conf.before-day0`
