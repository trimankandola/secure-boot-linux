# Integration: the whole project in one demo, and buildable by somebody else

## What it does

`scripts/demo.sh` plays six scenes on a virtual device: a signed start, a changed kernel, a changed system file, a stolen disk, a good update and a bad one. Every scene checks itself. [docs/BUILD.md](../BUILD.md) and two scripts lead from an empty folder to that demo, with your own signing key.

## How it works

```mermaid
flowchart TB
  KEY["Your private key<br/>on the build PC"] -->|signs| FIT
  subgraph FLASH["Firmware"]
    TFA["TF-A, OP-TEE"] --> UB["U-Boot + public key"]
  end
  subgraph SLOT["Slot A or slot B"]
    FIT["Signed boot file:<br/>kernel, initramfs, device tree"] --> VER["Root filesystem,<br/>every block checked"]
  end
  UB -->|"checks the signature,<br/>counts failed starts"| FIT
  FIT -->|"root hash"| VER
  VER --> OK["Health check:<br/>keep or roll back"]
  VER --> DATA["/data/secure<br/>encrypted, outside the slots"]
```

Each part checks the next one before it trusts it. Updates replace a whole slot, and the user's data is outside both slots.

### What the project protects against, and what it does not

| Attack or fault | Protected? | How, or why not | Lab |
|---|---|---|---|
| A changed kernel, initramfs or device tree on the disk | **yes** | one signature over all three | [L3](../L3/README.md), [L6](../L6/README.md) |
| A changed system file | **yes** | dm-verity refuses the block when it is read | [L3b](../L3b/README.md) |
| A stolen disk | **yes**, for `/data/secure` | encrypted, the key is on another disk | [L4](../L4/README.md) |
| A broken update | **yes** | the old slot stays, three tries, then back | [A/B](../AB/README.md) |
| A power cut while an update is written | **yes**, by design | the settings change last. Tested only with the first version of the update tool | [A/B](../AB/README.md), [L3b](../L3b/README.md) |
| A changed OP-TEE application | **yes** | OP-TEE checks its signature itself | [L4b](../L4b/README.md) |
| A slot that breaks later, without an update | **no** | failed starts are only counted during an update, so it restarts forever | [L3b](../L3b/README.md) |
| Both disks are stolen | **no** | the key would have to be bound to the chip, for example by OP-TEE | [L4](../L4/README.md) |
| Somebody at U-Boot's prompt | **no** | the prompt is open, and verity can be left out there | [L3b](../L3b/README.md) |
| Changed firmware (U-Boot, OP-TEE) | **no** | TF-A does not check it in this build | [L3](../L3/README.md) |
| An old signed version with known bugs | **no** | nothing refuses older versions | [L3b](../L3b/README.md) |
| Two known CVEs in this version | **no** | they need a newer Poky | [L4](../L4/README.md) |
| Login as root without a password | **no** | Yocto's development default, used by the tests | [L4](../L4/README.md) |

## How to run

Follow [docs/BUILD.md](../BUILD.md). With a finished build:

```bash
~/secure-boot-linux/scripts/demo.sh build
~/secure-boot-linux/scripts/demo.sh
```

## Evidence

| Test | Expected | Actual | Log |
|---|---|---|---|
| The demo | every check passes | 30 of 30 in 587 seconds | [03](logs/03-demo.log), consoles in [demo](logs/demo/) |
| The checks on the log of another scene | the special cases are not found | 18 of 22 not found, the other 4 are true there too | [04](logs/04-checks-can-fail.log) |
| Build folder from `setup.sh` against the one of the labs | the same settings | no difference in 13 settings | [01b](logs/01b-same-settings.log) |
| `docs/BUILD.md`, word for word, in an empty home folder with a new key | a healthy device | as expected | [05a](logs/05a-fresh-setup-and-key.log), [05b](logs/05b-fresh-build.log), [05c](logs/05c-fresh-first-boot.log) |
| An image signed with another key on that device | refused | "Failed to verify required signature" | [05e](logs/05e-other-key-refused.log) |
| The demo from the fresh copy | every check passes | 30 of 30 in 494 seconds | [06](logs/06-fresh-demo.log) |

**Not verified:** a power cut with the current update tool, a build without any finished parts of an earlier one, a PC where the packages are not installed yet, and real hardware.

## What broke and why

All of them are in [ISSUES.md](ISSUES.md).

| Symptom | Root cause | Fix | Log |
|---|---|---|---|
| Nobody else could have built the project | versions, settings and key steps were only on one PC | settings in the layer, fixed versions, two scripts, one page | [05a](logs/05a-fresh-setup-and-key.log) |
| The demo reported a failure that did not happen | `tail \| grep -m1` with `pipefail`: the text was found, but `tail` was cut off | look at the text, not at the exit code | [02a](logs/02a-demo-first-run.log), [02b](logs/02b-search-test.log) |
| The demo script could have deleted the wrong files | `rm` with a variable that might be empty; a safety check stopped it before its first run | it deletes nothing, every run has its own log folder | [ISSUES](ISSUES.md), 3 |
| A new build folder reused only half of the finished parts | BitBake's database of equal results belongs to one build folder | copy it: 98 % instead of 50 % | [05b](logs/05b-fresh-build.log) |

## What I learned

I built a Linux system for a virtual ARM device in which each part checks the next one: U-Boot starts only a boot file signed with my key, and that file holds a hash that covers every block of the system. Updates go to a second slot, and if the new version does not work, the device goes back by itself. Private data is encrypted and outside both slots, so it survives updates and cannot be read from a stolen disk. I know that it works because a demo attacks the device in several ways and checks the result, and because I built it again in an empty folder with a new key. I also know where it ends: nothing checks U-Boot itself, and whoever controls it can avoid all later checks.

## Interview questions

1. **Walk me through your project in one minute.** U-Boot starts only a boot file that is signed with my key. That file holds the kernel, the hardware description and a hash over the whole system, so every block is checked when it is read. Updates go to a second slot and roll back by themselves. Private data is encrypted outside both slots.
2. **What is the weakest point?** The start of the chain: nothing checks U-Boot itself, and its prompt is open. Whoever controls it can leave out all later checks.
3. **How do you know that your demo is not just showing success?** Four of its six scenes attack or break something, and I checked that its tests fail on the wrong log.
4. **How did you make the build repeatable?** Fixed versions of all layers, settings in the project instead of on my PC, and a test in an empty home folder with a new key.
5. **What would you do first for a product?** Let TF-A verify U-Boot, close the prompt, bind the encryption key to the chip, refuse old versions, and remove the login without a password.

## Next steps

- Verify the firmware with TF-A (Trusted Board Boot), and lock U-Boot's prompt and settings.
- Update Poky for the two open CVEs and run the demo again.
- Refuse updates to older versions.
- Build on a clean machine without a cache, for example in a CI job.
- Try it on a real board.
