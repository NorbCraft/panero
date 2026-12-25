#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Fetches MSYS2's UCRT64 libraries for dev/windows/cross-check.sh into a folder.

  cross-packages.py FOLDER        ->  FOLDER/packages, FOLDER/sysroot/ucrt64, FOLDER/runtime/ucrt64

The KDE Frameworks 5 files are the pinned ones (kf5-packages.sha256), the others come from
MSYS2's current package list with everything they need, each checked against the list's
SHA-256. "runtime" has what only a start needs (dev/windows/wine-check.sh): the compiler's
own libraries and what the pinned files load. For checks on Linux only: nothing is shipped.
"""
import concurrent.futures
import hashlib
import io
import os
import re
import subprocess
import sys
import tarfile
import urllib.parse
import urllib.request

MIRROR = "https://repo.msys2.org/mingw/ucrt64"
PRE = "mingw-w64-ucrt-x86_64-"
WANTED = """qt5-base qt5-svg qt5-tools qt5-winextras qt5-imageformats qt5-multimedia zlib bzip2 xz dbus
gettext-runtime exiv2 libjpeg-turbo libraw libheif mpv ffmpeg qpdf poppler-qt5""".split()
RUN = "libgcc libstdc++ libgomp libatomic libquadmath libwinpthread qt5-speech qt5-declarative editorconfig-core-c".split()
# not in the current list any more, only as old files (the tools that Windows has not yet)
OLD = ["ktexteditor-qt5-5.116.0-2-any.pkg.tar.zst", "kfilemetadata-qt5-5.116.0-1-any.pkg.tar.zst"]
NOT = re.compile(r"^(cc|cc-libs|gcc|gcc-libs|crt.*|headers.*|winpthreads.*|libwinpthread.*|binutils|python.*|perl|tcl|tk|cmake|ninja|clang.*|llvm.*)$")


def get(name):
    with urllib.request.urlopen(f"{MIRROR}/{urllib.parse.quote(name)}", timeout=120) as r:
        return r.read()


def main():
    out = os.path.abspath(sys.argv[1])
    cache, root = os.path.join(out, "packages"), os.path.join(out, "sysroot")
    os.makedirs(cache, exist_ok=True)
    os.makedirs(root, exist_ok=True)
    raw = subprocess.run(["zstd", "-dc"], input=get("ucrt64.db"), stdout=subprocess.PIPE, check=True).stdout
    info, provides = {}, {}
    with tarfile.open(fileobj=io.BytesIO(raw)) as tar:
        for member in tar:
            if not member.name.endswith("/desc"):
                continue
            part = dict(re.findall(r"%(\w+)%\n(.*?)(?:\n\n|\Z)", tar.extractfile(member).read().decode(), re.S))
            name = part["NAME"].replace(PRE, "")
            strip = lambda key: [re.split(r"[<>=]", d.replace(PRE, ""))[0] for d in part.get(key, "").split("\n") if d]
            info[name] = (part["FILENAME"], part["SHA256SUM"], strip("DEPENDS"))
            for other in strip("PROVIDES"):
                provides.setdefault(other, name)
    files = {}
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "kf5-packages.sha256"), encoding="utf-8") as pins:
        for line in pins:
            if line.strip() and not line.startswith("#"):
                digest, name = line.split()
                files[name] = digest
    pinned = {re.sub(r"-[^-]+-[^-]+-any.*$", "", f.replace(PRE, "")) for f in files}
    todo, seen = list(WANTED), set()
    while todo:
        name = todo.pop()
        name = name if name in info else provides.get(name, name)
        if name in seen or name in pinned or NOT.match(name):
            continue
        seen.add(name)
        if name not in info:
            print("not in the list:", name)
            continue
        files[info[name][0]] = info[name][1]
        todo += info[name][2]
    for name in OLD:
        files[PRE + name] = None
    run = [info[provides.get(name, name) if name not in info else name][:2] for name in RUN]
    files.update(run)
    run = {name for name, digest in run}

    def fetch(item):
        name, digest = item
        path = os.path.join(cache, name)
        if not os.path.exists(path):
            data = get(name)
            if digest and hashlib.sha256(data).hexdigest() != digest:
                raise SystemExit(f"wrong checksum: {name}")
            with open(path + ".part", "wb") as f:
                f.write(data)
            os.rename(path + ".part", path)
        return os.path.getsize(path)

    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        size = sum(pool.map(fetch, files.items()))
    print(f"{len(files)} packages, {size // 2**20} MiB")
    for name in files:
        to = os.path.join(out, "runtime") if name in run else root
        os.makedirs(to, exist_ok=True)
        subprocess.run(["tar", "--zstd", "-xf", os.path.join(cache, name), "-C", to, "--exclude=.*", "--exclude=ucrt64/share/doc",
                        "--exclude=ucrt64/share/man"], check=True)
    # mpv's pkg-config file names Python's, which is left out: an empty one is enough to compile
    for name in ("python-3.14", "python3"):
        file = os.path.join(root, "ucrt64/lib/pkgconfig", name + ".pc")
        if not os.path.exists(file):
            with open(file, "w") as f:
                f.write(f"Name: {name}\nDescription: not here\nVersion: 3.14\n")
    # KDE's headers are in "KIO" and "kio", one folder on Windows: here a link for the other name
    top = os.path.join(root, "ucrt64/include/KF5")
    names = {n.lower(): n for n in os.listdir(top)} | {"kio": "KIO"}
    for folder in [top] + [os.path.join(top, n) for n in os.listdir(top)]:
        for n in [n for n in os.listdir(folder) if os.path.isdir(os.path.join(folder, n))]:
            for other in {n.lower(), names.get(n.lower(), n)} - set(os.listdir(folder)):
                os.symlink(n, os.path.join(folder, other))


main()
