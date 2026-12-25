#!/usr/bin/env python3
"""Summarise the JSON report of Yocto's cve-check.

  cve_summary.py REPORT.json [REPORT.json ...] [--top N]
"""
import argparse
import collections
import json


def score(issue):
    """Highest-version CVSS score that NVD gives; versions are on slightly different scales."""
    for key in ("scorev4", "scorev3", "scorev2"):
        value = float(issue.get(key) or 0)
        if value:
            return value, key[-2:]
    return 0.0, "--"


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("reports", nargs="+")
    p.add_argument("--top", type=int, default=15)
    args = p.parse_args()
    packages = []
    for name in args.reports:
        with open(name) as f:
            packages += json.load(f)["package"]

    status = collections.Counter()
    unpatched = []
    for package in packages:
        for issue in package["issue"]:
            status[issue["status"]] += 1
            if issue["status"] == "Unpatched":
                unpatched.append((*score(issue), package["name"], package["version"], issue))
    unpatched.sort(key=lambda u: (-u[0], u[2], u[4]["id"]))

    print(f"{len(packages)} recipes checked, {sum(status.values())} CVE entries:", dict(status))
    print(f"\nUnpatched: {len(unpatched)} entries, {len({u[4]['id'] for u in unpatched})} different CVEs")
    bands = collections.Counter("9.0-10 critical" if s >= 9 else "7.0-8.9 high" if s >= 7 else "4.0-6.9 medium" if s >= 4
                                else "0.1-3.9 low" if s else "no score yet" for s, *_ in unpatched)
    for band in ("9.0-10 critical", "7.0-8.9 high", "4.0-6.9 medium", "0.1-3.9 low", "no score yet"):
        print(f"  {bands[band]:5}  {band}")
    print("\nby recipe:")
    for (name, version), count in collections.Counter((u[2], u[3]) for u in unpatched).most_common(12):
        print(f"  {count:5}  {name} {version}")
    print(f"\ntop {args.top} by score (the number after the slash is the CVSS version):")
    for s, scale, name, version, issue in unpatched[:args.top]:
        text = " ".join(issue["summary"].split())
        print(f"  {s:4}/{scale} {issue['id']:16} {name} {version}  [{issue.get('vector', '')}]\n        {text[:170]}")


if __name__ == "__main__":
    main()
