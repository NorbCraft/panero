#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test of Panero as the default file manager (D-048 F1 step 1), under Xvfb
# with a temporary HOME/XDG and a private D-Bus session (the real desktop's
# defaults and services are never touched):
#  - with the switch on, Panero holds org.freedesktop.FileManager1 and writes its
#    activation file (marked, with the system's file manager as the fallback);
#  - ShowItems opens the folder in a new tab with the file current; ShowFolders
#    reuses a tab that shows the folder;
#  - a second "panero <folder>" (what the desktop runs for a folder) hands the
#    folder to the running window and ends;
#  - with Panero closed, a ShowFolders call starts Panero through the activation file.
# The switch itself (Settings > Desktop Integration, mimeapps.list) is checked by
# dev/scripts/gui-settings-test.sh.
#
#   dev/scripts/gui-filemanager-test.sh   (after a staged build: DESTDIR=build/stage ninja -C build install)
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
export PANERO_DEV_HOME="$ROOT/build/dev-fm"
"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
DEVHOME="$PANERO_DEV_HOME"
SHOTS="$ROOT/build/fm-shots"
LOG="$ROOT/build/fm-test.log"
STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
OPS="$(mktemp -d /tmp/panero-fm-XXXXXX)"
rm -rf "$SHOTS"; mkdir -p "$SHOTS" "$OPS/L" "$OPS/R" "$OPS/docs" "$OPS/other"
printf 'report\n' > "$OPS/docs/report.txt"; printf 'a\n' > "$OPS/docs/a.txt"; printf 'b\n' > "$OPS/other/b.txt"
printf '\n[Panero Integration]\nDefault File Manager=true\n' >> "$DEVHOME/config/panerorc"
printf '[Default Applications]\ninode/directory=io.github.norbcraft.panero.desktop\n' > "$DEVHOME/config/mimeapps.list"
: > "$LOG"
CHECK_LOG="$LOG" # (check: lib/test-env.sh)
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }
logged() { grep -q -- "$1" "$RUNLOG"; }
waitlog() { local i; for i in $(seq 1 "${2:-30}"); do logged "$1" && return 0; sleep 0.5; done; return 1; }

LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$(mktemp -d /tmp/panero-fm-run-XXXXXX)" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 PANERO_UI_TRACE=1 \
       PANERO_NO_WHATS_NEW=1
chmod 700 "$XDG_RUNTIME_DIR"; unset WAYLAND_DISPLAY
RUNLOG="$DEVHOME/fm-run.log"; : > "$RUNLOG"
Xvfb -displayfd 3 -screen 0 1400x900x24 -nolisten tcp 3>"$DEVHOME/display" >/dev/null 2>&1 & XPID=$!
for i in $(seq 1 20); do [ -s "$DEVHOME/display" ] && break; sleep 0.3; done
export DISPLAY=":$(cat "$DEVHOME/display")"
ACTIVATION="$XDG_DATA_HOME/dbus-1/services/org.freedesktop.FileManager1.service"

# one private session bus for the whole test: its address is written for the calls below
dbus-run-session -- bash -c 'echo "$DBUS_SESSION_BUS_ADDRESS" > "$0/bus"; exec sleep 600' "$DEVHOME" >>"$RUNLOG" 2>&1 & BUSPID=$!
for i in $(seq 1 20); do [ -s "$DEVHOME/bus" ] && break; sleep 0.2; done
export DBUS_SESSION_BUS_ADDRESS="$(cat "$DEVHOME/bus")"
fm() { # method, uri...
  local method="$1"; shift
  local list; list=$(printf "'%s'," "$@"); list="[${list%,}]"
  timeout 40 gdbus call --session --timeout 35 --dest org.freedesktop.FileManager1 --object-path /org/freedesktop/FileManager1 \
    --method "org.freedesktop.FileManager1.$method" "$list" "" >/dev/null 2>>"$RUNLOG"
}
descendants() { local p; for p in $(pgrep -P "$1"); do descendants "$p"; echo "$p"; done; }

