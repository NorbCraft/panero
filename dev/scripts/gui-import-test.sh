#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Import from a card (PH-2, TOOLS-SPEC §4.1) in a private Xvfb session with a
# temporary HOME. A folder stands for a card (PANERO_IMPORT_TEST_DEVICES):
# DCIM/100TEST with four photos and a video, one of them imported before (the
# same name and size in Pictures/2026-03), a hidden .thumbnails folder and a
# text file. The panel on the card shows the notice ("3 new photos and 1
# video"); Import… shows the Import view with the new ones ticked; Import
# copies them into Pictures/YYYY-MM by the date taken (the video by its file
# date), a name already there gets " (2)", the copies are byte for byte with
# the card's file dates, nothing is left staged, the record knows them; the
# question to delete from the card is answered Keep. One Undo moves the
# copies to the Trash and removes the month folders Panero made. Again, with
# "Delete from the device after importing": Delete removes exactly the copied
# files from the card.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DATA="$(mktemp -d /tmp/panero-import.XXXXXX)"
export PANERO_DEV_HOME="$DATA/home"
DEVHOME="$PANERO_DEV_HOME"
SHOTS="$ROOT/build/import-shots"
rm -rf "$SHOTS"; mkdir -p "$SHOTS"
PASS=0; FAIL=0
check() { # name, command...
  local name="$1"; shift
  if "$@"; then echo "PASS  $name"; PASS=$((PASS+1))
  else echo "FAIL  $name"; FAIL=$((FAIL+1)); import -window root "$SHOTS/fail-${name//[^A-Za-z0-9]/_}.png" 2>/dev/null; fi
}
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }

"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
kwriteconfig5 --file "$DEVHOME/config/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false
CARD="$DATA/media/CARD"
CAM="$CARD/DCIM/100TEST"
PICS="$DEVHOME/Pictures"
R="$DATA/R"
mkdir -p "$CAM/.thumbnails" "$PICS/2026-03" "$R"
python3 -I - "$CAM" "$PICS" <<'PY'
import os, sys
from PIL import Image
cam, pics = sys.argv[1], sys.argv[2]
def photo(path, taken, colour, size=(320, 240)):
    exif = Image.Exif()
    exif[0x0132] = taken                 # DateTime
    exif[0x8769] = {0x9003: taken}       # DateTimeOriginal
    Image.new('RGB', size, colour).save(path, quality=90, exif=exif)
photo(f'{cam}/IMG_0001.jpg', '2026:03:09 10:00:00', (200, 60, 60))
photo(f'{cam}/IMG_0002.jpg', '2025:12:24 18:30:00', (60, 200, 60))
photo(f'{cam}/IMG_0003.jpg', '2026:03:10 09:15:00', (60, 60, 200))
photo(f'{cam}/IMG_0004.jpg', '2026:03:11 12:00:00', (200, 200, 60))
with open(f'{cam}/VID_0005.mp4', 'wb') as video:
    video.write(os.urandom(300000))
photo(f'{cam}/.thumbnails/IMG_0001.jpg', '2026:03:09 10:00:00', (0, 0, 0), (32, 24))
with open(f'{cam}/notes.txt', 'w') as notes:
    notes.write('not a photo\n')
# in Pictures already: another IMG_0003 and the same IMG_0004
photo(f'{pics}/2026-03/IMG_0003.jpg', '2026:01:01 00:00:00', (9, 9, 9), (64, 48))
PY
touch -d '2026-03-09 10:00:00' "$CAM/IMG_0001.jpg"
touch -d '2026-01-05 08:00:00' "$CAM/IMG_0002.jpg"
touch -d '2026-03-10 09:15:00' "$CAM/IMG_0003.jpg"
touch -d '2026-03-11 12:00:00' "$CAM/IMG_0004.jpg"
touch -d '2026-02-14 16:00:00' "$CAM/VID_0005.mp4"
cp -p "$CAM/IMG_0004.jpg" "$PICS/2026-03/IMG_0004.jpg"
(cd "$CARD" && find . -type f | sort | xargs sha256sum) >"$DATA/card.sha256"

STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
RUNTIME="$DATA/run"; mkdir -p "$RUNTIME"; chmod 700 "$RUNTIME"
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$RUNTIME" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local \
       PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 \
       PANERO_IMPORT_TEST_DEVICES="$CARD" MESA_SHADER_CACHE_DISABLE=true
