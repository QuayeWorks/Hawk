#!/usr/bin/env python3
"""Verify an extracted QW Hawk release, with no network or hardware access."""
from hashlib import sha256
from pathlib import Path, PurePosixPath
import posixpath
import re
import sys
from urllib.parse import urlsplit, unquote

ROOT = Path(__file__).resolve().parents[1]
REQUIRED = {
    "README.md", ".gitignore", ".gitattributes", "tools/verify_repo.py",
    "tools/hawk.py", "docs/Board-reference.md", "docs/images/QW-Hawk-v1.0.png",
    "firmware/h7/Makefile", "firmware/source/Makefile", "hardware/Pad-map.csv",
    "firmware/QW-Hawk-GD32F103CBT6.bin", "integration/aero/hawk.ts",
}


def digest(path):
    h = sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(262144), b""):
            h.update(block)
    return h.hexdigest()


def check():
    manifest = ROOT / "SHA256SUMS"
    if not manifest.is_file() or manifest.is_symlink():
        print("Missing release manifest. Extract the whole QW-Hawk directory.")
        return 1
    names = {"SHA256SUMS"}
    dirs = set()
    errors = []
    for row in manifest.read_text(encoding="utf-8").splitlines():
        match = re.fullmatch(r"([0-9a-f]{64})  ([A-Za-z0-9_./+\-]+)", row)
        if not match:
            errors.append("Malformed manifest line: " + row[:90])
            continue
        sha, rel = match.groups()
        path = PurePosixPath(rel)
        if path.is_absolute() or ".." in path.parts or rel != str(path) or rel in names:
            errors.append("Invalid or duplicate path: " + rel)
            continue
        p = ROOT
        for part in path.parts:
            if p.is_symlink() or not p.is_dir() or part not in {f.name for f in p.iterdir()}:
                errors.append("Missing or wrong letter case: " + rel)
                break
            p = p / part
        else:
            if p.is_symlink() or not p.is_file() or digest(p) != sha:
                errors.append("Modified file: " + rel)
                continue
            names.add(rel)
            dirs.update(str(parent) for parent in path.parents)
    for rel in sorted(REQUIRED - names):
        errors.append("Required release file absent or changed: " + rel)
    links = 0
    for name in sorted(names):
        if not name.endswith(".md"):
            continue
        s = (ROOT / name).read_text(encoding="utf-8")
        for url in re.findall(r"\]\(([^)\n]+)\)", s):
            link = urlsplit(url)
            if link.scheme or link.netloc or not link.path:
                continue
            local = posixpath.normpath(posixpath.join(posixpath.dirname(name), unquote(link.path)))
            links += 1
            if local not in names and local not in dirs:
                errors.append(f"{name} has a broken relative link to {url}")
    if errors:
        for err in errors:
            print("FAIL", err)
        print("Compare against a freshly extracted copy before using this release.")
        return 1
    print(f"PASS  {len(names)-1} file hashes and {links} relative Markdown links")
    print("Extra files, external URLs and hardware are outside this check.")
    return 0


if __name__ == "__main__":
    sys.exit(check())
