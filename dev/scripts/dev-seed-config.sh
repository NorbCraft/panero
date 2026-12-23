#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Reset the isolated dev home (build/dev-home) to a "returning user" state so
# first-run dialogs do not block automated screenshots/tests.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DEVHOME="${PANERO_DEV_HOME:-$ROOT/build/dev-home}"
# Headless runs may leave gvfs, xdg-document-portal or cloud drive mounts below the dev
# home. Each test is responsible for stopping the processes it started; a mount that is
# still there afterwards stops this script: rm would go through it (review 9-13).
source "$ROOT/dev/scripts/lib/mounts.sh"
unmount_below "$DEVHOME" || {
  echo "$DEVHOME is not reset: still mounted: $(mounts_below "$DEVHOME" | tr '\n' ' ')" >&2; exit 1; }
rm -rf --one-file-system "$DEVHOME"; mkdir -p "$DEVHOME/config"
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
