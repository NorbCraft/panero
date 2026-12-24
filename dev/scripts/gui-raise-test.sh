#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Panero as the default file manager comes to the front under GNOME's focus
# rules (dev.4 owner test: a running Panero only showed "Panero is ready").
# GNOME Shell runs as the window manager of an Xvfb display (X11 mode: the same
# rules as for Panero under XWayland), with a temporary HOME/XDG, in-memory
# settings and a private D-Bus session; the real desktop is never touched.
#  - another window is clicked (so it has the latest user input), then
#    "Show in folder" (FileManager1.ShowFolders without a startup id) must make
#    Panero the active window;
#  - the same for a folder opened from another application ("panero <folder>").
# Needs gnome-shell (skips when it is not installed).
#
#   dev/scripts/gui-raise-test.sh   (after a staged build: DESTDIR=build/stage ninja -C build install)
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
command -v gnome-shell >/dev/null || { echo "SKIP: gnome-shell is not installed"; exit 0; }
export PANERO_DEV_HOME="$ROOT/build/dev-raise"
"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
DEVHOME="$PANERO_DEV_HOME"
SHOTS="$ROOT/build/raise-shots"
LOG="$ROOT/build/raise-test.log"
STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
OPS="$(mktemp -d /tmp/panero-raise-XXXXXX)"
rm -rf "$SHOTS"; mkdir -p "$SHOTS" "$OPS/L" "$OPS/R" "$OPS/docs" "$OPS/other"
printf 'report\n' > "$OPS/docs/report.txt"
printf '\n[Panero Integration]\nDefault File Manager=true\n' >> "$DEVHOME/config/panerorc"
printf '[Default Applications]\ninode/directory=io.github.norbcraft.panero.desktop\n' > "$DEVHOME/config/mimeapps.list"
: > "$LOG"
PASS=0; FAIL=0
check() { local name="$1"; shift
  if "$@"; then echo "PASS  $name" | tee -a "$LOG"; PASS=$((PASS+1)); else echo "FAIL  $name" | tee -a "$LOG"; FAIL=$((FAIL+1)); fi; }
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }
logged() { grep -q -- "$1" "$RUNLOG"; }
waitlog() { local i; for i in $(seq 1 "${2:-30}"); do logged "$1" && return 0; sleep 0.5; done; return 1; }

LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$(mktemp -d /tmp/panero-raise-run-XXXXXX)" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 PANERO_UI_TRACE=1 \
       PANERO_NO_WHATS_NEW=1 GSETTINGS_BACKEND=memory XDG_SESSION_TYPE=x11 XDG_CURRENT_DESKTOP=GNOME
chmod 700 "$XDG_RUNTIME_DIR"; unset WAYLAND_DISPLAY DESKTOP_STARTUP_ID XDG_ACTIVATION_TOKEN
RUNLOG="$DEVHOME/raise-run.log"; : > "$RUNLOG"
Xvfb -displayfd 3 -screen 0 1400x900x24 -nolisten tcp 3>"$DEVHOME/display" >/dev/null 2>&1 & XPID=$!
for i in $(seq 1 20); do [ -s "$DEVHOME/display" ] && break; sleep 0.3; done
export DISPLAY=":$(cat "$DEVHOME/display")"

dbus-run-session -- bash -c 'echo "$DBUS_SESSION_BUS_ADDRESS" > "$0/bus"; exec sleep 600' "$DEVHOME" >>"$RUNLOG" 2>&1 & BUSPID=$!
for i in $(seq 1 20); do [ -s "$DEVHOME/bus" ] && break; sleep 0.2; done
export DBUS_SESSION_BUS_ADDRESS="$(cat "$DEVHOME/bus")"
descendants() { local p; for p in $(pgrep -P "$1"); do descendants "$p"; echo "$p"; done; }

# GNOME Shell as this display's window manager (no extensions of the machine); it does not
# start without a system bus: an empty one of the test's own
test_system_bus "$XDG_RUNTIME_DIR"
gnome-shell --x11 --replace --mode=user >"$DEVHOME/shell.log" 2>&1 & SHELLPID=$!
for i in $(seq 1 60); do xprop -root _NET_SUPPORTING_WM_CHECK 2>/dev/null | grep -q 'window id' && break; sleep 0.5; done
sleep 4; xdotool key Escape; sleep 1   # leave the overview GNOME opens at the start
check "GNOME Shell manages the display" bash -c "xprop -root _NET_SUPPORTING_WM_CHECK | grep -q 'window id'"

active_name() { xdotool getactivewindow getwindowname 2>/dev/null; }
focus_other() { # a click into another application's window: it has the latest user input
  xdotool search --name '^xmessage$' windowactivate 2>/dev/null; sleep 0.5
  xdotool mousemove 300 300 click 1; sleep 1.5
  [ "$(active_name)" = xmessage ]
}
panero_active() { local i; for i in $(seq 1 10); do active_name | grep -q 'Panero$' && return 0; sleep 0.3; done; return 1; }
fm() {
  timeout 40 gdbus call --session --timeout 35 --dest org.freedesktop.FileManager1 --object-path /org/freedesktop/FileManager1 \
    --method "org.freedesktop.FileManager1.$1" "['$2']" "" >/dev/null 2>>"$RUNLOG"
}

"$STAGE/usr/bin/panero" --left="$OPS/L" --right="$OPS/R" >>"$RUNLOG" 2>&1 & APID=$!
waitlog 'ui: filemanager1 owner' 40
sleep 3
# the other application: a window over the left part of the screen
xmessage -geometry 700x500+50+50 "another application" >/dev/null 2>&1 & OTHERPID=$!
sleep 2

check "another window is active after a click into it" focus_other
shot 01-other-active
check "ShowFolders answered" fm ShowFolders "file://$OPS/docs"
check "ShowFolders: Panero comes to the front" panero_active
xprop -id "$(xdotool getactivewindow)" _NET_WM_STATE >>"$RUNLOG" 2>&1
shot 02-after-show-folders

check "another window is active again" focus_other
timeout 20 "$STAGE/usr/bin/panero" "$OPS/other" >>"$RUNLOG" 2>&1
check "a folder opened from another application: Panero comes to the front" panero_active
shot 03-after-second-start

# stop what this test started (by PID)
kill "$OTHERPID" "$APID" 2>/dev/null; sleep 2; kill -9 "$APID" 2>/dev/null
kill "$SHELLPID" 2>/dev/null; sleep 1; kill -9 "$SHELLPID" 2>/dev/null
kill $(descendants "$BUSPID") "$BUSPID" 2>/dev/null; sleep 0.5; kill -9 $(descendants "$BUSPID") "$BUSPID" 2>/dev/null
kill "$XPID" 2>/dev/null
rm -rf "$OPS" "$XDG_RUNTIME_DIR"
echo "RESULT: $PASS passed, $FAIL failed (log $LOG, run log $RUNLOG, shell log $DEVHOME/shell.log, screenshots $SHOTS)" | tee -a "$LOG"
[[ $FAIL == 0 ]]
