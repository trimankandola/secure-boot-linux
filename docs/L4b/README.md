# L4b: a program on Linux calls an application inside OP-TEE

## What it does

The device runs OP-TEE's example Trusted Applications (TAs) in Arm's secure world. A program on Linux sends the number 42 to one of them and gets 43 back. The lab follows that call through both worlds, and then attacks the application's file and OP-TEE's helper.

## How it works

```mermaid
sequenceDiagram
  participant P as Program (Linux)
  participant K as Kernel driver, /dev/tee0
  participant O as OP-TEE (secure world)
  participant S as tee-supplicant (Linux)
  participant T as TA (secure world)
  P->>K: open a session with 8aaaf200-...
  K->>O: SMC instruction
  O->>S: please read 8aaaf200-....ta
  S->>O: the file
  O->>O: check signature and hash
  O->>T: load and start, "Hello World!"
  P->>T: command: increase 42
  T->>P: 43
  P->>T: close: "Goodbye!", removed from memory
```

1. **Two worlds, one processor.** Linux runs in the normal world and OP-TEE in the secure world. The SMC instruction switches between them. OP-TEE starts before U-Boot, while nothing untrusted is running.
2. **`/dev/tee0`** is for programs, **`/dev/teepriv0`** for one helper, `tee-supplicant`.
3. **`tee-supplicant`** fetches files for OP-TEE, which has no disk driver and no filesystem.
4. **OP-TEE looks for a TA** inside itself, then in its secure storage, and last in the normal world's filesystem.
5. **The normal world is not trusted.** OP-TEE copies the TA's signed header into its own memory and checks it there. The signature covers a hash, and the hash covers the code.

| Part | File |
|---|---|
| Packages in the image | [core-image-minimal.bbappend](../../meta-triman/recipes-core/images/core-image-minimal.bbappend) |
| Starting and stopping the helper | [optee-client_%.bbappend](../../meta-triman/recipes-security/optee/optee-client_%25.bbappend), [release-ftpm.sh](../../meta-triman/recipes-security/optee/files/release-ftpm.sh) |
| Test build with OP-TEE's debug messages | [debug.conf](debug.conf) |
| Saving the secure console | `--secure-log` in [qemu-run.py](../../scripts/qemu-run.py) |

The applications are meta-arm's `optee-examples`, not written here.

## How to run

