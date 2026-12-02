#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Build without sudo: downloads the development packages from
# dev/build-deps.txt that are not installed (or the packages named on the
# command line) and unpacks them into a local folder for CMake. Nothing is
# installed on the system. The matching runtime libraries must already be
# installed; header-only and static packages (libturbojpeg0-dev) always work.
#
#   dev/scripts/local-sdk.sh [--dir DIR] [package...]
#   default DIR: build/sdk
#
# Then configure with:  cmake ... -DCMAKE_PREFIX_PATH="$PWD/build/sdk/usr"
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DIR="$ROOT/build/sdk"
if [[ ${1:-} == --dir ]]; then
  DIR="$(readlink -m "$2")"
  shift 2
fi
PACKAGES=("$@")
if [[ ${#PACKAGES[@]} -eq 0 ]]; then
  while read -r package; do
    [[ $package == *-dev ]] || continue
    dpkg-query -W -f='${Status}' "$package" 2>/dev/null | grep -q "install ok installed" || PACKAGES+=("$package")
  done < <(grep -v '^#' "$ROOT/dev/build-deps.txt" | tr -s ' \t' '\n' | grep -v '^$')
fi
if [[ ${#PACKAGES[@]} -eq 0 ]]; then
  echo "All development packages from dev/build-deps.txt are installed."
  exit 0
fi
mkdir -p "$DIR"
DOWNLOADS="$(mktemp -d)"
trap 'rm -rf "$DOWNLOADS"' EXIT
(cd "$DOWNLOADS" && apt-get download "${PACKAGES[@]}" >/dev/null)
for deb in "$DOWNLOADS"/*.deb; do
  dpkg-deb -x "$deb" "$DIR"
  echo "unpacked $(basename "$deb")"
done
echo "Configure with: -DCMAKE_PREFIX_PATH=$DIR/usr"
