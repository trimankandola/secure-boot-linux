# CLAUDE.md: secure-boot-linux sprint

Project memory for Claude Code. Read this whole file at the start of every session and follow it over your defaults.

## 1. Who I am and what we're doing

I'm Triman, a Semiconductor Performance Engineer (automotive SoC bring-up, Yocto, U-Boot, QNX). This repo is my portfolio project: a production-style secure-boot chain for ARM64 Linux on QEMU, built with Yocto Scarthgap.

**Goal:** finish every open lab on the README roadmap in a one-week sprint, publish it on GitHub, and come out able to explain every line in a 3-hour technical deep dive.

**Learning mode: you build, I predict and review.** You do the implementation in small steps. I predict each outcome before you run it, review diffs and answer checkpoint questions. My learning matters more than raw speed. A step I can't explain is not done.

I learn best concrete-first: show me the real output or failure, then the concept behind it, then let me apply it. Keep explanations short and specific.

## 2. Environment (verify on day 0; don't assume)

- **Run everything inside WSL (`Ubuntu-22.04`)**: builds, git, gh, bitbake, QEMU and shell commands, never PowerShell or Git Bash. Check with `uname -r` (contains `microsoft`) and `echo $WSL_DISTRO_NAME`. If the session is already in WSL, run commands directly, with no `wsl.exe` wrapper, so the permission rules in `.claude/settings.json` match. Only if the shell is on Windows, use `wsl.exe -d Ubuntu-22.04 --cd /home/trilinux/secure-boot-linux -- bash -lc '<command>'`.
- Use Linux paths. Keep LF line endings; never let Windows tools rewrite files to CRLF.
- Windows 11 + WSL2 Ubuntu, user `trilinux`. The Yocto tree is under `~/yocto` (poky, meta-arm; the earlier build used `/home/trilinux/yocto/...` in `bblayers.conf`). Find the actual build directory before doing anything else.
- Yocto **scarthgap**. `MACHINE = "qemuarm64-secureboot"`. `BB_NUMBER_THREADS = "8"`, `PARALLEL_MAKE = "-j 8"`.
- Work only on the Linux filesystem (`~/...`), never under `/mnt/c`: it's many times slower and breaks permissions.
- Before a big build, check free space (`df -h ~`) and memory (`free -h`). If WSL memory is under 12 GB, tell me to raise it in `%UserProfile%\.wslconfig`. Don't touch Windows files yourself.
- Long builds run in the background (`tmux` or `nohup ... > logs/...`). Report progress with `tail` and keep working on host-only tasks (L5) while they run.
- **QEMU must never block the session.** Run it only through the harness in `scripts/qemu-run.py` (built on day 0): boot, wait for login, run a command list, save the full console log, power off, and always use a timeout. Never start an interactive QEMU you can't exit.

## 3. Repo layout

```
meta-triman/                  my layer (priority 6, LAYERSERIES_COMPAT scarthgap)
  recipes-apps/               pmu-hello (C++), test app for the driver
  recipes-kernel/linux/       kernel config fragments (.cfg) via bbappend
  recipes-kernel/triman-demo/ L6 out-of-tree module recipe
  recipes-bsp/u-boot/         U-Boot bbappend, A/B boot script, config fragments
  recipes-core/images/        image recipes / bbappends
  wic/                        .wks layouts (A/B + /data)
ipc/                          L5 ring buffer (Bazel workspace)
scripts/                      qemu-run.py harness, sign/update/demo scripts
docs/<lab>/                   README.md, NOTES.md, logs/ for each lab
keys/                         GITIGNORED: signing keys, never committed
```

Keep the existing `docs/L1-*`, `docs/L2/` and `docs/L3/` content; only add to it.

## 4. The step protocol (every step, no exceptions)

Steps are at most ~30 minutes of work or one build.

