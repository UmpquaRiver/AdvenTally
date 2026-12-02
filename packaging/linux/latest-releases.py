#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""
The Linux releases AdvenTally packages for: the newest supported Ubuntu LTS
releases (.deb) and the newest supported Fedora releases (.rpm), looked up
when CI runs, so new releases are picked up without editing anything.

  Ubuntu: Launchpad's list of Ubuntu series; LTS = YY.04 with an even YY,
          status "Current Stable Release" or "Supported".
  Fedora: Bodhi's releases in state "current" (released and maintained).

Prints a JSON list for a GitHub Actions matrix:
  [{"distro": "ubuntu", "version": "26.04", "image": "ubuntu:26.04",
    "format": "deb", "tag": "ubuntu-26.04"}, ...]

  latest-releases.py [--count 2] [--github-output]

If a service cannot be reached, the fallback list below is used and a
warning is printed, so a Launchpad or Bodhi outage does not stop CI.
"""
import argparse
import json
import os
import re
import sys
import urllib.request

FALLBACK = {"ubuntu": ["26.04", "24.04"], "fedora": ["45", "44"]}
USER_AGENT = "AdvenTally-CI (+https://github.com/UmpquaRiver/AdvenTally)"


def fetch_json(url):
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT, "Accept": "application/json"})
    with urllib.request.urlopen(request, timeout=30) as response:
        return json.load(response)


def ubuntu_lts(count):
    url = "https://api.launchpad.net/1.0/ubuntu/series"
    versions = []
    while url:
        page = fetch_json(url)
        for series in page.get("entries", []):
            version = series.get("version", "")
            status = series.get("status", "")
            match = re.fullmatch(r"(\d+)\.04", version)
            if match and int(match.group(1)) % 2 == 0 and status in ("Current Stable Release", "Supported"):
                versions.append(version)
        url = page.get("next_collection_link")
    versions.sort(key=lambda v: tuple(int(p) for p in v.split(".")), reverse=True)
    if len(versions) < count:
        raise RuntimeError(f"only {len(versions)} supported Ubuntu LTS releases listed")
    return versions[:count]


def fedora(count):
    data = fetch_json("https://bodhi.fedoraproject.org/releases/?state=current&rows_per_page=100")
    versions = sorted(
        {int(r["version"]) for r in data.get("releases", []) if re.fullmatch(r"F\d+", r.get("name", ""))},
        reverse=True,
    )
    if len(versions) < count:
        raise RuntimeError(f"only {len(versions)} current Fedora releases listed")
    return [str(v) for v in versions[:count]]


def lookup(name, function, count):
    try:
        return function(count)
    except Exception as error:  # network, JSON, or an unexpected answer
        print(f"::warning::Could not look up {name} releases ({error}); using {FALLBACK[name]}", file=sys.stderr)
        return FALLBACK[name][:count]


def main():
    parser = argparse.ArgumentParser(description=__doc__.strip().splitlines()[0])
    parser.add_argument("--count", type=int, default=2, help="releases per distro (default 2)")
    parser.add_argument("--github-output", action="store_true", help="also write matrix=... to $GITHUB_OUTPUT")
    args = parser.parse_args()

    targets = []
    for version in lookup("ubuntu", ubuntu_lts, args.count):
        targets.append({"distro": "ubuntu", "version": version, "image": f"ubuntu:{version}",
                        "format": "deb", "tag": f"ubuntu-{version}"})
    for version in lookup("fedora", fedora, args.count):
        targets.append({"distro": "fedora", "version": version, "image": f"fedora:{version}",
                        "format": "rpm", "tag": f"fedora-{version}"})

    matrix = json.dumps(targets)
    print(matrix)
    if args.github_output:
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as out:
            out.write(f"matrix={matrix}\n")
    names = ", ".join(f"{t['distro'].capitalize()} {t['version']}" for t in targets)
    print(f"Packaging for: {names}", file=sys.stderr)


if __name__ == "__main__":
    main()
