#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Collects the licence texts of the Go modules in Panero's rclone.

MIT, BSD, Apache and others ask for their text to go with the program. rclone's release
has only the names of its modules (`rclone version --deps`), so this reads the licence
files of exactly these versions from Go's module proxy (only the file lists and the
licence files, not the modules) into one file, equal texts once.

  dev/scripts/rclone-licenses.py build/rclone/rclone-dependencies.txt > dev/rclone/COPYING-modules.txt

Run after a new version is pinned (dev/rclone/README.md); fetch-rclone.sh stops when a
module is missing in the file.
"""
import base64
import collections
import concurrent.futures
import io
import re
import sys
import urllib.request
import zipfile

PROXY = "https://proxy.golang.org"
NAMES = re.compile(r"^(LICEN[CS]E|COPYING|NOTICE|UNLICENSE|PATENTS)([-.].*)?$", re.I)


class Remote(io.RawIOBase):
    """A file on a server, read in ranges."""

    def __init__(self, url):
        self.url, self.at, self.parts = url, 0, {}
        with urllib.request.urlopen(urllib.request.Request(url, method="HEAD"), timeout=60) as r:
            self.size = int(r.headers["Content-Length"])

    def seekable(self):
        return True

    def readable(self):
        return True

    def tell(self):
        return self.at

    def seek(self, offset, whence=0):
        self.at = {0: 0, 1: self.at, 2: self.size}[whence] + offset
        return self.at

    def readinto(self, buffer):
        n = min(len(buffer), self.size - self.at)
        if n <= 0:
            return 0
        head = {"Range": f"bytes={self.at}-{self.at + n - 1}"}
        with urllib.request.urlopen(urllib.request.Request(self.url, headers=head), timeout=60) as r:
            data = r.read()
        buffer[: len(data)] = data
        self.at += len(data)
        return len(data)


def escaped(module):
    """The proxy writes capitals as "!" and the small letter."""
    return re.sub("[A-Z]", lambda m: "!" + m.group(0).lower(), module)


def texts(dependency):
    module, version = dependency
    url = f"{PROXY}/{escaped(module)}/@v/{escaped(version)}.zip"
    found = []
    with zipfile.ZipFile(io.BufferedReader(Remote(url), 65536)) as z:
        top = f"{module}@{version}/"
        for info in z.infolist():
            name = info.filename[len(top):]
            # its own, and those of code it carries along (third_party/…/LICENSE)
            if NAMES.match(name.rsplit("/", 1)[-1]) and not re.search(r"\.go$|/testdata/", name):
                found.append((name, z.read(info).decode("utf-8", "replace").replace("\r\n", "\n").strip()))
    return dependency, found


def main():
    dependencies, listed, go = [], False, ""
    for line in open(sys.argv[1], encoding="utf-8"):
        go = go or (re.match(r"- (go[0-9.]+)", line) or [""] * 2)[1]
        listed = line.startswith("Dependencies:") or (listed and line.startswith("- "))
        parts = line[2:].split(" => ")[-1].split()
        if listed and line.startswith("- ") and len(parts) >= 2:
            dependencies.append((parts[0], parts[1]))
    by_text = collections.OrderedDict()
    missing = []
    with concurrent.futures.ThreadPoolExecutor(12) as pool:
        for (module, version), found in pool.map(texts, sorted(dependencies)):
            if not found:
                missing.append(f"{module} {version}")
            for name, text in found:
                by_text.setdefault(text, []).append(f"{module} {version}" + ("" if "/" not in name else f" ({name})"))
    # the runtime and the standard library are in every Go program
    with urllib.request.urlopen(f"https://go.googlesource.com/go/+/refs/tags/{go}/LICENSE?format=TEXT", timeout=60) as r:
        by_text.setdefault(base64.b64decode(r.read()).decode().strip(), []).append(f"Go ({go})")
    print("The licences of the Go modules in Panero's rclone, collected from the modules by")
    print("dev/scripts/rclone-licenses.py. rclone's own licence is in the file COPYING. The source")
    print("code of a module: https://proxy.golang.org/<module>/@v/<version>.zip (capital letters as")
    print("\"!\" and the small letter).")
    for module in missing:
        print(f"\nNo licence file: {module}")
    for text, modules in by_text.items():
        print("\n" + "=" * 78)
        for module in sorted(set(modules)):
            print(module)
        print("=" * 78 + "\n\n" + text)
    print(f"{len(dependencies)} modules, {len(by_text)} texts, without a licence file: {missing}", file=sys.stderr)


main()
