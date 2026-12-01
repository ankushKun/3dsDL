#!/usr/bin/env python3
"""Proves a stress test left an SD card's files as they were.

  python3 -I scripts/sd-check.py save /Volumes/3DS before.json
  python3 -I scripts/sd-check.py compare /Volumes/3DS before.json

save records every file's size and SHA-256. compare reads the card again
and lists what is missing, changed or new, leaving out what 3dsDL and the
system rewrite on their own (3dsDL's folder, the title databases, macOS's
dot files). Exit status 1 when a file that was there is gone or differs;
new files (leftovers of a stop) are listed but are not damage.
"""

import hashlib
import json
import os
import sys

EXPECTED = ("3ds/3dsDL/", ".Spotlight-V100/", ".fseventsd/", ".Trashes/")


def expected(path):
    parts = path.split("/")
    return (path.startswith(EXPECTED) or parts[-1].startswith("._") or
            parts[-1] == ".DS_Store" or
            (path.startswith("Nintendo 3DS/") and "dbs" in parts))


def read(root):
    files = {}
    for folder, _, names in os.walk(root):
        for name in names:
            full = os.path.join(folder, name)
            digest = hashlib.sha256()
            with open(full, "rb") as handle:
                for block in iter(lambda: handle.read(1 << 20), b""):
                    digest.update(block)
            path = os.path.relpath(full, root).replace(os.sep, "/")
            files[path] = [os.path.getsize(full), digest.hexdigest()]
    return files


def main():
    if len(sys.argv) != 4 or sys.argv[1] not in ("save", "compare"):
        sys.exit(__doc__)
    command, root, manifest = sys.argv[1:]
    now = read(root)
    if command == "save":
        with open(manifest, "w") as handle:
            json.dump(now, handle)
        print(f"{len(now)} files saved to {manifest}")
        return
    with open(manifest) as handle:
        before = json.load(handle)
    report = {
        "missing": sorted(p for p in before if p not in now),
        "changed": sorted(p for p in before if p in now and now[p] != before[p]),
        "new": sorted(p for p in now if p not in before),
    }
    bad = 0
    for kind, paths in report.items():
        for path in paths:
            if not expected(path):
                bad += kind != "new"
                print(f"{kind}: {path}")
    print(f"{len(before)} files before, {len(now)} now, {bad} missing or changed")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
