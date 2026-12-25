#!/usr/bin/env python3
"""What does verity's "restart" policy do? QEMU starts the kernel directly, WITHOUT U-Boot or signatures.

  policy_test.py BUILD_DIR WORK_DIR LOG_DIR     needs bad-unused.wic and bad-systemd.wic in WORK_DIR
"""
import glob
import gzip
import os
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

import pexpect


def boot(qemu, deploy, initrd, disk, log):
    args = ["-M", "virt", "-cpu", "cortex-a57", "-smp", "2", "-m", "1024", "-nographic", "-no-reboot",
            "-kernel", deploy + "Image", "-initrd", initrd, "-append", "root=PARTLABEL=rootA ro console=ttyAMA0 panic=5",
            "-drive", f"file={disk},if=virtio,format=raw,snapshot=on"]
    start = time.time()
    with open(log, "w", encoding="utf-8") as out:
        q = pexpect.spawn(qemu, args, encoding="utf-8", codec_errors="replace", timeout=200)
        q.logfile_read = out
        try:
            if q.expect(["login:", pexpect.EOF]) == 1:  # -no-reboot: QEMU ends when the kernel restarts
                return f"restarted during boot, after {time.time() - start:.0f} s"
            q.sendline("root")
            q.expect(r":~# ")
            for c in ("dmsetup table rootfs", "dmsetup status rootfs"):
                q.sendline(c)
                q.expect(r":~# ", timeout=30)
            q.sendline("cat /usr/bin/pmu-hello > /dev/null")
            hit = q.expect([pexpect.EOF, r":~# "], timeout=30)
            return "reached the login, then " + ("restarted when the file was read" if hit == 0 else "kept running")
        finally:
            q.close(force=True)


def main():
    build, work, logs = map(os.path.abspath, sys.argv[1:4])
    deploy = f"{build}/tmp/deploy/images/qemuarm64-secureboot/"
    qemu = glob.glob(f"{build}/tmp/work/x86_64-linux/qemu-helper-native/1.0/recipe-sysroot-native/usr/bin/qemu-system-aarch64")[0]
    # A second archive after the first one replaces its files: the same script with the "restart" policy
    script = open(f"{build}/../meta-security/recipes-core/initrdscripts/initramfs-framework-dm/dmverity").read()
    old = "        --hash-offset=${DATA_SIZE} \\\n"
    assert script.count(old) == 1
    os.makedirs(f"{work}/restart/init.d", exist_ok=True)
    with open(f"{work}/restart/init.d/80-dmverity", "w") as f:
        f.write(script.replace(old, old + "        --restart-on-corruption \\\n"))
    extra = subprocess.run(["cpio", "-o", "-H", "newc", "--quiet"], input=b"init.d/80-dmverity\n",
                           cwd=f"{work}/restart", capture_output=True, check=True).stdout
    initrd = f"{work}/restart.cpio.gz"
    with open(initrd, "wb") as out, open(deploy + "dm-verity-image-initramfs-qemuarm64-secureboot.cpio.gz", "rb") as src:
        out.write(src.read() + gzip.compress(extra))
    with ThreadPoolExecutor(2) as pool:
        jobs = {n: pool.submit(boot, qemu, deploy, initrd, f"{work}/bad-{n}.wic", f"{logs}/16-restart-policy-{n}.log")
                for n in ("unused", "systemd")}
        for n, job in jobs.items():
            print(f"restart policy, changed byte in {n} file: {job.result()}")


if __name__ == "__main__":
    main()
