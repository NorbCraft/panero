#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Trim in Panero Player (MED-3, TOOLS-SPEC §3.2, D-057 M2) in a private Xvfb
# session with a temporary HOME: the header's Trim opens the mode (the bar,
# the timeline with frames); Save Clip… waits until the handles moved; the
# start handle snaps to the nearest key frame (before or after) and the bar
# says so; the end handle; Play Selection stops at the end handle; I and O at
# the play head; Save Clip… through the Save popup writes a copy without
# re-encoding (ffprobe: the codecs, the length, the date, a key frame first),
# checked and put in place, Activity, Panero's Undo puts it in the Trash;
# the turn of a phone video stays; a save stopped half way leaves nothing;
# `--position trim` opens a video straight in Trim; audio cannot be trimmed.
# Sound goes nowhere (libmpv's null output); the media are
# dev/scripts/make-fixtures.sh's (keyframes.mp4: a key frame every second).
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
FIX="$ROOT/build/fixtures"
[ -f "$FIX/player/keyframes.mp4" ] && [ -f "$FIX/player/keyframes-turned.mp4" ] || "$ROOT/dev/scripts/make-fixtures.sh" >/dev/null
DATA="$(mktemp -d /tmp/panero-trim-test.XXXXXX)"
export PANERO_DEV_HOME="$DATA/home"
DEVHOME="$PANERO_DEV_HOME"
# PANERO_TEST_PLAYER_RENDER=memory: drawn in memory, the pictures in
# build/trim-mem-shots (for the owner pages: see gui-player-test.sh)
RENDER="${PANERO_TEST_PLAYER_RENDER:-opengl}"
SHOTS="$ROOT/build/trim-shots"; [ "$RENDER" = memory ] && SHOTS="$ROOT/build/trim-mem-shots"
rm -rf "$SHOTS"; mkdir -p "$SHOTS"
PASS=0; FAIL=0
check() { # name, command...
  local name="$1"; shift
  if "$@"; then echo "PASS  $name"; PASS=$((PASS+1))
  else echo "FAIL  $name"; FAIL=$((FAIL+1)); import -window root "$SHOTS/fail-${name//[^A-Za-z0-9]/_}.png" 2>/dev/null; fi
}
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }

"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
M="$DATA/media"; mkdir -p "$M" "$DATA/turned" "$DATA/sound"
cp "$FIX/player/keyframes.mp4" "$FIX/video/clip-h264.mp4" "$M/"
cp "$FIX/player/keyframes-turned.mp4" "$DATA/turned/"
cp "$FIX/audio/tone.wav" "$DATA/sound/" 2>/dev/null

# No other program is ever started: the openers are stubs.
STUBS="$DATA/stubs"; OPENED="$DATA/opened.txt"; mkdir -p "$STUBS"; : > "$OPENED"
for opener in xdg-open gio kde-open kde-open5 kfmclient gnome-open; do
  printf '#!/bin/sh\necho "$*" >> "%s"\n' "$OPENED" > "$STUBS/$opener"; chmod +x "$STUBS/$opener"
done
mkdir -p "$DATA/tmp"; export TMPDIR="$DATA/tmp"
export PATH="$STUBS:$PATH"
unset XDG_CURRENT_DESKTOP DESKTOP_SESSION KDE_FULL_SESSION GNOME_DESKTOP_SESSION_ID

STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
RUNTIME="$DATA/run"; mkdir -p "$RUNTIME"; chmod 700 "$RUNTIME"
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$RUNTIME" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 \
       PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 \
       PANERO_PLAYER_AUDIO_OUTPUT=null MESA_SHADER_CACHE_DISABLE=true PANERO_PLAYER_RENDER="$RENDER"