unset WAYLAND_DISPLAY SESSION_MANAGER
RECORD="$XDG_DATA_HOME/panero/imported-photos.txt"
TRASH="$XDG_DATA_HOME/Trash/files"
Xvfb -displayfd 3 -screen 0 1400x900x24 -nolisten tcp 3>"$RUNTIME/display" >/dev/null 2>&1 & XPID=$!
for _ in $(seq 1 20); do [ -s "$RUNTIME/display" ] && break; sleep 0.2; done
[ -s "$RUNTIME/display" ] || { echo "FAIL  Xvfb could not start" >&2; kill "$XPID"; rm -rf "$DATA"; exit 1; }
export DISPLAY=":$(cat "$RUNTIME/display")"
RUNLOG="$DATA/run.log"
PIDFILE="$RUNTIME/panero.pid"
APID=
k() { xdotool key --clearmodifiers "$@"; sleep 0.5; }
count() { grep -c "$1" "$RUNLOG"; }
wait_for() { # pattern [tries]
  for _ in $(seq 1 "${2:-60}"); do grep -q "$1" "$RUNLOG" && return 0; sleep 0.25; done; return 1
}
wait_more() { # pattern before-count
  for _ in $(seq 1 60); do [ "$(grep -c "$1" "$RUNLOG")" -gt "$2" ] && return 0; sleep 0.25; done; return 1
}
point() { grep "ui: $1" "$RUNLOG" | tail -1 | sed "s/.*$2=\([0-9]*\),\([0-9]*\).*/\1 \2/"; }
click_at() { xdotool mousemove "$1" "$2" click 1; sleep 0.5; }
same() { cmp -s "$1" "$2"; }
mtime() { stat -c %Y "$1"; }
stop() {
  [ -n "$APID" ] || return 0
  local p; p=$(cat "$PIDFILE" 2>/dev/null)
  [ -n "$p" ] && kill "$p" 2>/dev/null
  sleep 2
  [ -n "$p" ] && kill -9 "$p" 2>/dev/null
  kill "$APID" 2>/dev/null; sleep 0.5; kill -9 "$APID" 2>/dev/null; wait "$APID" 2>/dev/null
  APID=
}
trap 'stop; kill "$XPID" 2>/dev/null; rm -rf "$DATA"' EXIT

: > "$RUNLOG"
dbus-run-session -- bash -c '"$1/usr/bin/panero" --left="$2" --right="$3" & p=$!; echo $p > "$4"; wait $p' \
  bash "$STAGE" "$CARD/DCIM" "$R" "$PIDFILE" >>"$RUNLOG" 2>&1 & APID=$!
win=
for _ in $(seq 1 60); do win=$(xdotool search --onlyvisible --class panero 2>/dev/null | head -1); [ -n "$win" ] && break; sleep 0.25; done
check "Panero starts" test -n "$win"
sleep 1
xdotool windowactivate --sync "$win" 2>/dev/null; sleep 0.3

# --- the notice on the card ------------------------------------------------------
check "the panel on the card says what is new (3 photos, 1 video; one imported before)" \
  bash -c "for _ in \$(seq 1 60); do grep -q 'ui: import scan CARD dcim=1 items=5 imported=1' '$RUNLOG' && grep -q 'ui: import notice CARD photos=3 videos=1' '$RUNLOG' && exit 0; sleep 0.25; done; exit 1"
wait_for "ui: import notice button=" >/dev/null
shot "notice"

# --- Import… shows the Import view -----------------------------------------------
read -r x y <<<"$(point 'import notice button=' button)"
click_at "$x" "$y"
check "Import… shows the Import view with the five items" \
  bash -c "for _ in \$(seq 1 40); do grep -q 'ui: import view on CARD' '$RUNLOG' && grep -q 'ui: import view items=5' '$RUNLOG' && exit 0; sleep 0.25; done; exit 1"
wait_for "ui: import view geometry" >/dev/null
sleep 0.8; shot "view"

# --- Import the four new ones; Keep them on the card -------------------------------
read -r x y <<<"$(point 'import view geometry' delete)"
click_at "$x" "$y"
read -r x y <<<"$(point 'import view geometry' start)"
before=$(count "ui: import asks delete")
click_at "$x" "$y"
wait_more "ui: import asks delete from device items=4" "$before"
sleep 0.8; shot "ask-delete"
k Escape
wait_for "ui: import delete from device kept" >/dev/null
sleep 0.5; shot "after-keep"
check "Import copies the four new items and asks before deleting (Keep)" \
  bash -c "grep -q 'ui: import done copied=4 refused=0' '$RUNLOG' && grep -q 'ui: import delete from device kept' '$RUNLOG'"
check "each lands in the month of its date taken (the video: its file date), a clash gets (2)" \
  test -f "$PICS/2026-03/IMG_0001.jpg" -a -f "$PICS/2025-12/IMG_0002.jpg" -a -f "$PICS/2026-03/IMG_0003 (2).jpg" -a -f "$PICS/2026-02/VID_0005.mp4"