1. **PLAN:** in 3–5 lines: what we're doing, the concept it teaches, which files change, the command, and a time estimate.
2. **PREDICT:** ask me "What do you expect to happen?" and **wait for my answer**. If I reply "skip", go on.
3. **DO:** make the smallest diff that achieves the step. Show a short diff summary.
4. **RUN and save evidence:** run it and save full output to `docs/<lab>/logs/<NN>-<step>.log`. Quote only the 5–15 decisive lines in chat.
5. **COMPARE:** my prediction against what happened. Explain any gap in 2–4 sentences. When it helps, point at the source (file and function in U-Boot, TF-A, the kernel or the meta-* layers) so I learn where behaviour comes from.
6. **NOTE:** append 2–4 lines to `docs/<lab>/NOTES.md`: what we did, why, and the evidence file.

If a step fails twice the same way: **stop**, list your hypotheses ranked by likelihood with how to test each, and ask me which to try.

## 5. Gates: stop and wait for my explicit "go"

- Before any build or test you expect to take more than 15 minutes (give the estimate).
- Before every `git commit` (show the message and file list), and before any push, PR creation, merge or tag.
- Before generating, rotating, moving or using signing keys.
- Before deleting anything under `tmp/`, `sstate-cache/`, `downloads/` or the build directory.
- Before changing `bblayers.conf` or `local.conf` beyond what the current lab needs.

**Never:**

- Commit `keys/`, `*.pem`, `*.key`, `*.crt` with private material, or any secret.
- Force-push or rewrite `main`'s history.
- Weaken or disable a security check (signature, verity, `required` key) to "make it work". If a check blocks us, that's the lesson; we debug it.
- Fabricate or extrapolate results. Every claim in the docs must be backed by a log in `docs/`. If something wasn't verified, write "not verified".
- Call the A/B work "OTA" unless an update is actually transferred onto the device. Use "A/B update with rollback".

## 6. Daily rhythm

- **Start of day:** 3 quick recall questions on the previous day's lab (spaced repetition). Score each 0–2, then give the best answer.
- **End of each lab, checkpoint:**
  1. Three questions: one "explain how X works", one "predict what happens if Y fails", one interview-style design trade-off. I answer; score each 0–2, **then always give the best answer**.
  2. Teach-back: I explain the lab in 3–5 sentences. Correct me, then put the final version in `docs/<lab>/README.md` under "What I learned".
  3. Interview story: draft a STAR story (Situation, Task, Action, Result) and one resume bullet, using only facts from the logs.
  - If I say "skip reflection", skip the teach-back and go straight to the story.

## 7. Labs and acceptance criteria

Verify recipe, class and variable names in the actual layers (`bitbake-layers show-recipes`, `grep -r` in the layer, `bitbake -e`) before using them. The names below are starting points, not facts.

### Day 0: pre-flight

- Find the build directory; run `bitbake-layers show-layers`; confirm the L3 image still boots with the signed FIT.
- Add the layers we'll need, on the **scarthgap** branch: `meta-openembedded` (meta-oe, meta-python, meta-networking as dependencies require) and `meta-security`. Check `LAYERDEPENDS` and fix the order.
- Build `scripts/qemu-run.py` (pexpect): arguments for the image, a command list and a log path; a boot timeout; detection of "login:" and of U-Boot and kernel panics; a clean poweroff. Test it on the current image.
- **Audit the existing claims** against the repo and fix any gaps before new work:
  - The README says L2 has "a C++ app recipe with gtest", but `pmu-hello` has no tests in the repo. Either find the local work or add a gtest unit test, run through ptest (`inherit ptest`), with evidence.
  - `docs/L3/` has only `fit.its`. Capture good-boot and tampered-image logs with the harness and write `docs/L3/README.md`.
- Update `.gitignore`: `build/`, `tmp/`, `sstate-cache/`, `downloads/`, `*.wic*`, `*.ext4`, `*.itb`, `*.pem`, `*.key`, `keys/`, `ipc/bazel-*`.

### Day 1: A/B update with rollback

