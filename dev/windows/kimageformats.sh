#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# KDE's picture formats for Qt 5 on Windows: HEIC (iPhone), AVIF, JPEG XL, RAW, Photoshop …
# Built here from KDE's source: MSYS2's own file (kimageformats-qt5) is not built any more,
# and it asks for older libraw and OpenEXR libraries than MSYS2 has.
#
#   dev/windows/kimageformats.sh fetch            the source, checked, into .kf5-packages
#   dev/windows/kimageformats.sh build PREFIX [cmake options…]
#
# "build" installs into PREFIX/share/qt5/plugins/imageformats and stops when a format is missing.
set -euo pipefail
version=5.116.0
sum=7c119bcd5ef7963aac00b7d2736bfe87393f6e5d67d201c5fe399e3ab4188f9c # as download.kde.org names it
cache="${PANERO_KF5_CACHE:-$PWD/.kf5-packages}"; file="$cache/kimageformats-$version.tar.xz"

fetch() {
    mkdir -p "$cache"
    [ -f "$file" ] || { curl -fsSL --retry 3 -o "$file.part" "https://download.kde.org/Attic/frameworks/${version%.*}/$(basename "$file")"; mv "$file.part" "$file"; }
    echo "$sum  $file" | sha256sum -c --quiet -
}

case "${1:-}" in
fetch) fetch ;;
build)
    prefix=$2; shift 2
    fetch
    work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
    (cd "$work" && cmake -E tar xf "$file") # (not every system here has xz)
    cmake -S "$work/kimageformats-$version" -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
        -DKIMAGEFORMATS_HEIF=ON -DCMAKE_INSTALL_PREFIX="$prefix" -DKDE_INSTALL_QTPLUGINDIR=share/qt5/plugins \
        -DKDE_INSTALL_KSERVICESDIR=share/kservices5 "$@" > "$work/configure.log" 2>&1 || { tail -30 "$work/configure.log"; exit 1; }
    cmake --build "$work/build" > "$work/build.log" 2>&1 || { grep -A5 "error" "$work/build.log" | head -40; exit 1; }
    cmake --install "$work/build" > /dev/null
    mkdir -p "$prefix/share/licenses/kimageformats" && cp "$work/kimageformats-$version"/LICENSES/LGPL-*.txt "$prefix/share/licenses/kimageformats/"
    for f in heif avif jxl raw psd xcf qoi exr; do
        [ -f "$prefix/share/qt5/plugins/imageformats/kimg_$f.dll" ] || { echo "missing picture format: $f" >&2; cat "$work/configure.log" >&2; exit 1; }
    done
    echo "KDE's picture formats $version: $(ls "$prefix/share/qt5/plugins/imageformats" | grep -c kimg_)"
    ;;
*) echo "usage: $0 fetch | build PREFIX [cmake options…]" >&2; exit 2 ;;
esac
