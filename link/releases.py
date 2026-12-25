#!/usr/bin/python3
"""Check stable GitHub releases on request. Never execute a download."""
import hashlib
import json
import os
import platform
import re
import sys
import tempfile
import urllib.request
from pathlib import Path

CURRENT = (0, 6, 0)
REPO = "andershfranzen/RetroBridge"
LIMIT = 128 * 1024 * 1024


def candidate(releases):
    for release in releases:
        tag = release["tag_name"]
        if release["draft"] or release["prerelease"] or not re.fullmatch(r"v\d+\.\d+\.\d+", tag):
            continue
        if tuple(map(int, tag[1:].split("."))) <= CURRENT:
            continue
        filename = f"RetroBridge-Community-{tag[1:]}-{platform.machine()}.tar.gz"
        for item in release["assets"]:
            if item["name"] != filename:
                continue
            digest = item.get("digest") or ""
            if not re.fullmatch("sha256:[0-9a-f]{64}", digest):
                raise ValueError("Missing GitHub SHA-256 digest")
            return tag, filename, digest[7:]
    return None


def download(stream, path, digest):
    h = hashlib.sha256()
    with tempfile.NamedTemporaryFile(dir=path.parent, delete_on_close=False) as out:
        while chunk := stream.read(65536):
            if out.tell() + len(chunk) > LIMIT:
                raise ValueError("Release too large")
            h.update(chunk)
            out.write(chunk)
        if h.hexdigest() != digest:
            raise ValueError("GitHub release digest mismatch")
        out.flush()
        os.fsync(out.fileno())
        os.link(out.name, path)


def check(fetch=False):
    with urllib.request.urlopen(f"https://api.github.com/repos/{REPO}/releases", timeout=15) as response:
        asset = candidate(json.loads(response.read(4*1024*1024)))
    if not asset:
        return "No newer stable bundle for this architecture."
    tag, filename, digest = asset
    if not fetch:
        return f"{tag} available. Run retrobridge-update --download to verify and save."
    path = Path.home() / "Downloads" / filename
    path.parent.mkdir(exist_ok=True)
    with urllib.request.urlopen(f"https://github.com/{REPO}/releases/download/{tag}/{filename}", timeout=30) as stream:
        download(stream, path, digest)
    return f"Verified {path}. Extract and run ./install.sh to update."


if __name__ == "__main__":
    try:
        if sys.argv[1:] not in ([], ["--download"]):
            raise ValueError("Usage: retrobridge-update [--download]")
        print(check(bool(sys.argv[1:])))
    except (ValueError, KeyError, OSError) as exc:
        sys.exit(f"Release check failed: {exc}")
