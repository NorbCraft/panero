#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# GUI check of Multi-Rename (Ctrl+M, D-019) on disposable files in an isolated
# profile under Xvfb: select all, pattern "[P] [C]", Start, then Undo; then
# the date taken (PH-4, "[d:YYYY-MM-DD HH.mm.ss]"), Start, Undo; the
# results are checked on disk. Screenshots go to build/rename-shots.
#
#   dev/scripts/gui-rename-test.sh     (after a staged build: dev/scripts/run-dev.sh --no-build or ninja install)
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
export PANERO_DEV_HOME="$ROOT/build/dev-cloud"
"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
DEVHOME="$PANERO_DEV_HOME"
DATA="$ROOT/build/dev-cloud-data"
SHOTS="$ROOT/build/rename-shots"
LOG="$ROOT/build/cloud-test.log"
rm -rf "$DATA" "$SHOTS"; mkdir -p "$DATA/Documents/Reports" "$DATA/Photos" "$SHOTS"
for f in Documents/a.txt Documents/Reports/r1.txt Photos/p1.jpg Photos/p2.jpg notes.txt; do
  head -c 2000 /dev/urandom > "$DATA/$f"
done
mkdir -p "$DEVHOME/config/panero/cloud"; chmod 700 "$DEVHOME/config/panero/cloud"
printf '[TestDrive]\ntype = alias\nremote = %s\n' "$DATA" > "$DEVHOME/config/panero/cloud/rclone.conf"
chmod 600 "$DEVHOME/config/panero/cloud/rclone.conf"
: > "$LOG"
rm -rf "$DEVHOME/Holiday"; mkdir -p "$DEVHOME/Holiday"; for f in IMG_4021.jpg IMG_4022.jpg DSC_0007.jpg notes.txt; do echo x > "$DEVHOME/Holiday/$f"; done
# PH-4: the photos carry a date taken (Exif DateTimeOriginal); the text file only its own date
convert -size 40x24 xc:blue "$DEVHOME/Holiday/.base.jpg"
python3 -I - "$DEVHOME/Holiday" <<'PY'
import struct, sys
from pathlib import Path
folder = Path(sys.argv[1])
jpeg = (folder / ".base.jpg").read_bytes()
def dated(date):
    date = date.encode("ascii") + b"\0"
    tiff = b"II" + struct.pack("<HI", 42, 8)
    tiff += struct.pack("<HHHIII", 1, 0x8769, 4, 1, 26, 0)
    tiff += struct.pack("<H", 1) + struct.pack("<HHII", 0x9003, 2, len(date), 44) + struct.pack("<I", 0) + date
    exif = b"Exif\0\0" + tiff
    return jpeg[:2] + b"\xff\xe1" + struct.pack(">H", len(exif) + 2) + exif + jpeg[2:]
for name, date in (("IMG_4021.jpg", "2025:01:03 11:30:00"), ("IMG_4022.jpg", "2025:01:04 12:45:00"), ("DSC_0007.jpg", "2025:01:02 10:00:00")):
    (folder / name).write_bytes(dated(date))
PY
rm -f "$DEVHOME/Holiday/.base.jpg"; touch -d "2024-12-24 18:00:00" "$DEVHOME/Holiday/notes.txt"
mkdir -p "$DEVHOME/config"; printf '\n[Panero Appearance]\nShow Drive Buttons=true\n' >> "$DEVHOME/config/panerorc"
PASS=0; FAIL=0
check() { # name, command...
  local name="$1"; shift
  if "$@"; then echo "PASS  $name" | tee -a "$LOG"; PASS=$((PASS+1))
  else echo "FAIL  $name" | tee -a "$LOG"; FAIL=$((FAIL+1)); fi
}
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }

STAGE="$ROOT/build/stage"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$DEVHOME/runtime" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 PANERO_UI_TRACE=1
mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"; unset WAYLAND_DISPLAY
MNT="$XDG_RUNTIME_DIR/panero-cloud/TestDrive"
DISP=":$((80 + RANDOM % 9))"
Xvfb "$DISP" -screen 0 1400x900x24 -nolisten tcp >/dev/null 2>&1 & XPID=$!
sleep 1; export DISPLAY="$DISP"
# a private session bus with a test keyring below the isolated HOME
dbus-run-session -- bash -c '
  printf "%s" "panero-test-keyring" | gnome-keyring-daemon --unlock --components=secrets >/dev/null
  gnome-keyring-daemon --start --components=secrets >/dev/null
  exec "$0" --left="$1" --right="$2"' "$STAGE/usr/bin/panero" "$DEVHOME/Holiday" "$DEVHOME" >"$DEVHOME/cloud-run.log" 2>&1 & APID=$!
sleep 8
eval $("$ROOT/dev/scripts/xwin.sh")
shot 01-start



xdotool mousemove $((X+600)) $((Y+500)) click 1; sleep 0.5
xdotool key ctrl+a; sleep 0.5; xdotool key ctrl+m; sleep 2; "$ROOT/dev/scripts/xfocus-top.sh" "Multi-Rename"; sleep 0.5
xdotool type --delay 40 "[P] [C]"; sleep 1; shot 02-dialog
xdotool key Return; sleep 3; shot 03-renamed
check "renamed with [P] [C]" test "$(ls "$DEVHOME/Holiday" | tr '\n' ' ')" = "Holiday 1.jpg Holiday 2.jpg Holiday 3.jpg Holiday 4.txt "
xdotool key alt+u; sleep 3; shot 04-undo
check "undo restores the names" test "$(ls "$DEVHOME/Holiday" | tr '\n' ' ')" = "DSC_0007.jpg IMG_4021.jpg IMG_4022.jpg notes.txt "
# PH-4: [d:…] names the photos by the date taken (the text file by its own date)
xdotool key Escape; sleep 1
xdotool mousemove $((X+600)) $((Y+500)) click 1; sleep 0.5
xdotool key ctrl+a; sleep 0.5; xdotool key ctrl+m; sleep 2; "$ROOT/dev/scripts/xfocus-top.sh" "Multi-Rename"; sleep 0.5
xdotool type --delay 40 "[d:YYYY-MM-DD HH.mm.ss]"; sleep 2; shot 05-date-taken
check "the dates taken are read on a worker (3 photos of 4 files)" grep -q 'ui: multi-rename dates taken 3 of 4' "$DEVHOME/cloud-run.log"
xdotool key Return; sleep 3; shot 06-date-renamed
check "renamed by the date taken" test "$(ls "$DEVHOME/Holiday" | tr '\n' ' ')" = "2024-12-24 18.00.00.txt 2025-01-02 10.00.00.jpg 2025-01-03 11.30.00.jpg 2025-01-04 12.45.00.jpg "
xdotool key alt+u; sleep 3
check "undo restores those names too" test "$(ls "$DEVHOME/Holiday" | tr '\n' ' ')" = "DSC_0007.jpg IMG_4021.jpg IMG_4022.jpg notes.txt "
kill $APID 2>/dev/null; sleep 3; kill -9 $APID 2>/dev/null; kill $XPID 2>/dev/null
for p in $(pgrep -f "^/usr/bin/dbus-daemon .*$XDG_RUNTIME_DIR/"); do kill "$p" 2>/dev/null; done
# the session bus and the test keyring outlive the session (this test's home only)
source "$ROOT/dev/scripts/lib/stop-home.sh"; stop_home_helpers "$DEVHOME"
echo "passed $PASS, failed $FAIL (screenshots: $SHOTS)"
[[ $FAIL == 0 ]]
