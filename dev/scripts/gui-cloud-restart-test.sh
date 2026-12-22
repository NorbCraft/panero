#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test (Xvfb, temporary HOME, a local folder as the "cloud" through an
# rclone alias): Panero starts with a panel on a folder of a cloud drive that is
# not connected (as after closing Panero with a cloud folder open). Panero must
# connect the drive and show the folder and its tree, without an error.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
export PANERO_DEV_HOME="$ROOT/build/dev-cloud-restart"
rm -rf "$PANERO_DEV_HOME"; "$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
DEVHOME="$PANERO_DEV_HOME"
DATA="$ROOT/build/dev-cloud-restart-data"
SHOTS="$ROOT/build/cloud-restart-shots"
rm -rf "$DATA" "$SHOTS"; mkdir -p "$DATA/Documents" "$DATA/TreeReady" "$DATA/.TreeHidden" "$SHOTS"
for f in Documents/report-2026.txt Documents/notes.txt; do head -c 1500 /dev/urandom > "$DATA/$f"; done
mkdir -p "$DEVHOME/config/panero/cloud"; chmod 700 "$DEVHOME/config/panero/cloud"
printf '[TestDrive]\ntype = alias\nremote = %s\n' "$DATA" > "$DEVHOME/config/panero/cloud/rclone.conf"
chmod 600 "$DEVHOME/config/panero/cloud/rclone.conf"
PASS=0; FAIL=0
check() { local name="$1"; shift
  if "$@"; then echo "PASS  $name"; PASS=$((PASS+1)); else echo "FAIL  $name"; FAIL=$((FAIL+1)); fi; }
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }

STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$DEVHOME/runtime" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 PANERO_UI_TRACE=1
if [[ -n ${PANERO_TEST_MIN_CLOUD_MOUNT_MS:-} ]]; then
    export PANERO_CLOUD_TRACE=1
fi
mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"; unset WAYLAND_DISPLAY
MNT="$XDG_RUNTIME_DIR/panero-cloud/TestDrive"
CFG="$XDG_CONFIG_HOME/panerorc"
kwriteconfig5 --file "$CFG" --group Startup --key 'Left Side Is Active' true
kwriteconfig5 --file "$CFG" --group Startup --group 'Left Tab Bar' --key ActiveTab 0
kwriteconfig5 --file "$CFG" --group Startup --group 'Left Tab Bar' --group Tabs --group Tab0 --key Url "file://$MNT/Documents"
kwriteconfig5 --file "$CFG" --group 'Panero Navigation' --key Visible true
kwriteconfig5 --file "$CFG" --group 'Look&Feel' --key 'Show Hidden' false
check "the drive is not connected before the start" bash -c "! mountpoint -q '$MNT'"
source "$ROOT/dev/scripts/lib/xvfb.sh"; start_xvfb 1400x900x24
# the left panel starts in the cloud folder, as restored from the last session
dbus-run-session -- bash -c '
  printf "%s" "panero-test-keyring" | gnome-keyring-daemon --unlock --components=secrets >/dev/null
  gnome-keyring-daemon --start --components=secrets >/dev/null
  exec "$0"' "$STAGE/usr/bin/panero" >"$DEVHOME/run.log" 2>&1 & APID=$!
for i in $(seq 1 60); do mountpoint -q "$MNT" && break; sleep 0.5; done
sleep 4
shot 01-after-start
check "Panero connected the drive by itself" mountpoint -q "$MNT"
if [[ -n ${PANERO_TEST_MIN_CLOUD_MOUNT_MS:-} ]]; then
    check "drive mounted after the old deadline" awk -v minimum="$PANERO_TEST_MIN_CLOUD_MOUNT_MS" \
        '/Panero cloud mount ready after/ && $6 >= minimum { ok=1 } END { exit !ok }' "$DEVHOME/run.log"
fi
check "no error pop-up" test -z "$(xdotool search --onlyvisible --name '^Error' 2>/dev/null)"
MAIN=$(xdotool search --onlyvisible --class panero 2>/dev/null | while read w; do n=$(xdotool getwindowname $w); case "$n" in *Panero*) echo $w;; esac; done | head -1)
# the window title names the active panel's folder: activate the left panel
eval $(xdotool getwindowgeometry --shell "$MAIN" | sed 's/^/M_/')
xdotool mousemove $((M_X+400)) $((M_Y+300)) click 1; sleep 1.5
check "the left panel shows the cloud folder (title: $(xdotool getwindowname "$MAIN" 2>/dev/null))" \
  bash -c "xdotool getwindowname '$MAIN' | grep -q '^Documents'"
