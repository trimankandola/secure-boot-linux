# secure-boot-linux

A Linux system for a virtual ARM64 board in which each part checks the next one, from U-Boot to every block of the root filesystem. Updates go to a second slot and roll back by themselves, private data is encrypted, and OP-TEE runs applications in the secure world. Built with Yocto, runs on QEMU, needs no hardware.

It is a learning project with the building blocks of a real embedded product. Where the protection ends is written down as clearly as where it works: [what it protects against, and what it does not](docs/integrate/README.md#what-the-project-protects-against-and-what-it-does-not).

## See it work

`scripts/demo.sh` attacks the device and checks the result. 30 of 30 checks pass, in about 10 minutes ([full output](docs/integrate/logs/03-demo.log)). One line from each scene, shortened:

```
1. A signed start                  Verifying Hash Integrity ... sha256,rsa2048:dev+ OK
2. Somebody changes the kernel     Bad hash value for 'hash-1' hash node in 'kernel-1' image node
3. Somebody changes a system file  device-mapper: verity: 253:3: data block 9920 is corrupted
4. Somebody steals the disk        cat: can't open '/data/secure/np0yjtErqx_3tCs...': Required key not available
5. A good update                   boot-ok: update confirmed, keeping slot B
6. A bad update                    A/B: too many failed boots, going back to slot B
```

Build it yourself with your own signing key: [docs/BUILD.md](docs/BUILD.md). The steps were tested in an empty home folder.

## How it fits together

```mermaid
flowchart TB
  subgraph NOT["Not checked in this build"]
    TFA["TF-A"] --> OPTEE["OP-TEE<br/>secure world"]
    TFA --> UB["U-Boot<br/>holds the public key"]
  end
  subgraph SLOTS["Slot A and slot B, one is running"]
    FIT["Signed boot file<br/>kernel, initramfs, device tree"]
    ROOT["Read-only root filesystem"]
  end
  UB ==>|"RSA-2048 signature"| FIT
  FIT ==>|"root hash in the initramfs,<br/>dm-verity checks every block"| ROOT
  ROOT -->|"health check after an update"| KEEP{"healthy?"}
  KEEP -->|"yes"| STAY["keep the new slot"]
  KEEP -->|"no, 3 tries"| BACK["U-Boot goes back<br/>to the old slot"]
  ROOT --> DATA["/data/secure, encrypted,<br/>outside both slots"]
  ROOT <-->|"SMC"| OPTEE
```

Thick arrows are cryptographic checks.

## Results

| What | Result | Evidence |
|---|---|---|
| Changed kernel, initramfs or device tree | refused by U-Boot, also when the attacker corrects the hash | [kernel](docs/L3/logs/02b-tampered-kernel-rehashed.log), [initramfs](docs/L3b/logs/09d-initramfs-changed-hash-corrected.log), [device tree](docs/L6/logs/05b-byte-changed-hash-corrected.log) |
| One changed byte in a system file | I/O error when it is read, never wrong data | [log](docs/L3b/logs/15a-unused-file.log) |
| Bad update: failing service, kernel panic, changed kernel, parts that do not match | three tries, then back to the old slot | [A/B](docs/AB/README.md#evidence), [mismatch](docs/L3b/logs/14b-new-root-old-boot.log) |
| Stolen disk | neither the name nor the content of the secret file is found | [before](docs/L4/logs/01b-stolen-disk-before.log), [after](docs/L4/logs/08-stolen-disk-after.log) |
| Known vulnerabilities (CVEs) | five serious ones judged against the real build: three do not apply, **two are open** | [verdicts](docs/L4/README.md#the-five-cves) |
| OP-TEE application with one changed byte | refused by OP-TEE, even when root offers it | [log](docs/L4b/logs/09c-root-changes-the-app.log) |
| Own Linux driver: device removed 50 times while a program waits | no kernel error; a simpler version crashed the kernel | [driver](docs/L6/logs/13b-device-removed-while-waiting.log), [simpler one](docs/L6/logs/13e-simple-driver-crash.log) |
| Lock-free ring buffer between two processes | 8.8 ns per message with `alignas(64)`, 26.7 ns without (median, on a PC) | [benchmark](docs/L5/logs/11-benchmark.log) |

## Where it ends

The most important limits. All of them are in the [overview](docs/integrate/README.md#what-the-project-protects-against-and-what-it-does-not).

- **The firmware is not checked.** TF-A's Trusted Board Boot is off, so U-Boot and its public key are trusted blindly.
- **U-Boot's prompt is open.** Whoever gets there can start the signed kernel without dm-verity.
- **The key for the encrypted folder is on a second disk,** a stand-in for a key bound to the chip.
- **Development settings:** root has no password, and OP-TEE applications use its public test key.
- Everything runs on QEMU. Nothing was tested on a real board.

## The labs

Each page has the design, the commands, the evidence, what broke and why, and interview questions.

| Lab | Topic |
|---|---|
| [L1](docs/README.md#l1-op-tees-own-example-build), [L2](docs/L2/README.md) | OP-TEE's own example build; a Yocto layer with a tested C++ program |
| [L3](docs/L3/README.md) | Signed boot file, checked by U-Boot |
| [A/B](docs/AB/README.md) | Update with automatic rollback |
| [L3b](docs/L3b/README.md) | Read-only root filesystem with dm-verity |
| [L4](docs/L4/README.md) | Encrypted folder with fscrypt, CVE report, SBOM |
| [L4b](docs/L4b/README.md) | Applications inside OP-TEE |
| [L5](docs/L5/README.md) | C++17 ring buffer over shared memory: Bazel, gtest, ThreadSanitizer, benchmark. Runs on the PC, not on the device |
| [L6](docs/L6/README.md) | Linux driver with a real interrupt; signed device tree |
| [Integration](docs/integrate/README.md) | One demo, and a build from zero |

## In this repository

| Folder | Content |
|---|---|
| [meta-triman](meta-triman/) | Yocto layer: driver, update tools, signing, disk layout, settings |
| [scripts](scripts/) | setup, signing key, demo, `qemu-run.py`, which runs every test on the virtual device, and `check_claims.py`, which checks this page against the logs |
| [ipc](ipc/) | the ring buffer (Bazel) |
| [docs](docs/README.md) | a page, notes, problems and logs for every lab |

Yocto (scarthgap) · U-Boot · TF-A · OP-TEE · Linux 6.6 · dm-verity · fscrypt · C and C++17 · Python · Bazel · QEMU

Built with AI pair-programming (Claude Code); I reviewed every change and can explain it.
