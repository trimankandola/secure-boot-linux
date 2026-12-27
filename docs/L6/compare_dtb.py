#!/usr/bin/env python3
"""Compare the signed device tree with the one that QEMU, OP-TEE and U-Boot give to Linux.

  compare_dtb.py RUNNING.dtb SIGNED.dtb       (RUNNING: /sys/firmware/fdt of a device without the signed tree)
"""
import re
import subprocess
import sys


def load(dtb):
    text = subprocess.run(["dtc", "-q", "-I", "dtb", "-O", "dts", dtb], capture_output=True, text=True, check=True).stdout
    path, nodes, props, phandles = [], set(), {}, {}
    for line in map(str.strip, text.split("\n")):
        if line.endswith("{"):
            path.append(line[:-1].strip())
            nodes.add("/".join(path[1:]) or "/")
        elif line == "};":
            path.pop()
        elif path and line.endswith(";"):
            name, _, value = line[:-1].partition(" = ")
            node = "/".join(path[1:]) or "/"
            if name == "phandle":
                phandles[int(value.strip("<>"), 16)] = node
            else:
                props[node, name] = value
    return nodes, props, phandles


def same(a, b, handles_a, handles_b):
    """Equal text, or equal numbers where a reference points to the same node."""
    if a == b:
        return True
    x, y = ([int(n, 16) for n in re.findall(r"0x[0-9a-f]+", v)] for v in (a, b))
    return bool(x) and len(x) == len(y) and all(
        i == j or (i in handles_a and handles_a[i] == handles_b.get(j)) for i, j in zip(x, y))


def main():
    (nodes_a, a, ha), (nodes_b, b, hb) = load(sys.argv[1]), load(sys.argv[2])
    both = [k for k in a if k in b]
    different = [k for k in both if not same(a[k], b[k], ha, hb)]
    print(f"properties in both: {len(both)}, different: {len(different)}")
    for k in different:
        print("  different:", *k, a[k][:60], "->", b[k][:60])
    left_out = sorted(n for n in nodes_a - nodes_b if "/" not in n)
    print("devices left out:", ", ".join(n for n in left_out if not n.startswith("virtio_mmio")),
          f"and {sum(n.startswith('virtio_mmio') for n in left_out)} empty virtio_mmio slots")
    print("left out in shared nodes:", ", ".join(f"{n}:{p}" for n, p in sorted(a) if n in nodes_b and (n, p) not in b))
    print("only in the signed tree:", ", ".join(f"{n}:{p}" for n, p in sorted(b) if (n, p) not in a))


if __name__ == "__main__":
    main()