The build settings are in [docs/AB](../AB/README.md#how-to-run). After the build:

```bash
cd ~/secure-boot-linux
scripts/qemu-run.py --log hello.log --secure-log hello-secure.log \
  --cmd 'sleep 5; optee_example_hello_world' --cmd 'systemctl is-active tee-supplicant@teepriv0'
grep 'TA incremented' hello.log
grep 'I/TA' hello-secure.log
```

To see how OP-TEE finds and loads the application, build once with the debug settings, run the same commands, and build normally again afterwards:

```bash
cd ~/yocto && source poky/oe-init-build-env build
bitbake -R ~/secure-boot-linux/docs/L4b/debug.conf core-image-minimal
```

## Evidence

| Test | Expected | Actual | Log |
|---|---|---|---|
| Secure console | OP-TEE's messages are visible | before U-Boot, and again while Linux starts | [01b](logs/01b-secure-console.log), [01c](logs/01c-both-consoles-together.log) |
| `tee-supplicant` at boot | active, also after a reboot | as expected | [06](logs/06-supplicant-at-boot.log) |
| Hello world | 42 becomes 43 | as expected | [08a](logs/08a-hello-world.log) |
| The TA's UUID in the secure log | found, loaded, called, removed | as expected | [08b](logs/08b-hello-world-secure.log) |
| No `tee-supplicant` | the program cannot get an answer | it waits in the kernel, `optee_supp_thrd_req` | [04a](logs/04a-shutdown-tpm-released-first.log) |
| One byte of the TA changed on the disk | dm-verity refuses the block | "data block is corrupted", session fails | [09a](logs/09a-byte-changed-on-disk.log) |
| Root offers a TA with one byte changed: code, hash, signature | OP-TEE refuses each | error 0xffff000f, three times | [09](logs/09-changed-files.log), [09c](logs/09c-root-changes-the-app.log) |
| Root offers another signed TA under this name | OP-TEE refuses it | error 0xffff000f | [09c](logs/09c-root-changes-the-app.log) |
| `tee-supplicant` crashes | starts again | yes, but the first session afterwards fails | [10a](logs/10a-helper-crash.log) |
| A/B rollback with `tee-supplicant` running | back to the old slot | three tries, each reboot finishes, then slot A | [11](logs/11-rollback-with-helper.log) |
| The first commands above | work as written | as expected | [12](logs/12-readme-commands.log) |

**Not verified:** a TA signed again with OP-TEE's public development key (it should be accepted), and secure storage across a reboot.

## What broke and why

The most useful ones; all of them are in [ISSUES.md](ISSUES.md).

| Symptom | Root cause | Fix | Log |
|---|---|---|---|
| The device hung at "Powering off", and a reboot takes the same path | the kernel's last request to the software TPM inside OP-TEE needs `tee-supplicant`, which was already stopped | disconnect the TPM before the helper stops | [03](logs/03-supplicant-not-started.log), [04a](logs/04a-shutdown-tpm-released-first.log) |
| `tee-supplicant` was installed but never started | meta-arm ships only a template service | start it for `teepriv0` | [06](logs/06-supplicant-at-boot.log) |
| A test said that a changed TA runs normally | the test never changed the file: BusyBox's `dd` lacks an option, and the error was hidden | make and check the files on the PC, and print the difference before each run | [09b](logs/09b-test-did-not-change-the-file.log) |
| **Open:** the first session fails after the helper restarts | most likely OP-TEE still uses files that the old helper had open | none; programs should try again | [10a](logs/10a-helper-crash.log), [10b](logs/10b-helper-restarted-cleanly.log) |

## What I learned

The processor runs two worlds: Linux in the normal one and OP-TEE in the secure one, and one special instruction, SMC, switches between them. A secure application may be stored on an untrusted disk, because OP-TEE checks its signature in its own memory before it runs it. When I changed one byte, dm-verity caught it on the disk, and when root offered the changed file directly, OP-TEE refused it. OP-TEE needs a helper in Linux to fetch files, and stopping that helper too early made the device hang at shutdown, which would have broken every A/B rollback. OP-TEE should stay small: it protects a key best when it only uses the key and never hands it out.

## Interview questions

1. **Why may a secure application be stored on an untrusted disk?** Because OP-TEE checks its signature and hash in its own memory every time it loads it. The disk can lose the file, but cannot change it unnoticed. The code itself is not secret, though, unless the TA is encrypted too.
2. **Why does OP-TEE need a program in Linux?** It is kept small, without drivers and filesystems, because every piece of code in the secure world could have a bug. `tee-supplicant` does that work and is not trusted.
3. **What can a hacked Linux still do?** Stop the helper, delete a TA or refuse to forward calls, so the secure service is no longer available. It can also call any TA that accepts it. It should not be able to read the secure world's memory or run a changed TA.
4. **What must change for a product?** An own TA signing key instead of the public development key, a secret hardware key (on this QEMU board it is all zeros, so secure storage protects nothing here), and less log output.
5. **Is dm-verity not enough?** It protects the files on the disk. Root can mount other files over them, and then only OP-TEE's own check is left.
6. **Would keeping the `/data/secure` key in OP-TEE stop an attacker who is root?** Not while the folder is unlocked. fscrypt works in the Linux kernel, so the kernel must get the key, and root can read the open files anyway. It does help against a stolen disk: the key is bound to this one device. Keys that OP-TEE only *uses*, for example to sign something, never have to leave it.

## Next steps

- Keep the key for `/data/secure` in OP-TEE instead of on a second disk. On real hardware, with a real hardware key.
- Sign TAs with an own key.
- Keep OP-TEE's storage in `/data`: today it is in memory and lost at every reboot.
- Find out why the first session fails after the helper restarts.
