#!/usr/bin/env python3
"""Change one bit of one file inside a partition of a disk image, without going through the filesystem.

  flip_byte.py DISK PARTITION FILE      for example: flip_byte.py copy.wic rootA /usr/bin/pmu-hello
"""
import re
import subprocess
import sys
import tempfile

BLOCK = 1024  # block size of our ext4 image


def run(*cmd):
    return subprocess.run(cmd, capture_output=True, text=True, check=True).stdout


def main():
    disk, name, path = sys.argv[1:4]
    line = next(l for l in run("/sbin/sfdisk", "-d", disk).splitlines() if f'name="{name}"' in l)
    start, size = (int(re.search(rf"{k}=\s*(\d+)", line).group(1)) * 512 for k in ("start", "size"))
    with open(disk, "r+b") as f, tempfile.NamedTemporaryFile() as part:
        f.seek(start)
        part.write(f.read(size))
        part.flush()
        # The first extent, such as "(0-5):9536-9541": take the block in the middle
        first, last = map(int, re.search(r"\(\d+-\d+\):(\d+)-(\d+)",
                                         run("/sbin/debugfs", "-R", f"stat {path}", part.name)).groups())
        block = (first + last) // 2
        at = start + block * BLOCK + 100
        f.seek(at)
        old = f.read(1)[0]
        f.seek(at)
        f.write(bytes([old ^ 1]))
    print(f"{name} {path}: block {block}, byte {at} of the disk: 0x{old:02x} -> 0x{old ^ 1:02x}")


if __name__ == "__main__":
    main()