# the folder tree's rows, from the sidebar's last trace (it moves when sections are added)
T=$(grep 'ui: \(cloud rows\|recent section\)' "$DEVHOME/run.log" | tail -1 | grep -o 'tree=[0-9]*,[0-9]*,[0-9]*' | cut -d= -f2)
T_X=${T%%,*}; T_H=${T##*,}; T_Y=${T#*,}; T_Y=${T_Y%,*}
check "the sidebar says where the folder tree is ($T)" test -n "$T"
[[ ${T_H:-0} -gt 0 ]] || T_H=24
tree_row() { echo $((${T_Y:-0} + T_H * $1 + T_H / 2)); } # 0 = the first row
xdotool mousemove $((${T_X:-0}+80)) "$(tree_row 1)" click 1; sleep 2
shot 02-folder-tree
check "the restored cloud tree opens a sibling folder" \
  bash -c "xdotool getwindowname '$MAIN' | grep -q '^TreeReady'"
xdotool key alt+period; sleep .7
tree_hidden_reachable() {
  for row in 0 1 2; do
    xdotool mousemove $((${T_X:-0}+100)) "$(tree_row $row)" click 1; sleep .6
    if xdotool getwindowname "$MAIN" | grep -q '^\.TreeHidden'; then
      return 0
    fi
  done
  return 1
}
check "hidden cloud folder appears immediately in the existing tree" tree_hidden_reachable
xdotool mousemove $((${T_X:-0}+150)) "$(tree_row 1)" click 1
xdotool key alt+period; sleep .7
check "hidden cloud folder disappears immediately from the tree" test "$(tree_hidden_reachable; echo $?)" = 1
# Panero started a second time opens the drive the first one connected; it does not take
# it away from it (files may still be on their way to the cloud)
FIRST=$(pgrep -P "$APID" -x panero | head -1)
RCLONE=$(pgrep -P "$FIRST" -f "rclone.*mount.*$MNT")
BUS=$(tr '\0' '\n' < "/proc/$FIRST/environ" | sed -n 's/^DBUS_SESSION_BUS_ADDRESS=//p')
DBUS_SESSION_BUS_ADDRESS="$BUS" "$STAGE/usr/bin/panero" --left="$MNT/Documents" >"$DEVHOME/second.log" 2>&1 & SECOND=$!
for _ in $(seq 1 40); do
  W2=$(xdotool search --onlyvisible --pid "$SECOND" --name '^Documents' 2>/dev/null | head -1); [ -n "$W2" ] && break; sleep 0.5
done
shot 03-second-panero
check "a second Panero shows the drive's folder" test -n "$W2"
check "the first one's connection stays (rclone $RCLONE)" bash -c "sleep 1; test -n '$RCLONE' && kill -0 '$RCLONE' && test -e '$MNT/Documents/notes.txt'"
check "the second one started no connection of its own" bash -c "! pgrep -P '$SECOND' -f 'rclone.*mount'"
kill "$SECOND"; sleep 2
check "the drive stays when the second one closes" bash -c "kill -0 '$RCLONE' && test -e '$MNT/Documents/notes.txt'"
for p in $(pgrep -P "$APID" -x panero); do kill "$p"; done; sleep 3
for p in $(pgrep -f "^[^ ]*rclone[^ ]* .*$MNT"); do kill $p; done
fusermount3 -u "$MNT" 2>/dev/null; kill $XPID 2>/dev/null
for p in $(pgrep -f "^/usr/bin/dbus-daemon .*$XDG_RUNTIME_DIR/"); do kill "$p" 2>/dev/null; done
# the session bus and the test keyring outlive the session (this test's home only)
source "$ROOT/dev/scripts/lib/stop-home.sh"; stop_home_helpers "$DEVHOME"
echo "passed $PASS, failed $FAIL (screenshots: $SHOTS)"
[[ $FAIL == 0 ]]
