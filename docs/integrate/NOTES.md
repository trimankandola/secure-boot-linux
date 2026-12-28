# Integration notes: one project instead of separate labs

## Step 1: build it from zero
The settings used to be spread over `local.conf` on one PC and several lab pages. Now they are in the layer, `meta-triman/conf/secure-boot.conf`, and `local.conf` only includes that file and names the key folder.
`scripts/setup.sh` gets four layers at fixed commits, because "the newest scarthgap" is something else every week. It never changes a layer that is already there, and can be run again. Evidence: `logs/01a-setup.log`
A build folder made by the script has the same settings as the one used for all labs, in the 13 values that were compared. Evidence: `logs/01b-same-settings.log`
`scripts/signing-key.sh` makes a key, and later QEMU's device tree with the public half of it. Tested in step 3.
The layer now names the layers it needs (`LAYERDEPENDS`), so BitBake says which one is missing.
`docs/BUILD.md` has all steps from an empty folder to the first signed boot. Verified in step 3, with two limits.
Decided: no update to the newer Poky in this step. CVE-2026-43198 and CVE-2026-5450 stay open and documented.

## Step 2: the demo
`scripts/demo.sh build` builds two versions (7 min 6 s with a warm cache), and `scripts/demo.sh` plays six scenes on copies of the disk. Scenes 1, 5 and 6 use the same device, so the secret written in scene 1 has to survive a good and a bad update.
Every check looks for one expected line in the log of the scene and shows it. Result: 30 of 30 in 587 seconds, with up to three devices at once. Evidence: `logs/03-demo.log`, and the full console logs in `logs/demo/`
The bad update is made of real parts that do not belong together: the boot file of version 1 and the root filesystem of version 2. Both are intact and their checksums are right, but the root hash does not fit.
The checks can fail: on the log of another scene, 18 of 22 are not found. The other 4 are true there as well, for example the signature of the boot file is fine even if a kernel byte was changed, because it covers the hash and not the kernel itself. Evidence: `logs/04-checks-can-fail.log`
The script deletes nothing. Every run has a log folder of its own in `~/demo`.

## Step 3: a fresh copy
A new, empty home folder, and the commands from `docs/BUILD.md` exactly as they are written there. The project itself came from this PC, because the branch was not on GitHub yet.
The setup script downloaded the four layers in 20 seconds, in the right versions, and the key script made a new key. Evidence: `logs/05a-fresh-setup-and-key.log`
The build took 15 min 23 s and reused 98 % of the finished parts of the other build. Evidence: `logs/05b-fresh-build.log`
The device starts with the new key and is healthy. An image signed with the old key is refused: "Failed to verify required signature". Evidence: `logs/05c-fresh-first-boot.log`, `logs/05d-fresh-first-boot-console.log`, `logs/05e-other-key-refused.log`
The demo runs from there as well: 30 of 30 checks. It is now step 6 of the page. Evidence: `logs/06-fresh-demo.log`
**What this does not show:** a build without any finished parts, and a PC where the packages are not installed yet.
