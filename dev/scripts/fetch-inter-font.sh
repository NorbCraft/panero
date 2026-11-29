#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Downloads the Inter typeface release pinned in dev/fonts/inter.sha256, checks
# its SHA-256 and extracts the static TrueType fonts Panero uses as its
# application font while "Panero style" is on (D-024).
#
# Usage: dev/scripts/fetch-inter-font.sh <output-dir>
# Result: <output-dir>/fonts/Inter-{Regular,Italic,SemiBold,Bold}.ttf (installed
#         with CMake -DPANERO_FONTS_DIR=<output-dir>/fonts to share/panero/fonts)
#         and <output-dir>/LICENSE.txt, <output-dir>/SOURCE (OFL-1.1, where from).
# Downloads are cached in <output-dir>/download/. Fails on any mismatch.
set -euo pipefail
out=${1:?usage: fetch-inter-font.sh <output-dir>}
here=$(cd "$(dirname "${BASH_SOURCE[0]}")/../fonts" && pwd)
version=$(awk '$1 == "version" {print $2}' "$here/inter.sha256")
sum=$(awk '$1 == "sha256" {print $2}' "$here/inter.sha256")
[ -n "$version" ] && [ -n "$sum" ] || { echo "no pinned version/checksum" >&2; exit 1; }
archive="Inter-$version.zip"
mkdir -p "$out/download"
if [ ! -f "$out/download/$archive" ] || ! echo "$sum  $out/download/$archive" | sha256sum -c --quiet - 2>/dev/null; then
    rm -f "$out/download/$archive" "$out/download/$archive.part"
    curl -fsSL --retry 3 --proto '=https' --tlsv1.2 -o "$out/download/$archive.part" \
        "https://github.com/rsms/inter/releases/download/v$version/$archive"
    mv "$out/download/$archive.part" "$out/download/$archive"
fi
echo "$sum  $out/download/$archive" | sha256sum -c --quiet -
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# the upright and italic text faces and the two heavier weights the interface uses
# (headings, the active tab); Qt derives the others
faces="Regular Italic SemiBold Bold"
members=()
for face in $faces; do
    members+=("extras/ttf/Inter-$face.ttf")
done
unzip -q -o "$out/download/$archive" "${members[@]}" LICENSE.txt -d "$tmp"
rm -rf "$out/fonts"
mkdir -p "$out/fonts"
for face in $faces; do
    f="$tmp/extras/ttf/Inter-$face.ttf"
    # a TrueType file starts with the sfnt version 0x00010000
    [ "$(head -c 4 "$f" | od -An -tx1 | tr -d ' \n')" = 00010000 ] || { echo "not a TrueType font: $f" >&2; exit 1; }
    install -m 0644 "$f" "$out/fonts/Inter-$face.ttf"
done
install -m 0644 "$tmp/LICENSE.txt" "$out/LICENSE.txt"
grep -q 'SIL OPEN FONT LICENSE' "$out/LICENSE.txt" || { echo "unexpected license text" >&2; exit 1; }
printf 'Inter typeface by Rasmus Andersson and the Inter Project Authors, SIL Open Font License 1.1\nhttps://github.com/rsms/inter\nrelease v%s (%s, SHA-256 %s)\nFiles: extras/ttf/Inter-{%s}.ttf, unchanged.\n' \
    "$version" "$archive" "$sum" "$(echo $faces | tr ' ' ',')" > "$out/SOURCE"
echo "Inter $version verified -> $out/fonts"
