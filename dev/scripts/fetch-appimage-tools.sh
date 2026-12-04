#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Downloads the AppImage tools pinned in dev/appimage/tools.sha256 (linuxdeploy,
# its Qt plugin, appimagetool and the static type-2 runtime) and checks their
# SHA-256. Fails on any mismatch.
#
# Usage: dev/scripts/fetch-appimage-tools.sh <output-dir>
set -euo pipefail
out=${1:?usage: fetch-appimage-tools.sh <output-dir>}
list="$(cd "$(dirname "${BASH_SOURCE[0]}")/../appimage" && pwd)/tools.sha256"
mkdir -p "$out"
grep -v '^#' "$list" | while read -r sum file url; do
    [ -n "$sum" ] || continue
    if [ ! -f "$out/$file" ] || ! echo "$sum  $out/$file" | sha256sum -c --quiet - 2>/dev/null; then
        rm -f "$out/$file" "$out/$file.part"
        curl -fsSL --retry 3 --proto '=https' --tlsv1.2 -o "$out/$file.part" "$url"
        mv "$out/$file.part" "$out/$file"
    fi
    echo "$sum  $out/$file" | sha256sum -c --quiet -
    chmod +x "$out/$file"
done
echo "AppImage tools verified -> $out"
