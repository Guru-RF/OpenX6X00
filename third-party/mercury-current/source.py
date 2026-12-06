#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Mercury Current's source (#432): upstream's pinned release (UPSTREAM.md), fetched once into the cache and kept
only with its SHA-256, unpacked with nothing outside its own directory (regular files and directories only, no
links, devices or set-id bits), its commit checked, and our patches (patches/, in order) applied. Prints the tree's
directory, which the GUI's CMake builds x6x00-mercury-current from (-DMERCURY_CURRENT_SOURCE=).

Offline once the tarball is in the cache, or given as MERCURY_CURRENT_TARBALL (checked the same way). The tree is
named after the tarball's and the patches' hashes, kept with a manifest of its files, and made again when a file in
it changed. OPENX6X00_CACHE: the cache instead of $HOME/.cache/openx6x00.

    python3 -I third-party/mercury-current/source.py
"""
import hashlib
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request

VERSION = "1.9.27"
COMMIT = "2433fa0d2141af4671b5b0d0391566667720c1c5"
URL = f"https://github.com/Rhizomatica/mercury/archive/refs/tags/v{VERSION}.tar.gz"
SHA256 = "0b7984255afb736e14321b828a7196221b7a6fe9e2d3c35117aecbd62614332d"
TOP = f"mercury-{VERSION}"                 # the tarball's one directory
STAMP = ".openx6x00-prepared"              # in the tree: the manifest's SHA-256, written last
HERE = os.path.dirname(os.path.abspath(__file__))
PATCHES = sorted(os.path.join(HERE, "patches", p) for p in os.listdir(os.path.join(HERE, "patches"))
                 if p.endswith(".patch"))


def fail(why):
    sys.exit(f"mercury-current: {why}")


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def tarball(cache):
    """The pinned tarball in the cache, fetched (or copied from MERCURY_CURRENT_TARBALL) when not there"""
    path = os.path.join(cache, f"mercury-v{VERSION}-{SHA256[:12]}.tar.gz")
    if os.path.isfile(path) and sha256(path) == SHA256:
        return path
    fd, tmp = tempfile.mkstemp(dir=cache, prefix=".fetch-")
    try:
        with os.fdopen(fd, "wb") as out:
            given = os.environ.get("MERCURY_CURRENT_TARBALL")
            if given:
                with open(given, "rb") as f:
                    shutil.copyfileobj(f, out)
            else:
                with urllib.request.urlopen(URL, timeout=120) as r:
                    shutil.copyfileobj(r, out)
        got = sha256(tmp)
        if got != SHA256:
            fail(f"{given or URL}: SHA-256 {got}, not the pinned {SHA256}")
        os.chmod(tmp, 0o644)
        os.replace(tmp, path)
        return path
    finally:
        if os.path.exists(tmp):
            os.remove(tmp)


def unpack(path, into):
    """The tarball's regular files and directories into `into`, under TOP; anything else, or a name that leads out
    of it, refused"""
    with tarfile.open(path, "r:gz") as tar:
        for m in tar:
            parts = m.name.split("/")
            if (m.name.startswith("/") or parts[0] != TOP or any(p in ("", ".", "..") for p in parts[1:])
                    or "\\" in m.name or "\0" in m.name):
                fail(f"refused a name in the tarball: {m.name!r}")
            dest = os.path.join(into, *parts)
            if m.isdir():
                os.makedirs(dest, mode=0o755, exist_ok=True)
            elif m.isreg():
                os.makedirs(os.path.dirname(dest), mode=0o755, exist_ok=True)
                with tar.extractfile(m) as src, open(dest, "xb") as out:
                    shutil.copyfileobj(src, out)
                os.chmod(dest, 0o755 if m.mode & 0o111 else 0o644)
            else:
                fail(f"refused a link or special file in the tarball: {m.name!r}")
    with open(os.path.join(into, TOP, ".git_archive_hash")) as f:
        if f.read().strip() != COMMIT:
            fail(f"the tarball is not commit {COMMIT}")


def manifest(tree):
    """SHA-256 of the tree's files and their hashes, but the stamp"""
    h = hashlib.sha256()
    for d, dirs, files in os.walk(tree):
        dirs.sort()
        for name in sorted(files):
            p = os.path.join(d, name)
            rel = os.path.relpath(p, tree)
            if rel != STAMP:
                h.update(f"{rel}\0{sha256(p)}\n".encode())
    return h.hexdigest()


def main():
    cache = os.path.join(os.environ.get("OPENX6X00_CACHE") or os.path.join(os.environ["HOME"], ".cache", "openx6x00"),
                         "mercury-current")
    os.makedirs(cache, exist_ok=True)
    ident = hashlib.sha256((SHA256 + "".join(sha256(p) for p in PATCHES)).encode()).hexdigest()[:16]
    tree = os.path.join(cache, f"{TOP}-{ident}")
    try:
        with open(os.path.join(tree, STAMP)) as f:
            if f.read().strip() == manifest(tree):
                print(tree)
                return 0
    except OSError:
        pass
    src = tarball(cache)
    work = tempfile.mkdtemp(dir=cache, prefix=".prepare-")
    try:
        unpack(src, work)
        top = os.path.join(work, TOP)
        for p in PATCHES:
            r = subprocess.run(["patch", "-p1", "-N", "--batch", "--fuzz=0", "--no-backup-if-mismatch", "-s",
                                "-d", top, "-i", p], capture_output=True, text=True)
            if r.returncode != 0:
                fail(f"{os.path.basename(p)} does not apply: {(r.stdout + r.stderr).strip()}")
        with open(os.path.join(top, STAMP), "w") as f:
            f.write(manifest(top) + "\n")
        if os.path.lexists(tree):
            shutil.rmtree(tree)                # a tree that changed since: made again
        os.replace(top, tree)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print(tree)
    return 0


if __name__ == "__main__":
    sys.exit(main())
