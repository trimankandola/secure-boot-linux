# L4b notes: an application inside OP-TEE

## Step 1: see the secure world's messages
QEMU's board has two serial ports: the first for the normal world, the second for the secure world. runqemu sends the second one to `null`, so OP-TEE's messages were lost until now. `scripts/qemu-run.py` has a new option, `--secure-log`, that saves them to a file; without the option nothing changes.
OP-TEE prints twice. First between TF-A BL31 and U-Boot, when it starts on the first CPU. Then again while Linux starts: once for each further CPU, and once when the kernel's OP-TEE driver connects. Evidence: `logs/01b-secure-console.log`, and both consoles in one log in `logs/01c-both-consoles-together.log`
Linux already has the driver: `/dev/tee0` (for applications) and `/dev/teepriv0` (for `tee-supplicant`). Evidence: `logs/01a-normal-console.log`
OP-TEE warns that "this configuration might be insecure" and points to its porting guide. One reason we know of: QEMU has no secret in hardware, so this port uses a hardware key of zeros.

## Step 2: the Linux side of OP-TEE
New in the image: `optee-client` (the client library and `tee-supplicant`) and `optee-examples` (seven client programs and their seven Trusted Applications, `/usr/lib/optee_armtz/<UUID>.ta`). Evidence: `logs/02-build-optee-userspace.log`
`tee-supplicant` works for OP-TEE inside Linux: OP-TEE has no disk driver or filesystem, so it asks this program to load a Trusted Application or to store a file. Without it, `optee_example_hello_world` waits in the kernel, in `optee_supp_thrd_req`, called from `optee_open_session`. With it: "TA incremented value to 43". Evidence: `logs/04a-shutdown-tpm-released-first.log`
meta-arm installs only a template service, so nothing started it. Our bbappend starts it for `teepriv0`, and disconnects OP-TEE's software TPM before it stops (see ISSUES, 3). Evidence: `logs/06-supplicant-at-boot.log`: active after a boot and after a reboot, and both the reboot and the power-off finish.
A side effect: `/dev/tpm0` exists now. The software TPM was in OP-TEE all along, but it needs `tee-supplicant` to store its state.
That state is in `/var/lib/tee`, which is in memory here, so it is lost at every reboot.
OP-TEE's hardware key is all zeros on this board: only the stub in `core/kernel/otp_stubs.c` applies to it.

## Step 3: one call, there and back
In the normal build, the example applications print their own messages, but OP-TEE itself does not show how it finds and loads them. So `debug.conf` makes a test build with OP-TEE's debug messages. Evidence: `logs/07-build-debug.log`, `logs/08a-hello-world.log` (Linux side), `logs/08b-hello-world-secure.log` (secure side)

| Linux | Secure world (log 08b) |
|---|---|
| `TEEC_InitializeContext`: open `/dev/tee0` | |
| `TEEC_OpenSession` with UUID `8aaaf200-...` | looks for the application: built in? secure storage? then the normal filesystem ("REE"), through `tee-supplicant` |
| | loads it, `TA_CreateEntryPoint`, `TA_OpenSessionEntryPoint`: "Hello World!" |
| `TEEC_InvokeCommand` with 42 | "Got value: 42 from NW", "Increase value to: 43" |
| `TEEC_CloseSession` | "Goodbye!", application removed from memory |

So the application is loaded when the program opens a session, not at boot and not at the first command. A second run loads it again, at another address (0x80077000, then 0x80072000).
On the way down: libteec, the `ioctl` in `drivers/tee/tee_core.c`, `optee_open_session` in `drivers/tee/optee/call.c`, then the SMC instruction, which switches to the secure world.

## Step 4: break it on purpose
**A byte changed on the disk:** dm-verity catches it. The kernel reports a corrupted block, `tee-supplicant` cannot read the file, and OP-TEE only hears "not found" (0xffff0008). The other applications keep working. Evidence: `logs/09a-byte-changed-on-disk.log`
**An attacker who is root in Linux** can go around dm-verity by mounting other files over the folder. Then OP-TEE's own check decides: a changed byte in the code, in the stored hash or in the signature, and another correctly signed application under this name, are all refused with 0xffff000f (security error). The untouched file works before and after. Evidence: `logs/09-changed-files.log`, `logs/09c-root-changes-the-app.log`
The check is in `core/kernel/ree_fs_ta.c`: the signature covers the header with the hash, and the hash covers the code.
Not tested: an application signed again with OP-TEE's development key. That key is public, in the OP-TEE source, so OP-TEE should accept it. A product must use its own key.
**The helper crashes:** systemd starts it again. The first connection after that fails (0xffff0000) and the second one works. The same happens after a clean restart. Evidence: `logs/10a-helper-crash.log`, `logs/10b-helper-restarted-cleanly.log`

## Step 5: does the A/B rollback still work?
The shutdown hang from step 2 would have stopped every rollback, so it was tested again with the new image in both slots. The update was made to fail by taking the key disk away. All three reboots of the failing slot finished, with `tee-supplicant` running each time, and U-Boot went back to slot A, where hello world works. Evidence: `logs/11-rollback-with-helper.log`
The README's first commands work as written. Evidence: `logs/12-readme-commands.log`
