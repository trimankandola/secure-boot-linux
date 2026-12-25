#!/usr/bin/env python3
"""Test the dm-verity initramfs on its own: QEMU starts the kernel directly, WITHOUT U-Boot or signatures.

  initramfs_test.py BUILD_DIR WORK_DIR LOG_DIR

Runs four boots at the same time and writes one log for each:
  good        untouched image: must reach the login prompt on /dev/mapper/rootfs
  bad-tree    one byte changed in the top block of the hash tree: must panic and restart
  no-disk     root= names a partition that does not exist: must panic and restart
  no-disk-old the same with Yocto's original /init: shows whether it really hangs
"""
import glob
import gzip
import os
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

import pexpect

MiB = 1 << 20
IMAGE = "core-image-minimal-qemuarm64-secureboot.rootfs.ext4"
CHECKS = ['mount | grep " / "', "cat /sys/block/dm-0/dm/name /sys/block/dm-0/dm/uuid /sys/block/dm-0/ro",
          "dmesg | grep -iE 'verity|dm-0'", "touch /probe"]


def make_disk(path, image):
    """GPT disk with the image in a partition called rootA, as in our real layout."""
    with open(path, "wb") as f:
        f.truncate(260 * MiB)
    subprocess.run(["/sbin/sfdisk", "-q", path], input="label: gpt\nstart=2048, size=524288, name=rootA\n",
                   text=True, check=True)
    with open(path, "r+b") as disk, open(image, "rb") as src:
        disk.seek(MiB)
        shutil.copyfileobj(src, disk, MiB)


def boot(qemu, kernel, initrd, disk, root, log, limit):
    """Return what ended the boot: login, panic+reboot, or hang."""
    args = ["-M", "virt", "-cpu", "cortex-a57", "-smp", "2", "-m", "1024", "-nographic", "-no-reboot",
            "-kernel", kernel, "-initrd", initrd, "-append", f"root={root} ro console=ttyAMA0 panic=5",
            "-drive", f"file={disk},if=virtio,format=raw,snapshot=on"]
    start = time.time()
    with open(log, "w", encoding="utf-8") as out:
        q = pexpect.spawn(qemu, args, encoding="utf-8", codec_errors="replace", timeout=limit)
        q.logfile_read = out
        try:
            hit = q.expect(["login:", r"Kernel panic[^\r\n]*\r", pexpect.TIMEOUT, pexpect.EOF])
            if hit == 0:
                q.sendline("root")
                q.expect(r":~# ")
                for c in CHECKS:
                    q.sendline(c)
                    q.expect(r":~# ", timeout=30)
                return f"login after {time.time() - start:.0f} s"
            if hit == 1:
                panic = q.match.group(0)
                q.expect(pexpect.EOF, timeout=30)  # -no-reboot: QEMU ends when the kernel restarts
                return f"'{panic.strip()}', then restarted by itself after {time.time() - start:.0f} s"
            return f"no login and no restart in {limit} s" if hit == 2 else "QEMU ended early"
        finally:
            q.close(force=True)


def main():
    build, work, logs = map(os.path.abspath, sys.argv[1:4])
    deploy = f"{build}/tmp/deploy/images/qemuarm64-secureboot/"
    sysroot = f"{build}/tmp/work/x86_64-linux/qemu-helper-native/1.0/recipe-sysroot-native/usr/bin/"
    qemu = (glob.glob(sysroot + "qemu-system-aarch64")
            or glob.glob(f"{build}/tmp/work/*/*/*/recipe-sysroot-native/usr/bin/qemu-system-aarch64"))[0]
    kernel, image = deploy + "Image", deploy + IMAGE + ".verity"
    initrd = deploy + "dm-verity-image-initramfs-qemuarm64-secureboot.cpio.gz"

    good, bad = f"{work}/verity.img", f"{work}/verity-bad-tree.img"
    make_disk(good, image)
    shutil.copy(good, bad)
    # The hash tree starts after the data with one header block; the next block is the top of the tree
    top = MiB + os.path.getsize(deploy + IMAGE) // 4096 * 4096 + 4096
    with open(bad, "r+b") as f:
        f.seek(top)
        byte = f.read(1)[0]
        f.seek(top)
        f.write(bytes([byte ^ 1]))

    # A second archive after the first one replaces its files: put Yocto's original /init back
    old_dir = f"{work}/old-init"
    os.makedirs(old_dir, exist_ok=True)
    shutil.copy(f"{build}/../poky/meta/recipes-core/initrdscripts/initramfs-framework/init", old_dir)
    os.chmod(f"{old_dir}/init", 0o755)
    extra = subprocess.run(["cpio", "-o", "-H", "newc", "--quiet"], input=b"init\n", cwd=old_dir,
                           capture_output=True, check=True).stdout
    old_initrd = f"{work}/old-init.cpio.gz"
    with open(old_initrd, "wb") as out, open(initrd, "rb") as src:
        out.write(src.read() + gzip.compress(extra))

    runs = {"good": (initrd, good, "PARTLABEL=rootA", 150), "bad-tree": (initrd, bad, "PARTLABEL=rootA", 150),
            "no-disk": (initrd, good, "PARTLABEL=missing", 150),
            "no-disk-old": (old_initrd, good, "PARTLABEL=missing", 60)}
    with ThreadPoolExecutor(len(runs)) as pool:
        jobs = {n: pool.submit(boot, qemu, kernel, i, d, r, f"{logs}/06-initramfs-{n}.log", t)
                for n, (i, d, r, t) in runs.items()}
        for name, job in jobs.items():
            print(f"{name}: {job.result()}")


if __name__ == "__main__":
    main()