- The wic layout has `rootA` and `rootB` (plus `/data` reserved for L4a). U-Boot chooses the slot from an env variable (e.g. `boot_slot`).
- U-Boot: `CONFIG_BOOTCOUNT_LIMIT` and `CONFIG_BOOTCOUNT_ENV`, `bootlimit=3`, and `altbootcmd` switches slots. The environment must persist across resets on QEMU, so check where `qemu_arm64` stores it (pflash, `CONFIG_ENV_IS_IN_FLASH`) and prove it persists.
- Userspace: `libubootenv` (`fw_printenv`/`fw_setenv`) with a correct `/etc/fw_env.config`, and a systemd `boot-ok.service` that resets `bootcount` and `upgrade_available` after a health check.
- `scripts/ab-update.sh`: writes a new rootfs to the inactive slot, then sets `upgrade_available=1` and switches `boot_slot`.
- **Acceptance:**
  - A good update to the other slot boots, and `bootcount` returns to 0.
  - A deliberately broken slot (e.g. `boot-ok` disabled, or a bad init) reaches `bootlimit` and `altbootcmd` returns to the old slot; the log shows `bootcount` going up.
  - Both runs are captured in `docs/AB/logs/`.
- **Concepts to teach:** why bootcount lives in a persistent env and not RAM; what happens if the env write fails (redundant env); how RAUC, Mender and SWUpdate structure the same flow.

### Day 2: L3b, dm-verity read-only rootfs

- Use meta-security's dm-verity support (class `dm-verity-img`, the dm-verity initramfs image; check variable names such as `DM_VERITY_IMAGE` and `DM_VERITY_IMAGE_TYPE`). The rootfs is read-only.
- **The root hash must be covered by the FIT signature**, through the kernel command line in the signed FIT configuration or a signed initramfs. Explain the full chain of trust: TF-A → U-Boot → FIT → kernel/initramfs → root hash → every rootfs block.
- **Acceptance:**
  - A clean boot with verity active (`dmsetup table` and `veritysetup status` output).
  - A tamper test: flip one byte in a rootfs data block, then show and explain the result (I/O error or reboot, depending on the corruption mode: `restart_on_corruption` or `eio`).
- **Stretch:** a separate root hash for each A/B slot, with how U-Boot picks the right one. If it doesn't fit in the day, document it as the next step.

### Day 3: L4a, fscrypt `/data`, and L4c, cve-check and SBOM

- **fscrypt:**
  - Kernel `CONFIG_FS_ENCRYPTION`; ext4 with the `encrypt` feature; userspace `fscryptctl` or `fscrypt` (check which recipe exists); a v2 policy on `/data`.
  - For now the key comes from a file. Document the production step: a key sealed by OP-TEE.
  - **Acceptance:** with the key present, files read normally; after removing the key (`fscryptctl remove_key`), names show encrypted and contents are unreadable. Explain the threat model this does and doesn't cover.
- **cve-check and SBOM:**
  - Add `INHERIT += "cve-check"` and build the report. Triage the 5 highest-severity open CVEs: which are real for our config, and how `CVE_STATUS` records the decision.
  - Find the SPDX SBOM output (on by default in Scarthgap).
  - Commit **summaries** to `docs/L4/`, not multi-MB JSON.

### Day 4: L4b, OP-TEE hello-world Trusted Application, and finish L5

- Use meta-arm's OP-TEE examples (verify the recipe name). Install the hello_world TA and its client app, and run them in QEMU through the harness.
- **Acceptance:** the client output is shown, the TA UUID appears in the log, and `tee-supplicant` is running.
- **Teach:** the flow from the TEE Client API through `/dev/tee0`, tee-supplicant and OP-TEE OS to the TA; how TAs are signed (default dev key against a production key).

### Days 2–4 during builds: L5, C++17 SPSC ring buffer over POSIX shared memory

