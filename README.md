# secure-boot-linux

A production-style secure boot chain for an ARM64 embedded Linux platform, built with Yocto and run on QEMU. The goal is to reproduce what an automotive compute platform needs: every boot stage is cryptographically verified from the first loader to the root filesystem, secrets live in the TrustZone secure world, writable data is encrypted, and a failed update rolls back automatically through A/B slots. The project also includes a Linux platform driver, a C++17 shared-memory IPC channel (tested with gtest, built with Bazel), and a CVE triage workflow using Yocto's cve-check and an SBOM.

> Status: in progress. Stages are checked off below as they are completed, each with boot logs in `docs/`.

## Boot chain

This is the target design. Today U-Boot picks the A/B slot and verifies one signature over that slot's kernel, initramfs and device tree, dm-verity checks every block of the root filesystem, `/data/secure` is encrypted, and a failed update rolls back by itself. Still open: the encryption key is on a second disk instead of in OP-TEE, TF-A does not verify the later stages, and U-Boot's prompt and settings are not locked.

```mermaid
flowchart LR
  ROM[Boot ROM / QEMU] --> BL2[TF-A BL2]
  BL2 --> BL31[TF-A BL31<br/>EL3 monitor]
  BL2 --> BL32[OP-TEE<br/>secure world]
  BL2 --> BL33[U-Boot]
  BL33 --> FIT[Signed FIT:<br/>kernel + DTB + initramfs]
  FIT --> ROOT[dm-verity rootfs<br/>+ fscrypt /data]
```

1. **Boot ROM (QEMU)**: starts execution at EL3 and loads the first-stage loader.
2. **TF-A BL2**: initializes memory, then loads BL31, OP-TEE and U-Boot. Verifying them (Trusted Board Boot) is planned; it is off in the current build.
3. **TF-A BL31**: EL3 secure monitor; stays resident for PSCI and secure/normal world switching.
4. **OP-TEE (BL32)**: trusted OS in the secure world; hosts Trusted Applications for key handling.
5. **U-Boot (BL33)**: selects the A/B slot, then loads and verifies a signed FIT image (kernel, device tree, initramfs).
6. **Linux kernel**: parses the device tree, probes drivers, starts the initramfs from the same signed FIT.
7. **initramfs**: holds the dm-verity root hash of its slot, sets up dm-verity on the read-only root filesystem and switches root.
8. **Userspace (systemd)**: unlocks the fscrypt-encrypted folder `/data/secure` and marks the boot successful, which resets the bootcount.

## Build it

[docs/BUILD.md](docs/BUILD.md) goes from an empty folder to the first signed boot. `scripts/setup.sh` gets the Yocto layers in the tested versions and sets up the build.

`scripts/demo.sh` then shows the whole project in six scenes: a signed start, a changed kernel, a changed system file, a stolen disk, a good update and a bad one ([result](docs/integrate/logs/03-demo.log)).

## Roadmap

- [X] L1: OP-TEE QEMU v8 reference build boots end to end; each stage labeled in the boot log
- [x] L2: Yocto (poky + meta-arm, `qemuarm64-secureboot`) with a custom layer, a C++ app recipe with gtest (run through ptest), and a kernel config bbappend (see [docs/L2](docs/L2/NOTES.md))
- [x] L3: signed FIT verified by U-Boot's `bootm` on QEMU, with tampered images rejected (see [docs/L3](docs/L3/README.md))
- [x] L3 follow-up: the device tree is inside the signed FIT, and a changed one is ignored or refused (see [docs/L6](docs/L6/README.md))
- [x] L3b: dm-verity read-only root filesystem, with the root hash of each A/B slot under the FIT signature; a changed byte is caught when it is read (see [docs/L3b](docs/L3b/README.md))
- [x] L4: fscrypt-encrypted folder on `/data`, unlocked at boot; cve-check report with five CVEs judged against the real build; SBOM (see [docs/L4](docs/L4/README.md))
- [x] L4b: a program on Linux calls a Trusted Application inside OP-TEE; changed applications are refused (see [docs/L4b](docs/L4b/README.md))
- [x] L5: C++17 lock-free ring buffer between two processes over POSIX shared memory, built with Bazel, tested with gtest and ThreadSanitizer, with a benchmark; runs on the development PC (see [docs/L5](docs/L5/README.md))
- [x] L6: Linux platform driver as a Yocto kernel-module recipe: found through the device tree, a real interrupt, programs that wait on `/dev/triman-demo`, and tests with bad input and a disappearing device (see [docs/L6](docs/L6/README.md))
- [x] A/B update with bootcount / bootlimit / altbootcmd rollback: a failing service, a kernel panic and a refused kernel each go back to the old slot (see [docs/AB](docs/AB/README.md))

## Tech

Yocto/OpenEmbedded · Arm Trusted Firmware (TF-A) · OP-TEE · U-Boot · Linux · dm-verity · fscrypt · C++17 · gtest · Bazel · Docker · QEMU (ARM64)

Built with AI pair-programming (Claude Code); I reviewed every change and can explain it.
