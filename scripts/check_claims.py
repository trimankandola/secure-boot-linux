#!/usr/bin/env python3
"""Check the main README: every claim must be in a log, and every link must work.

  check_claims.py          run in the main folder of the repository
"""
import os
import re
import subprocess
import sys

# (claim on the front page, file, text that proves it)
CLAIMS = [
    ("30 of 30 checks, about 10 minutes", "docs/integrate/logs/03-demo.log", r"^30 of 30 checks passed, 5\d\d seconds"),
    ("30 of 30 from a fresh copy", "docs/integrate/logs/06-fresh-demo.log", r"^30 of 30 checks passed"),
    ("signed start", "docs/integrate/logs/03-demo.log", r"sha256,rsa2048:dev\+ OK"),
    ("changed kernel refused", "docs/integrate/logs/03-demo.log", r"Bad hash value for 'hash-1' hash node in 'kernel-1'"),
    ("changed file noticed", "docs/integrate/logs/03-demo.log", r"data block 9920 is corrupted"),
    ("stolen disk", "docs/integrate/logs/demo/4-stolen-disk.log", r"^cat: .*Required key not available"),
    ("good update kept", "docs/integrate/logs/03-demo.log", r"update confirmed, keeping slot B"),
    ("bad update rolled back", "docs/integrate/logs/03-demo.log", r"too many failed boots, going back to slot B"),
    ("kernel, corrected hash", "docs/L3/logs/02b-tampered-kernel-rehashed.log", r"Failed to verify required signature"),
    ("initramfs, corrected hash", "docs/L3b/logs/09d-initramfs-changed-hash-corrected.log", r"Failed to verify required signature"),
    ("device tree, corrected hash", "docs/L6/logs/05b-byte-changed-hash-corrected.log", r"Failed to verify required signature"),
    ("I/O error for a changed file", "docs/L3b/logs/15a-unused-file.log", r"Input/output error"),
    ("rollback: failing service", "docs/AB/logs/36a-rollback-unhealthy-service.log", r"too many failed boots, going back to slot A"),
    ("rollback: kernel panic", "docs/AB/logs/36b-rollback-bad-init.log", r"Kernel panic"),
    ("rollback: changed kernel", "docs/AB/logs/28c-update-fails-rollback.log", r"Bad Data Hash|Bad hash"),
    ("rollback: parts that do not match", "docs/L3b/logs/14b-new-root-old-boot.log", r"too many failed boots, going back to slot A"),
    ("secret readable before", "docs/L4/logs/01b-stolen-disk-before.log", r"FAKE-SECRET-KEPT: found [1-9]"),
    ("secret not found after", "docs/L4/logs/08-stolen-disk-after.log", r"FAKE-SECRET: found 0 time"),
    ("file name not found after", "docs/L4/logs/08-stolen-disk-after.log", r"trips.txt: found 0 time"),
    ("two CVEs open", "docs/L4/logs/14-cve-after-verdicts.log", r"CVE-2026-43198 linux-yocto: Unpatched"),
    ("two CVEs open", "docs/L4/logs/14-cve-after-verdicts.log", r"CVE-2026-5450 glibc: Unpatched"),
    ("OP-TEE refuses a changed application", "docs/L4b/logs/09c-root-changes-the-app.log", r"Opensession failed with code 0xffff000f"),
    ("driver: 50 rounds", "docs/L6/logs/13b-device-removed-while-waiting.log", r"^rounds 50"),
    ("simpler driver crashed", "docs/L6/logs/13e-simple-driver-crash.log", r"Internal error: Oops"),
    ("ring buffer 8.8 ns", "docs/L5/logs/11-benchmark.log", r"^\| alignas\(64\) .*\| 8\.8 \("),
    ("ring buffer 26.7 ns", "docs/L5/logs/11-benchmark.log", r"^\| next to each other .*\| 26\.7 \("),
    ("Trusted Board Boot is off", "docs/day0/logs/01-layers-and-tfa.log", r"TRUSTED_BOARD_BOOT\s*:= 0"),
    ("verity can be left out at the prompt", "docs/L3b/logs/10-initramfs-left-out.log", r"login:"),
    ("OP-TEE test suite: 624 subtests", "docs/L1-normal-world-boot.log", r"^624 subtests of which 0 failed"),
]
# These must not appear in the driver's log
ABSENT = [("no kernel error in 50 rounds", "docs/L6/logs/13b-device-removed-while-waiting.log", r"^\[ *[\d.]+\] .*(Oops|BUG |BUG:|WARNING:|Unable to handle|Poison)")]


def slug(heading):
    return re.sub(r"[^\w\- ]", "", re.sub(r"[`*~]", "", heading)).strip().lower().replace(" ", "-")


def broken_links():
    pages = subprocess.run(["git", "ls-files", "-co", "--exclude-standard", "*.md"], capture_output=True, text=True, check=True).stdout.split()
    count, broken = 0, []
    for page in pages:
        text = re.sub(r"```.*?```", "", open(page, encoding="utf-8").read(), flags=re.S)
        for link in re.findall(r"\]\(([^)\s]+)\)", text):
            if link.startswith("http"):
                continue
            count += 1
            path, _, anchor = link.replace("%25", "%").partition("#")
            target = os.path.normpath(os.path.join(os.path.dirname(page), path)) if path else page
            if not os.path.exists(target):
                broken.append(f"{page}: {link} (missing)")
            elif anchor and anchor not in {slug(h) for h in re.findall(r"^#+ (.*)$", open(target, encoding="utf-8").read(), re.M)}:
                broken.append(f"{page}: {link} (no such heading)")
    return len(pages), count, broken


def main():
    failed = 0
    for wanted, claims in ((True, CLAIMS), (False, ABSENT)):
        for claim, path, pattern in claims:
            text = open(path, encoding="utf-8", errors="replace").read()
            # The first line of a console log is our own command, not a result
            body = text.split("\n", 1)[1] if text.startswith("# 20") else text
            good = bool(re.search(pattern, body, re.M)) == wanted
            failed += not good
            print(f"{'ok    ' if good else 'FAILED'}  {claim:40} {path}")
    pages, count, broken = broken_links()
    print(f"\n{len(CLAIMS) + len(ABSENT) - failed} of {len(CLAIMS) + len(ABSENT)} claims are in the logs")
    print(f"{pages} pages, {count} internal links, broken: {len(broken)}")
    print("\n".join(broken))
    return bool(failed or broken)


if __name__ == "__main__":
    sys.exit(main())