# ---- 1. the switch is on: Panero takes the name and writes its activation file
"$STAGE/usr/bin/panero" --left="$OPS/L" --right="$OPS/R" >>"$RUNLOG" 2>&1 & APID=$!
waitlog 'ui: filemanager1 owner' 40
check "Panero holds org.freedesktop.FileManager1" logged 'ui: filemanager1 owner'
check "activation file written, marked as Panero's" bash -c "head -1 '$ACTIVATION' | grep -q '^# Written by Panero'"
check "activation file starts this Panero" grep -q "$STAGE/usr/bin/panero" "$ACTIVATION"
grep -q '^Exec=' /usr/share/dbus-1/services/org.freedesktop.FileManager1.service 2>/dev/null &&
  check "activation file falls back to the system's file manager" \
    grep -qF "$(sed -n 's/^Exec=//p' /usr/share/dbus-1/services/org.freedesktop.FileManager1.service)" "$ACTIVATION"
sleep 2; shot 01-started

# ---- 2. "Show in folder": a new tab with the file current; the same folder again reuses it
fm ShowItems "file://$OPS/docs/report.txt"; RC=$?
waitlog "ui: filemanager1 folder=$OPS/docs tab=new current=report.txt" 10
check "ShowItems: the folder in a new tab" logged "ui: filemanager1 folder=$OPS/docs tab=new current=report.txt"
check "… and the call is answered" test "$RC" = 0
waitlog "ui: filemanager1 current=report.txt" 10
check "ShowItems: the file is current" logged "ui: filemanager1 current=report.txt"
sleep 1.5; shot 02-show-items
# review 4-12, 4-13: several files of a folder are marked, and the folder is opened once
LIST=""; for i in $(seq 1 60); do echo "$i" >"$OPS/docs/item $i.txt"; LIST+="${LIST:+', '}file://$OPS/docs/item%20$i.txt"; done
BEFORE=$(grep -c 'ui: filemanager1 folder=' "$RUNLOG")
fm ShowItems "$LIST"; RC=$?
waitlog "ui: filemanager1 marked 60" 10
check "ShowItems with 60 files: they are all marked" logged "ui: filemanager1 marked 60"
check "… and the call is answered" test "$RC" = 0
check "… and the folder is opened once" test "$(grep -c 'ui: filemanager1 folder=' "$RUNLOG")" = $((BEFORE + 1))
sleep 0.8; shot 02-show-many
fm ShowFolders "file://$OPS/docs"; RC=$?
waitlog "ui: filemanager1 folder=$OPS/docs tab=open" 10
check "ShowFolders: the open tab is reused" logged "ui: filemanager1 folder=$OPS/docs tab=open"
check "… and the call is answered" test "$RC" = 0

# ---- 3. a folder opened from another application: "panero <folder>" goes to the running window
START=$(date +%s)
timeout 20 "$STAGE/usr/bin/panero" "$OPS/other" >>"$RUNLOG" 2>&1; RC=$?
SECONDS_USED=$(( $(date +%s) - START ))
waitlog "ui: filemanager1 folder=$OPS/other tab=new" 10
check "a second start: the running window opens the folder in a tab" logged "ui: filemanager1 folder=$OPS/other tab=new"
check "… and the second one ends" test "$RC" = 0 -a "$SECONDS_USED" -lt 10
sleep 1.5; shot 03-second-start
check "only one Panero runs" test "$(pgrep -c -P $$ -x panero)" = 1

