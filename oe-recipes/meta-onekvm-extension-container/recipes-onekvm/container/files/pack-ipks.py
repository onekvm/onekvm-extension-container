#!/usr/bin/env python3
"""Build an onekvm-ipks v1 gzip tar from already-deployed IPKs."""

from __future__ import annotations

import hashlib
import io
import json
import os
import sys
import tarfile


def sha256_file(path: str) -> str:
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main() -> int:
    if len(sys.argv) < 4:
        print(
            "usage: pack-ipks.py OUTPUT.ipks ROOT_PACKAGE ipk [ipk...]",
            file=sys.stderr,
        )
        return 2
    output, root = sys.argv[1], sys.argv[2]
    packages = []
    for path in sys.argv[3:]:
        if not os.path.isfile(path):
            print(f"missing IPK {path}", file=sys.stderr)
            return 1
        packages.append(
            {
                "file": os.path.basename(path),
                "sha256": sha256_file(path),
                "path": path,
            }
        )
    manifest = {
        "format": "onekvm-ipks",
        "version": 1,
        "root": root,
        "packages": [
            {"file": item["file"], "sha256": item["sha256"]} for item in packages
        ],
    }
    os.makedirs(os.path.dirname(output) or ".", exist_ok=True)
    with tarfile.open(output, "w:gz", format=tarfile.PAX_FORMAT, dereference=True) as archive:
        encoded = json.dumps(manifest, separators=(",", ":"), sort_keys=True).encode(
            "utf-8"
        )
        info = tarfile.TarInfo("bundle.json")
        info.size = len(encoded)
        info.mode = 0o644
        info.uid = 0
        info.gid = 0
        info.uname = "root"
        info.gname = "root"
        archive.addfile(info, fileobj=io.BytesIO(encoded))
        dir_info = tarfile.TarInfo("packages")
        dir_info.type = tarfile.DIRTYPE
        dir_info.mode = 0o755
        archive.addfile(dir_info)
        for item in packages:
            archive.add(item["path"], arcname=f"packages/{item['file']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
