#!/usr/bin/env python3
"""Package deployed IPKs with the OneKVM feed publisher's signature."""

from __future__ import annotations

import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile


MAX_PACKAGES = 64
MAX_PACKAGE_BYTES = 32 << 20
MAX_BUNDLE_BYTES = 32 << 20
MAX_PAYLOAD_BYTES = 128 << 20
IPK_NAME = re.compile(r"[a-z0-9][a-z0-9+._-]{0,126}\.ipk")
EXTENSION_NAME = re.compile(r"onekvm-extension-[a-z0-9][a-z0-9-]{0,62}")


def snapshot_ipk(path: Path, snapshot: Path) -> str:
    digest = hashlib.sha256()
    size = 0
    with path.open("rb") as source, snapshot.open("xb") as target:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            size += len(chunk)
            if size > MAX_PACKAGE_BYTES:
                raise ValueError(f"IPK exceeds 32 MiB: {path}")
            target.write(chunk)
            digest.update(chunk)
    return digest.hexdigest()


def sign_manifest(args: argparse.Namespace, work: Path, manifest: bytes) -> bytes:
    manifest_path = work / "bundle.json"
    manifest_path.write_bytes(manifest)
    signature = work / "bundle.json.asc"
    gpg = ["gpg", "--no-options", "--batch", "--no-tty"]
    signer = [*gpg, "--homedir", str(args.signing_home)]
    keys = subprocess.check_output(
        [*signer, "--with-colons", "--list-secret-keys", args.signing_key],
        text=True,
    )
    primary = [line.split(":") for line in keys.splitlines() if line.startswith("sec:")]
    if len(primary) != 1 or primary[0][2:4] != ["256", "19"] or primary[0][16] != "nistp256":
        raise ValueError("IPKS requires a single ECDSA P-256 feed signing key")
    # The feed ID selects the primary key. Require that key specifically.
    fingerprints = [line.split(":")[9] for line in keys.splitlines() if line.startswith("fpr:")]
    command = [
        *signer, "--local-user", fingerprints[0] + "!", "--digest-algo", "SHA256",
        "--armor", "--detach-sign", "--output", str(signature),
    ]
    if args.passphrase_file:
        command.extend(["--pinentry-mode", "loopback", "--passphrase-file", str(args.passphrase_file)])
    subprocess.run([*command, "--", str(manifest_path)], check=True, stdin=subprocess.DEVNULL)

    verification_home = work / "verify"
    verification_home.mkdir(mode=0o700)
    verifier = [*gpg, "--no-autostart", "--homedir", str(verification_home)]
    keyring = verification_home / "feed.gpg"
    subprocess.run(
        [*verifier, "--dearmor", "--output", str(keyring), str(args.public_key)],
        check=True,
    )
    subprocess.run(
        [
            *verifier, "--no-default-keyring", "--keyring", str(keyring),
            "--trust-model", "always", "--verify", str(signature), str(manifest_path),
        ],
        check=True,
    )
    return signature.read_bytes()


def add_bytes(archive: tarfile.TarFile, name: str, data: bytes) -> None:
    info = tarfile.TarInfo(name)
    info.size = len(data)
    info.mode = 0o644
    archive.addfile(info, fileobj=io.BytesIO(data))


def pack(args: argparse.Namespace) -> None:
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".ipks-", dir=args.output.parent) as temporary:
        work = Path(temporary).resolve()
        packages = []
        filenames = set()
        payload_size = 0
        for source in args.ipks:
            if not source.is_file() or not IPK_NAME.fullmatch(source.name) or source.name in filenames:
                raise ValueError(f"missing, duplicate or invalid IPK: {source}")
            filenames.add(source.name)
            snapshot = work / source.name
            digest = snapshot_ipk(source, snapshot)
            payload_size += snapshot.stat().st_size
            if payload_size > MAX_PAYLOAD_BYTES:
                raise ValueError("IPKS expanded payload exceeds 128 MiB")
            packages.append({
                "file": source.name,
                "sha256": digest,
            })
        manifest = json.dumps(
            {
                "format": "onekvm-ipks",
                "version": 1 if args.unsigned_development else 2,
                "root": args.root,
                "packages": packages,
            },
            separators=(",", ":"), sort_keys=True,
        ).encode("utf-8")
        signature = None if args.unsigned_development else sign_manifest(args, work, manifest)
        output = work / "output.ipks"
        with tarfile.open(output, "w:gz", format=tarfile.PAX_FORMAT) as archive:
            add_bytes(archive, "bundle.json", manifest)
            if signature is not None:
                add_bytes(archive, "bundle.json.asc", signature)
            for item in packages:
                filename = item["file"]
                archive.add(work / filename, arcname=f"packages/{filename}")
        if output.stat().st_size > MAX_BUNDLE_BYTES:
            raise ValueError("IPKS exceeds 32 MiB")
        os.replace(output, args.output)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--signing-home", type=Path)
    parser.add_argument("--signing-key")
    parser.add_argument("--public-key", type=Path)
    parser.add_argument("--passphrase-file", type=Path)
    parser.add_argument("--unsigned-development", action="store_true")
    parser.add_argument("output", type=Path)
    parser.add_argument("root")
    parser.add_argument("ipks", nargs="+", type=Path)
    args = parser.parse_args()
    if not EXTENSION_NAME.fullmatch(args.root) or len(args.ipks) > MAX_PACKAGES:
        parser.error("provide a root extension package name and at most 64 IPKs")
    signing = (args.signing_home, args.signing_key, args.public_key)
    if args.unsigned_development:
        if any(signing) or args.passphrase_file:
            parser.error("--unsigned-development cannot be combined with signing options")
    elif not all(signing):
        parser.error("--signing-home, --signing-key and --public-key are required for a signed IPKS")
    try:
        pack(args)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"pack-ipks: {error}\n")


if __name__ == "__main__":
    main()