unset WAYLAND_DISPLAY SESSION_MANAGER
Xvfb -displayfd 3 -screen 0 1400x960x24 -nolisten tcp 3>"$RUNTIME/display" >/dev/null 2>&1 & XPID=$!
for _ in $(seq 1 20); do [ -s "$RUNTIME/display" ] && break; sleep 0.2; done
[ -s "$RUNTIME/display" ] || { echo "FAIL  Xvfb could not start" >&2; kill "$XPID"; rm -rf "$DATA"; exit 1; }
export DISPLAY=":$(cat "$RUNTIME/display")"
RUNLOG="$DATA/run.log"; : > "$RUNLOG"
BUS="$RUNTIME/bus"
dbus-daemon --session --address="unix:path=$BUS" --nofork --nopidfile --syslog-only & BUSPID=$!
for _ in $(seq 1 20); do [ -S "$BUS" ] && break; sleep 0.1; done
export DBUS_SESSION_BUS_ADDRESS="unix:path=$BUS"
APID=
k() { xdotool key --clearmodifiers "$@"; sleep 0.4; }
lastline() { grep "ui: $1" "$RUNLOG" | tail -1; }
count() { grep -c "ui: $1" "$RUNLOG"; }
wait_more() { # pattern before-count [tries]
  for _ in $(seq 1 "${3:-40}"); do [ "$(grep -c "$1" "$RUNLOG")" -gt "$2" ] && return 0; sleep 0.25; done; return 1
}
window() {
  for _ in $(seq 1 40); do
    local w; w=$(xdotool search --onlyvisible --name "$1" 2>/dev/null | tail -1)
    [ -n "$w" ] && { echo "$w"; return 0; }
    sleep 0.25
  done; return 1
}
focus() { # the Player's window: its class, for its title is the file's name
  local w i
  for i in $(seq 1 40); do w=$(xdotool search --onlyvisible --class 'panero\.player' 2>/dev/null | head -1); [ -n "$w" ] && break; sleep 0.25; done
  [ -n "$w" ] && xdotool windowfocus --sync "$w" 2>/dev/null; sleep 0.3
}
tool() { # [--position P] files: starts the tool alone (or hands the files to the running one)
  if [ -n "$APID" ] && kill -0 "$APID" 2>/dev/null; then
    "$STAGE/usr/bin/panero" --tool player "$@" >>"$RUNLOG" 2>&1
  else
    "$STAGE/usr/bin/panero" --tool player "$@" >>"$RUNLOG" 2>&1 & APID=$!
  fi
}
stop() {
  [ -n "$APID" ] || return 0
  kill "$APID" 2>/dev/null; sleep 1; kill -9 "$APID" 2>/dev/null; wait "$APID" 2>/dev/null
  APID=
}
test_on_exit 'stop; cp "$RUNLOG" "$ROOT/build/trim-test.log" 2>/dev/null; kill "$BUSPID" "$XPID" 2>/dev/null; test_remove "$DATA"'

# the timeline in screen pixels: strip=x,y,w,h, the length of the video
STRIP=; DURATION=
read_strip() {
  STRIP=$(lastline "player trim strip=" | grep -o 'strip=[0-9,]*' | cut -d= -f2)
  DURATION=$(lastline "player trim on duration=" | grep -o 'duration=[0-9]*' | cut -d= -f2)
}
sx() { echo "$STRIP" | cut -d, -f1; }
sy() { local y h; y=$(echo "$STRIP" | cut -d, -f2); h=$(echo "$STRIP" | cut -d, -f4); echo $((y + h / 2)); }
x_of() { local x w; x=$(sx); w=$(echo "$STRIP" | cut -d, -f3); echo $((x + w * $1 / DURATION)); } # ms → x
handle() { grep -E "ui: player trim (strip=|handles )" "$RUNLOG" | tail -1 | grep -o "$1=[0-9]*,[0-9]*" | cut -d= -f2; }
drag() { # from x,y to x: in steps, as a hand does
  local fx="${1%,*}" fy="${1#*,}" tx="$2"
  xdotool mousemove "$fx" "$fy" mousedown 1; sleep 0.2
  xdotool mousemove $(((fx + tx) / 2)) "$fy"; sleep 0.15
  xdotool mousemove "$tx" "$fy"; sleep 0.2
  xdotool mouseup 1; sleep 0.6
}
keep() { lastline "player trim keep " | sed 's/.*trim keep //'; }
probe() { ffprobe -v error -of default=nw=1 "$@" 2>/dev/null; }