check "the copies are byte for byte, with the card's file dates; the old files are untouched" \
  bash -c "cmp -s '$CAM/IMG_0001.jpg' '$PICS/2026-03/IMG_0001.jpg' && cmp -s '$CAM/IMG_0002.jpg' '$PICS/2025-12/IMG_0002.jpg' \
    && cmp -s '$CAM/IMG_0003.jpg' '$PICS/2026-03/IMG_0003 (2).jpg' && cmp -s '$CAM/VID_0005.mp4' '$PICS/2026-02/VID_0005.mp4' \
    && [ \$(stat -c %Y '$PICS/2025-12/IMG_0002.jpg') = \$(stat -c %Y '$CAM/IMG_0002.jpg') ] \
    && [ \$(stat -c %Y '$PICS/2026-02/VID_0005.mp4') = \$(stat -c %Y '$CAM/VID_0005.mp4') ] \
    && [ \$(find '$PICS/2026-03' -name 'IMG_0004*' | wc -l) = 1 ] && ! cmp -s '$CAM/IMG_0003.jpg' '$PICS/2026-03/IMG_0003.jpg'"
check "nothing is left staged; the record knows the four; the card is as it was" \
  bash -c "[ -z \"\$(find '$PICS' -name '.panero-import-*')\" ] && [ \$(wc -l <'$RECORD') = 4 ] && (cd '$CARD' && find . -type f | sort | xargs sha256sum | cmp -s - '$DATA/card.sha256')"

# --- one Undo --------------------------------------------------------------------
before=$(count "ui: import undone")
# no window manager: the main window gets the keys back after the question
xdotool windowfocus --sync "$win" 2>/dev/null; sleep 0.3
k ctrl+z
wait_more "ui: import undone" "$before"
sleep 0.5; shot "after-undo"
check "one Undo moves the four copies to the Trash and removes the month folders Panero made" \
  bash -c "grep -q 'ui: import undone trashed=4 folders=2' '$RUNLOG' && [ ! -e '$PICS/2025-12' ] && [ ! -e '$PICS/2026-02' ] \
    && [ ! -e '$PICS/2026-03/IMG_0001.jpg' ] && [ -f '$PICS/2026-03/IMG_0003.jpg' ] && [ -f '$PICS/2026-03/IMG_0004.jpg' ] \
    && [ \$(ls '$TRASH' | wc -l) = 4 ] && [ ! -s '$RECORD' ]"

# --- again, deleting from the card -------------------------------------------------
k Escape
wait_for "ui: import view off" >/dev/null
shot "after-esc"
# away from the card and back: the notice looks again
before=$(count "ui: import notice CARD photos=3 videos=1")
k BackSpace; k BackSpace; sleep 0.5; k Return
wait_more "ui: import notice CARD photos=3 videos=1" "$before"
before=$(count "ui: import notice button=")
wait_more "ui: import notice button=" "$before"
read -r x y <<<"$(point 'import notice button=' button)"
before=$(count "ui: import view geometry")
click_at "$x" "$y"
wait_more "ui: import view geometry" "$before"
read -r x y <<<"$(point 'import view geometry' delete)"
click_at "$x" "$y"
read -r x y <<<"$(point 'import view geometry' start)"
before=$(count "ui: import asks delete from device items=4")
click_at "$x" "$y"
wait_more "ui: import asks delete from device items=4" "$before"
sleep 0.5
k alt+d
check "Delete from the Device removes exactly the copied files from the card" \
  bash -c "for _ in \$(seq 1 40); do grep -q 'ui: import deleted from device 4' '$RUNLOG' && break; sleep 0.25; done; \
    [ \"\$(cd '$CAM' && ls)\" = \"\$(printf 'IMG_0004.jpg\nnotes.txt')\" ] && [ -f '$PICS/2026-03/IMG_0001.jpg' ] && [ -f '$PICS/2025-12/IMG_0002.jpg' ]"
check "the view looks at the card again (one item, imported before)" wait_for "ui: import view items=1"
sleep 0.5; shot "after-delete"

# --- Show: the panel goes to the imported files --------------------------------------
before=$(count "ui: import result show=")
wait_more "ui: import result show=" "$((before - 1))"
read -r x y <<<"$(point 'import result show=' show)"
off=$(count "ui: import view off")
click_at "$x" "$y"
check "Show closes Import and opens the month folder in the panel" \
  bash -c "for _ in \$(seq 1 40); do [ \$(grep -c 'ui: import view off' '$RUNLOG') -gt $off ] && grep -q 'ui: panel left shows .*/Pictures/2026-0[23] ok=1' '$RUNLOG' && exit 0; sleep 0.25; done; exit 1"

stop
[ "$FAIL" -eq 0 ] || { grep -E "ui: (import|undo)" "$RUNLOG" | tail -25 >&2; cp "$RUNLOG" "$SHOTS/run.log"; }
echo "import: $PASS passed, $FAIL failed (screenshots: $SHOTS)"
[ "$FAIL" -eq 0 ]
