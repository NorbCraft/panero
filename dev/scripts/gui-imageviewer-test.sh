#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# M0: generate 500 images, exercise the shared canvas through Xvfb, and save
# a screenshot. Usage: dev/scripts/gui-imageviewer-test.sh [build-dir]
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
build=$(realpath "${1:-$root/build}")
harness="$build/bin/imageviewer-harness"
[ -x "$harness" ] || { echo "Build imageviewer-harness with BUILD_TESTING=ON first." >&2; exit 2; }

profile=$(mktemp -d /tmp/panero-viewer.XXXXXX)
# Xvfb may still write Mesa's shader cache while it exits; retry once.
trap 'rm -rf "$profile" 2>/dev/null || { sleep 1; rm -rf "$profile"; }' EXIT
mkdir -p "$profile"/{config,data,cache,images}
unset WAYLAND_DISPLAY SESSION_MANAGER
export HOME="$profile" XDG_CONFIG_HOME="$profile/config" XDG_DATA_HOME="$profile/data"
export XDG_CACHE_HOME="$profile/cache" XDG_RUNTIME_DIR="$profile"

if ! QT_QPA_PLATFORM=offscreen "$harness" --generate "$profile/images" >"$profile/fixtures.log" 2>&1; then
    tail -10 "$profile/fixtures.log" >&2
    exit 1
fi
export QT_QPA_PLATFORM=xcb
xvfb-run -a -s '-screen 0 1200x800x24' "$harness" --verify "$profile/images"
xvfb-run -a -s '-screen 0 1200x800x24' bash -euc '
    "$1" "$2" >"$3" 2>&1 &
    pid=$!
    trap '\''kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true'\'' EXIT
    window=$(timeout 15s xdotool search --sync --onlyvisible --pid "$pid" --name "Panero Image Viewer Harness" | head -1)
    [ -n "$window" ]
    sleep 0.5
    import -window "$window" "$4"
' bash "$harness" "$profile/images" "$profile/screenshot.log" "$build/imageviewer-harness.png"
echo "Screenshot: $build/imageviewer-harness.png"
