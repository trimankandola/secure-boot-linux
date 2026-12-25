#!/usr/bin/env python3
"""Summarise an image's SBOM (SPDX 2.2) and compare it with the image itself.

  sbom_summary.py IMAGE.spdx.tar.zst ROOTFS.ext4
"""
import collections
import hashlib
import io
import json
import os
import re
import subprocess
import sys
import tarfile
import tempfile


def checksum(package_file):
    return next(c["checksumValue"] for c in package_file["checksums"] if c["algorithm"] == "SHA256")


def main():
    sbom, rootfs = sys.argv[1:3]
    raw = subprocess.run(["zstd", "-dcq", os.path.realpath(sbom)], capture_output=True, check=True).stdout
    with tarfile.open(fileobj=io.BytesIO(raw)) as tar:
        docs = {m.name[:-len(".spdx.json")]: json.load(tar.extractfile(m)) for m in tar if m.name.endswith(".spdx.json")}
    image = next(d for d in docs.values() if d["packages"][0]["SPDXID"].startswith("SPDXRef-Image-"))
    names = sorted(r["relatedSpdxElement"].split(":")[0][len("DocumentRef-"):] for r in image["relationships"]
                   if r["relationshipType"] == "CONTAINS")
    packages = {n: docs[n]["packages"][0] for n in names}
    files = {f["fileName"]: checksum(f) for n in names for f in docs[n].get("files", [])}
    recipes = {r["relatedSpdxElement"].split(":")[0][len("DocumentRef-recipe-"):] for n in names
               for r in docs[n]["relationships"] if r["relationshipType"] == "GENERATED_FROM" and "DocumentRef-recipe-" in r["relatedSpdxElement"]}
    print(f"{len(names)} packages from {len(recipes)} recipes, {len(files)} files with a checksum")

    print("\nlicenses (packages):")
    licenses = collections.Counter(re.sub(r"DocumentRef-[^:]*:LicenseRef-", "", p["licenseDeclared"]) for p in packages.values())
    for name, count in licenses.most_common(8):
        print(f"  {count:3}  {name}")
    print("  with GPL-3.0 or LGPL-3.0:", ", ".join(n for n, p in packages.items() if re.search(r"GPL-3", p["licenseDeclared"])) or "none")

    print("\nversions, as the CVE check will look for them:")
    for name in ("openssl", "busybox", "systemd", "linux-yocto"):
        for ref in docs.get(f"recipe-{name}", {"packages": [{}]})["packages"][0].get("externalRefs", []):
            print(f"  {ref['referenceLocator']}")

    print("\nis it in this SBOM?")
    for name in ("cryptsetup", "fscryptctl", "u-boot", "trusted-firmware-a", "optee-os", "signed-fit"):
        print(f"  {name}: {'yes' if name in recipes or name in names else 'no'}")

    print("\nfiles in the image against the SBOM:")
    with tempfile.TemporaryDirectory() as out:
        subprocess.run(["/sbin/debugfs", "-R", f"rdump / {out}", rootfs], capture_output=True, check=True)
        same, different, missing = [], [], []
        for name, want in files.items():
            try:
                with open(f"{out}/{name}", "rb") as f:
                    (same if hashlib.sha256(f.read()).hexdigest() == want else different).append(name)
            except OSError:
                missing.append(name)
        listed = {os.path.realpath(f"{out}/{n}") for n in files}
        extra = sorted(os.path.relpath(os.path.join(d, n), out) for d, _, ns in os.walk(out) for n in ns
                       if not os.path.islink(os.path.join(d, n)) and os.path.realpath(os.path.join(d, n)) not in listed)
    print(f"  same: {len(same)}, different: {len(different)}, not found: {len(missing)}")
    for name in different[:12]:
        print("  different:", name)
    for name in missing[:6]:
        print("  not found:", name)
    print(f"  in the image but not in the SBOM: {len(extra)}")
    for name in extra[:15]:
        print("   ", name)


if __name__ == "__main__":
    main()