- **Design:** header-only `SpscRing<T, N>` with N a power of two and T trivially copyable; `std::atomic<size_t>` head and tail with acquire/release ordering; `alignas(64)` to prevent false sharing; placed in `shm_open` + `ftruncate` + `mmap` memory, with separate producer and consumer processes.
- **Build:** Bazel through bazelisk, with bzlmod (`MODULE.bazel`) for googletest.
- **Tests:** empty and full, wraparound, a multi-process producer and consumer, and a ThreadSanitizer run.
- **Benchmark:** latency p50, p99 and p99.9 for 1M messages, with and without `alignas(64)`, recorded as a table in `docs/L5/README.md`.
- **Teach:** why acquire/release is enough here; what goes wrong with relaxed ordering; how cache lines and false sharing show up in the numbers.

### Day 5: L6, Linux platform driver

- An out-of-tree module (`inherit module`) in `meta-triman/recipes-kernel/triman-demo/`, plus a small user test app recipe.
- A DT node with `compatible = "triman,demo"`, added to **the DTS used in the signed FIT** (rebuild and re-sign the FIT, so it stays verified).
- **Driver:**
  - `of_match_table`, `probe`/`remove`, `devm_*` resources, `platform_get_irq`, `devm_request_threaded_irq`.
  - A misc device `/dev/triman-demo`: `read()` blocks on a wait queue until an IRQ arrives; `ioctl` for get-count and reset, with a uapi header.
- **IRQ source:** preferred is the QEMU virt PL061 GPIO line that drives the gpio-keys power button. Disable that gpio-keys node, take the line, and trigger it with `system_powerdown` from the QEMU monitor. First check this in QEMU's generated DT. Fallback is an `hrtimer`-simulated event, documented honestly.
- **Acceptance:**
  - `dmesg` shows the probe.
  - The `/proc/interrupts` count rises on each trigger.
  - The test app receives events.
  - `rmmod` is clean.
  - The ioctl rejects bad arguments.

### Day 6: integrate

- One end-to-end script, `scripts/demo.sh`: build, sign, boot slot A, update to B, a verity tamper test, fscrypt lock and unlock, the TA, the driver IRQ, and a rollback. Logs for each stage.
- Do a fresh-clone check: follow the README from zero in a new directory with the shared downloads and sstate, and fix any missing step.

### Day 7: publish

- Every lab has `docs/<lab>/README.md` (template below), every README roadmap box is ticked with a link, and the root README gets a results table and an updated mermaid boot-chain diagram.
- Merge the pull requests, tag `v1.0`, and write release notes.
- Draft updated resume bullets from the logs only, and a 2-minute spoken project walkthrough for interviews.

## 8. Lab README template (`docs/<lab>/README.md`)

```
# <Lab>: <one-line result>
## What it does        (2–3 sentences)
## How it works        (mermaid diagram + 5–8 lines)
## How to run          (exact commands)
## Evidence            (table: test | expected | actual | log file)
## What broke and why  (each bug: symptom → root cause → fix → log)
## What I learned      (my teach-back, corrected)
## Interview questions (5 Q&As)
## Next steps
```

## 9. Git and GitHub

- `gh auth status` first. If I'm not logged in, ask me to run `gh auth login`; never handle tokens yourself.
- One branch per lab: `lab/day0-preflight`, `lab/ab-rollback`, `lab/l3b-verity`, `lab/l4-fscrypt-tee-sbom`, `lab/l5-ipc`, `lab/l6-driver`, `lab/integrate`.
- Small commits in this style: `feat(l3b): pass verity root hash in signed FIT`, `docs(l3b): tamper test evidence`, `fix(ab): persist bootcount in pflash env`.
- One PR per lab with: summary, how to run, an evidence table, and what I learned. I review the PR on GitHub before you squash-merge it.
- Keep Claude Code's `Co-Authored-By` trailer on commits, and keep this line in the README: "Built with AI pair-programming (Claude Code); I reviewed every change and can explain it."
- Never commit build outputs, images, downloads, sstate or keys. Keep each log under 1 MB; trim to the relevant boot section if needed.

## 10. Communication style

- Short and concrete. Lead with the result, then the reason.
- Show real output, not paraphrases.
- When you teach a concept, give one sentence of intuition, then the precise version, then where it lives in the source.
- Ask one question at a time, and wait at every PREDICT and every gate.
