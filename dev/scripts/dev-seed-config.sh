#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Reset the isolated dev home (build/dev-home) to a "returning user" state so
# first-run dialogs do not block automated screenshots/tests.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DEVHOME="${PANERO_DEV_HOME:-$ROOT/build/dev-home}"
# Headless runs may leave gvfs / xdg-document-portal mounts below the dev home.
# Each test is responsible for stopping the processes it started.
for m in $(awk -v d="$DEVHOME/" 'index($2, d) == 1 {print $2}' /proc/mounts | sort -r); do
  fusermount -u "$m" 2>/dev/null || fusermount -uz "$m" 2>/dev/null || true
done
rm -rf "$DEVHOME"; mkdir -p "$DEVHOME/config"
# the version of this checkout: a returning user who has seen its What's New (D-024)
VERSION=$(sed -n 's/^set(VERSION "\(.*\)")/\1/p' "$ROOT/CMakeLists.txt")
cat > "$DEVHOME/config/panerorc" <<CFG
First Time=false
Config Version=1

[Panero]
Last Version Seen=$VERSION

[ViewerModule]
FirstRun=false
CFG
echo "seeded $DEVHOME"
