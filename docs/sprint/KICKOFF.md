# Sprint kickoff: setup and daily prompts

## Day 0 setup (about 1 hour, in WSL2 Ubuntu)

1. **Give WSL enough memory.** In Windows, edit `%UserProfile%\.wslconfig`:
   ```
   [wsl2]
   memory=16GB
   swap=16GB
   processors=8
   ```
   Then run `wsl --shutdown` in PowerShell and reopen Ubuntu. Use less if your PC has under 24 GB RAM.
2. **Check disk space.** `df -h ~` should show about 150 GB free for the Yocto work.
3. **Install the tools:**
   ```
   sudo apt update && sudo apt install -y tmux python3-pexpect gh git
   ```
   Then install Claude Code (`npm install -g @anthropic-ai/claude-code`, or the installer from Anthropic's docs) and run `claude` once to sign in.
4. **Log in to GitHub yourself:** `gh auth login`.
5. **Get the repo and drop in the pack:**
   ```
   cd ~ && git clone https://github.com/trimankandola/secure-boot-linux.git && cd secure-boot-linux
   ```
   Copy `CLAUDE.md` and the `.claude/` folder from this pack into the repo root. These files describe how you work, so commit them in the day-0 PR.
6. **Start the session:** run `claude` in the repo root and paste the kickoff prompt below.

## Kickoff prompt (paste once, on day 0)

```
Read CLAUDE.md fully. We're starting the one-week sprint today (day 0).

First, in plain text, tell me:
1) your understanding of the goal and of how we work together (the step protocol and the gates), in 5 lines;
2) what you'll check about my environment before changing anything.

Then run the day-0 pre-flight from CLAUDE.md section 7 as a numbered step plan with time estimates. Don't change files until I say "go".
Remember: I predict before every run, you stop at every gate, and nothing goes in the docs without a log behind it.
```

## Daily prompts

Start every day with `/recall`, then paste that day's prompt.

| Day | Prompt |
| --- | --- |
| 1 | `/lab A/B update with rollback (CLAUDE.md "Day 1"). Before we touch U-Boot, show me where the qemu_arm64 environment is stored and how we'll prove it persists across a reset.` |
| 2 | `/lab L3b dm-verity (CLAUDE.md "Day 2"). Start by drawing the chain of trust from TF-A to the rootfs blocks and show where the root hash will be covered by the FIT signature. While the image builds, start L5 with /lab L5.` |
| 3 | `/lab L4a fscrypt /data and L4c cve-check + SBOM (CLAUDE.md "Day 3"). Kick off the cve-check build first since it's long, then do fscrypt while it runs.` |
| 4 | `/lab L4b OP-TEE hello-world TA (CLAUDE.md "Day 4"). Then finish L5: tests, TSan run and the latency benchmark table.` |
| 5 | `/lab L6 platform driver (CLAUDE.md "Day 5"). First prove the IRQ source: show the PL061/gpio-keys nodes in QEMU's DT and how system_powerdown raises the line. Only then write the driver.` |
| 6 | `Integration day (CLAUDE.md "Day 6"). Build scripts/demo.sh stage by stage, then do the fresh-clone check. Stop at each stage for my prediction.` |
| 7 | `Publish day (CLAUDE.md "Day 7"). Finish every docs/<lab>/README.md, update the root README, then /ship-lab each remaining branch. Finish with v1.0 release notes, resume bullets from logs only, and a 2-minute spoken walkthrough script.` |

At the end of each lab, run `/checkpoint <lab>`, then `/ship-lab <lab>`.

## Useful things to say mid-session

- `skip`: no prediction for this step.
- `skip reflection`: skip the teach-back at the checkpoint.
- `explain deeper`: walk the relevant source code with me (file and function).
- `why?`: the one-sentence intuition first, then the precise version.
- `pause`: stop after the current command and summarize where we are and what's next.
