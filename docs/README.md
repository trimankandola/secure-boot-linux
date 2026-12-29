# Labs

| Page | Topic | Also there |
|---|---|---|
| [BUILD.md](BUILD.md) | From an empty folder to the demo | |
| [integrate](integrate/README.md) | Overview of the whole project, demo, build from zero | [notes](integrate/NOTES.md), [problems](integrate/ISSUES.md) |
| [L2](L2/README.md) | Yocto layer and a tested C++ program | [notes](L2/NOTES.md) |
| [L3](L3/README.md) | Signed boot file | [notes](L3/NOTES.md) |
| [AB](AB/README.md) | A/B update with rollback | [notes](AB/NOTES.md), [problems](AB/ISSUES.md) |
| [L3b](L3b/README.md) | dm-verity root filesystem | [notes](L3b/NOTES.md), [problems](L3b/ISSUES.md) |
| [L4](L4/README.md) | fscrypt, CVE report, SBOM | [notes](L4/NOTES.md), [problems](L4/ISSUES.md) |
| [L4b](L4b/README.md) | OP-TEE applications | [notes](L4b/NOTES.md), [problems](L4b/ISSUES.md) |
| [L5](L5/README.md) | Lock-free ring buffer | [notes](L5/NOTES.md), [problems](L5/ISSUES.md) |
| [L6](L6/README.md) | Linux driver, signed device tree | [notes](L6/NOTES.md), [problems](L6/ISSUES.md) |
| [day0](day0/NOTES.md) | Checks before the labs, and the test harness `qemu-run.py` | |

The pages say what works. The problems pages say what went wrong on the way, why, and how it was fixed. "Not verified" means exactly that.

## L1: OP-TEE's own example build

The first step was OP-TEE's reference build for QEMU, before anything of this project existed: [l1_build_optee_qemu.sh](../scripts/l1_build_optee_qemu.sh). It runs a hello world application in the secure world and the tests with number 1001 of OP-TEE's test suite: 624 subtests, 0 failed, 146 test cases skipped by the filter. Evidence: [normal world](L1-normal-world-boot.log), [secure world](L1-secure-world-boot.log). The later labs use the Yocto build instead.