# --- Trim from the header -------------------------------------------------------
tool "$M/keyframes.mp4"
check "a video starts" wait_more "ui: player started in" 0 60
check "Trim can be used for a video" wait_more "ui: player trim available 1" 0
focus
k space
# the header says where Trim is 1.5 s after the window opens: wait for it (a fast start clicked before)
wait_more "ui: player header trim=" 0 >/dev/null
centre=$(lastline "player header trim" | grep -o '=[0-9]*,[0-9]*' | tr -d '=')
before=$(count "player trim on")
xdotool mousemove "${centre%,*}" "${centre#*,}" click 1; sleep 0.8
check "the header's Trim opens the mode" wait_more "ui: player trim on duration=" "$before"
check "the timeline shows the video's frames" wait_more "ui: player trim frames [0-9]" 0
sleep 0.8
read_strip
echo "      strip $STRIP, $DURATION ms"
check "it keeps the whole video at first" bash -c "grep -Eq 'ui: player trim keep Keep 0:00[.,]0 – 0:10[.,]0' '$RUNLOG'"
shot trim
before=$(count "player trim save asked")
focus; k ctrl+s
sleep 0.5
check "Save Clip… waits until the handles moved" test "$(count "player trim save asked")" -eq "$before"

# --- the start handle snaps to the nearest key frame ---------------------------
before=$(count "player trim start wanted")
drag "$(handle start)" "$(x_of 2300)"
check "the start handle is let go at 2.3 s" wait_more "ui: player trim start wanted=" "$before"
line=$(lastline "player trim start wanted")
echo "      $line"
check "it snaps back to the key frame at 2.0 s" bash -c "echo '$line' | grep -q 'key-frames=2000,3000 start=2000'"
check "the bar says the clip starts at the nearest key frame" bash -c "echo '$(keep)' | grep -Eq 'Keep 0:02[.,]0 – 0:10[.,]0 · 8[.,]0 s · starts at the nearest key frame'"
before=$(count "player trim start wanted")
drag "$(handle start)" "$(x_of 2800)"
wait_more "ui: player trim start wanted=" "$before" >/dev/null
check "let go at 2.8 s, it snaps on to the key frame at 3.0 s" bash -c "echo '$(lastline "player trim start wanted")' | grep -q 'start=3000'"
before=$(count "player trim range 3000-")
drag "$(handle end)" "$(x_of 6500)"
check "the end handle stays where it is let go" wait_more "ui: player trim range 3000-6[45][0-9][0-9]" "$before"
sleep 0.4
shot handles

# --- Play Selection ---------------------------------------------------------------
play=$(lastline "player trim bar play=" | grep -o 'play=[0-9]*,[0-9]*' | cut -d= -f2)
end=$(lastline "player trim range " | grep -o 'range [0-9]*-[0-9]*' | cut -d- -f2)
before=$(count "player trim selection played to")
xdotool mousemove "${play%,*}" "${play#*,}" click 1
check "Play Selection plays from the start handle" wait_more "ui: player trim play selection from 3000" 0
check "and stops at the end handle" wait_more "ui: player trim selection played to" "$before" 48
at=$(lastline "player trim selection played to" | grep -o 'to [0-9]*' | grep -o '[0-9]*')
check "at the end handle ($at ms, the handle at $end ms)" bash -c "[ ${at:-0} -ge $((end - 40)) ] && [ ${at:-0} -le $((end + 250)) ]"

# --- I and O at the play head ----------------------------------------------------
before=$(count "player trim start wanted")
xdotool mousemove "$(x_of 4150)" "$(sy)" click 1; sleep 0.6
focus; k i
wait_more "ui: player trim start wanted=" "$before" >/dev/null
check "I puts the start at the play head (4.15 s → the key frame at 4.0 s)" bash -c "echo '$(lastline "player trim start wanted")' | grep -q 'start=4000'"
before=$(count "player trim range 4000-")
xdotool mousemove "$(x_of 7500)" "$(sy)" click 1; sleep 0.6
focus; k o
check "O puts the end at the play head" wait_more "ui: player trim range 4000-7[45][0-9][0-9]" "$before"
end=$(lastline "player trim range " | grep -o 'range [0-9]*-[0-9]*' | cut -d- -f2)