# ---- 4. Panero closed: the bus starts it for "Show in folder"
kill "$APID" 2>/dev/null; sleep 2; kill -9 "$APID" 2>/dev/null; wait "$APID" 2>/dev/null
: > "$DEVHOME/after-close.log"
fm ShowFolders "file://$OPS/docs"; RC=$?
sleep 3
# the Panero with this test's own runtime folder (the bus may start it outside its process tree)
ours() { local p; for p in $(pgrep -x panero); do tr '\0' '\n' < "/proc/$p/environ" 2>/dev/null | grep -qx "XDG_RUNTIME_DIR=$XDG_RUNTIME_DIR" && echo "$p"; done; }
ACTIVATED=$(ours | head -1)
check "ShowFolders starts Panero when it is closed, this build" test -n "$ACTIVATED" -a "$(readlink "/proc/$ACTIVATED/exe" 2>/dev/null)" = "$(readlink -f "$STAGE/usr/bin/panero")"
check "… the call is answered" test "$RC" = 0
check "… by the started Panero" bash -c "[ \$(grep -c 'ui: filemanager1 ShowFolders' '$RUNLOG') -ge 2 ]"
shot 04-activated
[ -n "$ACTIVATED" ] && { kill "$ACTIVATED" 2>/dev/null; sleep 2; kill -9 "$ACTIVATED" 2>/dev/null; }

# ---- 5. from an AppImage: a hidden launcher of its own (the AppImage's launcher is
# inside its mount) and the activation file start the AppImage file; a stand-in
# script plays the AppImage (the runtime sets APPIMAGE)
FAKE="$OPS/Panero test.AppImage"
printf '#!/bin/sh\nAPPIMAGE="$0" exec "%s" "$@"\n' "$STAGE/usr/bin/panero" > "$FAKE"; chmod +x "$FAKE"
LAUNCHER="$XDG_DATA_HOME/applications/io.github.norbcraft.panero-appimage.desktop"
"$FAKE" --left="$OPS/L" --right="$OPS/R" >>"$RUNLOG" 2>&1 & FPID=$!
for i in $(seq 1 40); do [ -f "$LAUNCHER" ] && grep -qF "$FAKE" "$ACTIVATION" 2>/dev/null && break; sleep 0.5; done
check "AppImage: its own launcher for folders, marked as Panero's" bash -c "head -1 '$LAUNCHER' | grep -q '^# Written by Panero'"
check "AppImage: the launcher starts the AppImage file (quoted)" grep -qF "Exec=\"$FAKE\" %U" "$LAUNCHER"
check "AppImage: the launcher is hidden and handles folders" bash -c "grep -q '^NoDisplay=true' '$LAUNCHER' && grep -q '^MimeType=inode/directory;' '$LAUNCHER'"
check "AppImage: the activation file starts the AppImage file" grep -qF "'$FAKE'" "$ACTIVATION"
kill "$FPID" 2>/dev/null; sleep 2; kill -9 "$FPID" 2>/dev/null; wait "$FPID" 2>/dev/null
fm ShowFolders "file://$OPS/docs"; RC=$?
sleep 3
ACTIVATED=$(ours | head -1)
check "AppImage: ShowFolders starts it when Panero is closed, and it knows that it is the AppImage" bash -c "tr '\0' '\n' < /proc/$ACTIVATED/environ 2>/dev/null | grep -qxF 'APPIMAGE=$FAKE'"
check "AppImage: … and the call is answered" test "$RC" = 0
shot 05-appimage-activated

# stop what this test started (by PID): the activated Panero, the bus, Xvfb
[ -n "$ACTIVATED" ] && { kill "$ACTIVATED" 2>/dev/null; sleep 2; kill -9 "$ACTIVATED" 2>/dev/null; }
kill $(descendants "$BUSPID") "$BUSPID" 2>/dev/null; sleep 0.5; kill -9 $(descendants "$BUSPID") "$BUSPID" 2>/dev/null
kill "$XPID" 2>/dev/null
rm -rf "$OPS" "$XDG_RUNTIME_DIR"
echo "RESULT: $PASS passed, $FAIL failed (log $LOG, run log $RUNLOG, screenshots $SHOTS)" | tee -a "$LOG"
[[ $FAIL == 0 ]]
