#!/usr/bin/env python3
"""Compute a dm-verity root hash by hand, to compare with veritysetup.

  verity_tree.py IMAGE SALT_HEX [--path BLOCK]

Data blocks are 1024 bytes and hash blocks 4096, as in our image. Every hash is
SHA-256(salt + block). A hash block holds 128 hashes of 32 bytes.
"""
import argparse
import hashlib

DATA, HASH, DIGEST = 1024, 4096, 32
PER_BLOCK = HASH // DIGEST


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("image")
    p.add_argument("salt")
    p.add_argument("--path", type=int, help="also print the hashes from this data block up to the root")
    args = p.parse_args()
    salt = bytes.fromhex(args.salt)

    def h(block):
        return hashlib.sha256(salt + block).digest()

    with open(args.image, "rb") as f:
        data = f.read()
    level = [h(data[i:i + DATA]) for i in range(0, len(data), DATA)]
    print(f"data blocks: {len(level)}")
    index, n = args.path, 0
    while True:
        if index is not None:
            print(f"  level {n}, hash {index}: {level[index].hex()[:16]}...")
            index //= PER_BLOCK
        if len(level) == 1:
            break
        # Pack the hashes into 4096-byte blocks, fill the last one with zeros, and hash those
        packed = b"".join(level)
        packed += bytes(-len(packed) % HASH)
        level = [h(packed[i:i + HASH]) for i in range(0, len(packed), HASH)]
        n += 1
        print(f"level {n}: {len(level)} hash block{'s' if len(level) > 1 else ''}")
    print(f"root hash: {level[0].hex()}")


if __name__ == "__main__":
    main()