# --- Save Clip… -------------------------------------------------------------------
before=$(count "player trim saved")
focus; k ctrl+s
sleep 0.8
shot save-popup
k Return
check "Save Clip… writes the clip" wait_more "ui: player trim saved" "$before" 60
clip=$(lastline "player trim saved" | sed 's/.*trim saved //')
echo "      $clip"
check "it is checked before it is put in place" grep -q "ui: player trim verified" "$RUNLOG"
check "it is named after the video and the times" bash -c "basename '$clip' | grep -Eq '^keyframes 0\.04\.0-0\.07\.[45]\.mp4$'"
check "the original is untouched" cmp -s "$M/keyframes.mp4" "$FIX/player/keyframes.mp4"
check "nothing hidden is left behind" bash -c "! ls -A '$M' | grep -q '^\.panero-clip'"
length=$(probe -show_entries format=duration "$clip" | cut -d= -f2)
expected=$(( end - 4000 ))
check "its length is what was kept (${length:-?} s, ${expected} ms)" python3 -c "import sys; sys.exit(0 if abs(float('${length:-0}') * 1000 - $expected) < 200 else 1)"
check "copied, not re-encoded: the same codecs" bash -c "[ \"\$(ffprobe -v error -show_entries stream=codec_name,profile -of csv=p=0 '$clip')\" = \"\$(ffprobe -v error -show_entries stream=codec_name,profile -of csv=p=0 '$M/keyframes.mp4')\" ]"
check "it starts with a key frame" bash -c "ffprobe -v error -select_streams v -show_entries packet=flags -of csv=p=0 '$clip' | head -1 | grep -q K"
check "the date it was filmed stays" bash -c "ffprobe -v error -show_entries format_tags=creation_time -of csv=p=0 '$clip' | grep -q '^2026-07-12T10:30'"
check "Trim closes after saving" wait_more "ui: player trim off" 0
shot saved

# --- Undo ---------------------------------------------------------------------------
focus; k ctrl+z
sleep 1.5
check "Panero's Undo puts the clip in the Trash" bash -c "[ ! -e '$clip' ] && ls '$DEVHOME/data/Trash/files/' 2>/dev/null | grep -q '^keyframes 0.04'"

# --- a save stopped half way -------------------------------------------------------
stop
export PANERO_TRIM_TEST_DELAY=40
tool --position trim "$M/keyframes.mp4"
check "--position trim opens the video in Trim" wait_more "ui: player trim on duration=" 1 60
sleep 1
read_strip
focus
before=$(count "player trim start wanted")
drag "$(handle start)" "$(x_of 1000)"
wait_more "ui: player trim start wanted=" "$before" >/dev/null
before=$(count "player trim stopped")
offs=$(count "player trim off")
focus; k ctrl+s
sleep 0.8
k Return
check "a save is under way" wait_more "ui: player trim progress 25" "$(count "player trim progress 25")" 40
focus; k Escape
check "Esc stops it" wait_more "ui: player trim stopped" "$before"
sleep 0.5
check "nothing is left of it" bash -c "! ls -A '$M' | grep -q -e '^\.panero-clip' -e '^keyframes 0.01'"
check "Trim stays open after a stop" test "$(count "player trim off")" -eq "$offs"
unset PANERO_TRIM_TEST_DELAY

# --- a turned phone video keeps its turn -------------------------------------------
stop
tool --position trim "$DATA/turned/keyframes-turned.mp4"
check "a turned video opens in Trim" wait_more "ui: player trim on duration=" 2 60
sleep 1
read_strip
focus
before=$(count "player trim range ")
drag "$(handle end)" "$(x_of 3000)"
wait_more "ui: player trim range " "$before" >/dev/null
before=$(count "player trim saved")
focus; k ctrl+s
sleep 0.8
k Return
check "the turned clip is saved" wait_more "ui: player trim saved" "$before" 60
turned=$(lastline "player trim saved" | sed 's/.*trim saved //')
check "it keeps the turn" bash -c "[ \"\$(ffprobe -v error -show_entries stream_side_data=rotation -of csv=p=0 '$turned' | head -1)\" = \"\$(ffprobe -v error -show_entries stream_side_data=rotation -of csv=p=0 '$FIX/player/keyframes-turned.mp4' | head -1)\" ]"
shot turned

# --- audio cannot be trimmed ---------------------------------------------------------
if [ -f "$DATA/sound/tone.wav" ]; then
  before=$(count "player trim on")
  tool --position trim "$DATA/sound/tone.wav"
  check "audio opens in the Player" wait_more "ui: player loaded tone.wav" 0 60
  sleep 1.5
  check "but not in Trim" test "$(count "player trim on")" -eq "$before"
  check "Trim is off for audio" bash -c "grep 'ui: player trim available' '$RUNLOG' | tail -1 | grep -q 'available 0'"
fi

echo "trim: $PASS passed, $FAIL failed (screenshots in $SHOTS)"
[ "$FAIL" -eq 0 ]
