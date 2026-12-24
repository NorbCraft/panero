#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Panero Player (Phase 27, TOOLS-SPEC §3.1) in a private Xvfb session with a
# temporary HOME. The tool alone (`panero --tool player`): a video starts
# within the budget (500 ms) with OpenGL, and in memory; the folder is the
# list (Page Down, the status line); Space, the arrows, frame steps; the seek
# bar's previews; full screen and Esc; Save Frame through the Save popup (a
# JPEG at the video's size); Info; subtitles (the built-in track and the file
# next to the video); resume in a long file after closing (the place kept in
# a file only the owner can read); audio with its cover, the album as a list
# and the next track without a gap; "When a File Ends: Stop"; the volume
# kept; a damaged file. Sound goes nowhere (libmpv's null output); the media
# are dev/scripts/make-fixtures.sh's.
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
FIX="$ROOT/build/fixtures"
[ -f "$FIX/player/long.mp4" ] && [ -f "$FIX/player/keyframes-turned.mp4" ] && [ -f "$FIX/video/clip-h264.mp4" ] || "$ROOT/dev/scripts/make-fixtures.sh" >/dev/null
DATA="$(mktemp -d /tmp/panero-player-test.XXXXXX)"
export PANERO_DEV_HOME="$DATA/home"
DEVHOME="$PANERO_DEV_HOME"
# PANERO_TEST_PLAYER_RENDER=memory: everything is drawn in memory (as on a
# computer without a graphics card) and the pictures go to build/player-mem-shots,
# for the owner pages (Xvfb's OpenGL is drawn by the processor and leaves a grid
# on screenshots); the OpenGL checks are left out then.
RENDER="${PANERO_TEST_PLAYER_RENDER:-opengl}"
SHOTS="$ROOT/build/player-shots"; [ "$RENDER" = memory ] && SHOTS="$ROOT/build/player-mem-shots"
rm -rf "$SHOTS"; mkdir -p "$SHOTS"
PASS=0; FAIL=0
check() { # name, command...
  local name="$1"; shift
  if "$@"; then echo "PASS  $name"; PASS=$((PASS+1))
  else echo "FAIL  $name"; FAIL=$((FAIL+1)); import -window root "$SHOTS/fail-${name//[^A-Za-z0-9]/_}.png" 2>/dev/null; fi
}
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }

"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
M="$DATA/media"; mkdir -p "$M"
cp "$FIX"/video/* "$M/"
cp -r "$FIX"/player/subtitled.* "$FIX"/player/long.mp4 "$FIX"/player/album "$M/" # not Trim's keyframes*
head -c 40000 /dev/urandom > "$M/zz-damaged.mp4"
CONF="$DEVHOME/config/panerorc"

# No other program is ever started: Open In's programs are not clicked, and the openers are stubs.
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
       PANERO_PLAYER_AUDIO_OUTPUT=null MESA_SHADER_CACHE_DISABLE=true
unset WAYLAND_DISPLAY SESSION_MANAGER
# OpenGL is tested as asked for; where it is drawn by the processor the Player draws in memory
export PANERO_PLAYER_RENDER="$RENDER"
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
window() { # name pattern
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
at_ms() { lastline "player at" | grep -o 'at [0-9]*' | grep -o '[0-9]*'; }
tool() { # files: starts the tool alone (or hands the files to the running one)
  if [ -n "$APID" ] && kill -0 "$APID" 2>/dev/null; then
    "$STAGE/usr/bin/panero" --tool player "$@" >>"$RUNLOG" 2>&1
  else
    "$STAGE/usr/bin/panero" --tool player "$@" >>"$RUNLOG" 2>&1 & APID=$!
  fi
}
ended() { for _ in $(seq 1 40); do kill -0 "$APID" 2>/dev/null || { wait "$APID" 2>/dev/null; APID=; return 0; }; sleep 0.25; done; return 1; }
stop() {
  [ -n "$APID" ] || return 0
  kill "$APID" 2>/dev/null; sleep 1; kill -9 "$APID" 2>/dev/null; wait "$APID" 2>/dev/null
  APID=
}
test_on_exit 'stop; cp "$RUNLOG" "$ROOT/build/player-test.log" 2>/dev/null; kill "$BUSPID" "$XPID" 2>/dev/null; test_remove "$DATA"'

# --- a video: the budget, OpenGL, the folder as the list --------------------------
before=$(count "player started in")
tool "$M/clip-h264.mp4"
check "a video starts" wait_more "ui: player started in" "$before" 60
started=$(lastline "player started in" | grep -o 'in [0-9]*' | grep -o '[0-9]*')
echo "      started in ${started:-?} ms"
if [ "$RENDER" = opengl ]; then
  check "it starts within 500 ms" test "${started:-9999}" -lt 500
  check "drawn with OpenGL (as asked: Xvfb's OpenGL is drawn by the processor)" grep -q "ui: player surface opengl" "$RUNLOG"
fi
check "the window is named after the file" window '^clip-h264\.mp4$'
sleep 1
shot video
check "the folder is the list: 640 × 360 · 0:05 · 2 of 6" bash -c "grep -q 'ui: player facts 640 × 360 · 0:05 · 2 of 6' '$RUNLOG'"
focus

# --- keys ----------------------------------------------------------------------
before=$(count "player paused 1")
k space
check "Space pauses" wait_more "ui: player paused 1" "$before"
# (the clip is 5 s long: the frame steps first, then 5 s on to its end)
before=$(count "player at")
k period
check ". steps one frame on" wait_more "ui: player at" "$before"
first=$(at_ms)
before=$(count "player at")
k comma
check ", steps one frame back" wait_more "ui: player at" "$before"
back=$(at_ms)
check "the frame step is one frame (${first:-?} → ${back:-?} ms)" bash -c "d=\$(( ${first:-0} - ${back:-0} )); [ \$d -gt 0 ] && [ \$d -lt 80 ]"
before=$(count "player paused 0")
k space
check "Space plays again" wait_more "ui: player paused 0" "$before"
k space
before=$(count "player at")
k Right
check "→ goes 5 s on" wait_more "ui: player at" "$before"

# --- the seek bar's previews ----------------------------------------------------
bar=$(lastline "player seek bar" | grep -o 'bar [0-9-]*,[0-9-]* [0-9]*x[0-9]*' | cut -d' ' -f2-)
bx=$(echo "$bar" | cut -d, -f1); by=$(echo "$bar" | cut -d' ' -f1 | cut -d, -f2)
bw=$(echo "$bar" | cut -d' ' -f2 | cut -dx -f1); bh=$(echo "$bar" | cut -dx -f2)
before=$(count "player preview")
xdotool mousemove $((bx + bw * 3 / 4)) $((by + bh / 2)); sleep 0.3
xdotool mousemove $((bx + bw * 3 / 4 + 2)) $((by + bh / 2)); sleep 0.8
check "the seek bar shows a preview" wait_more "ui: player preview" "$before"
shot preview
xdotool mousemove 700 200; sleep 0.3

# --- full screen ----------------------------------------------------------------
focus
before=$(count "player full screen on")
k f
check "F is full screen" wait_more "ui: player full screen on" "$before"
shot full-screen
before=$(count "player full screen off")
k Escape
check "Esc leaves full screen" wait_more "ui: player full screen off" "$before"

# --- Save Frame ----------------------------------------------------------------
focus
centre=$(lastline "player header save-frame" | grep -o '=[0-9]*,[0-9]*' | tr -d '=')
before=$(count "player frame saved")
xdotool mousemove "${centre%,*}" "${centre#*,}" click 1; sleep 0.6
k Down
k Return
sleep 0.8
shot save-popup
k Return
check "Save Frame writes a photo" wait_more "ui: player frame saved" "$before"
saved=$(lastline "player frame saved" | sed 's/.*frame saved //')
check "the photo is a JPEG at the video's size" bash -c "identify -format '%m %wx%h' '$saved' 2>/dev/null | grep -q 'JPEG 640x360'"
check "it is named after the video and the time" bash -c "basename '$saved' | grep -Eq '^clip-h264 0\.0[0-9]\.jpg$'"

# --- Info -----------------------------------------------------------------------
focus
before=$(count "popup tone=information")
k i
check "I shows the file's facts" wait_more "ui: popup tone=information" "$before"
shot info
k Escape

# --- the next files: Page Down, subtitles ---------------------------------------
focus
before=$(count "player loaded clip-vp8.webm")
k Next
check "Page Down plays the next file" wait_more "ui: player loaded clip-vp8.webm" "$before"
before=$(count "player loaded subtitled.mkv")
k Next; k Next
check "two more: the subtitled video" wait_more "ui: player loaded subtitled.mkv" "$before"
sleep 0.8
check "its subtitles: the built-in track and the file next to it" bash -c "lastline() { grep \"ui: \$1\" '$RUNLOG' | tail -1; }; t=\$(lastline 'player tracks'); echo \"\$t\" | grep -q 'sub:1' && echo \"\$t\" | grep -q ':file'"
shot subtitles
before=$(count "player loaded zz-damaged.mp4")
k Next
check "a damaged file says it cannot be played" wait_more "ui: player cannot play zz-damaged.mp4" 0
shot damaged

# --- the strip: a list to play, no mark circles (owner, 0.8.0~dev.2) ---------------
item=$(lastline "player strip item 3 at" | grep -o 'at [0-9]*,[0-9]* size [0-9]*x[0-9]*')
check "the strip says where its items are" test -n "$item"
if [ -n "$item" ]; then
  read -r ix iy iw ih < <(echo "$item" | sed 's/at \([0-9]*\),\([0-9]*\) size \([0-9]*\)x\([0-9]*\)/\1 \2 \3 \4/')
  xdotool mousemove $((ix + iw - 14)) $((iy + 14)); sleep 0.6
  shot strip-hover
  before=$(count "player play ")
  xdotool click 1
  check "a click where Photos has its mark circle plays that item" wait_more "ui: player play " "$before"
fi

# --- resume -----------------------------------------------------------------------
tool "$M/long.mp4"
check "a long video starts" wait_more "ui: player loaded long.mp4" 0 60
focus
k space
before=$(count "player at")
k shift+Right; k shift+Right
wait_more "ui: player at" $((before + 1)) >/dev/null
kept=$(at_ms)
echo "      left at ${kept:-?} ms"
k ctrl+w
check "Ctrl+W closes the Player (and the tool-only Panero ends)" ended
STORE="$DEVHOME/data/panero/player-positions.json"
check "the place is kept" bash -c "grep -q 'long.mp4' '$STORE'"
check "only the owner can read it" bash -c "[ \"\$(stat -c %a '$STORE')\" = 600 ]"
before=$(count "player resumed at")
tool "$M/long.mp4"
check "opened again, it resumes" wait_more "ui: player resumed at" "$before" 60
resumed=$(lastline "player resumed at" | grep -o 'at [0-9]*' | grep -o '[0-9]*')
check "where it was left (${resumed:-?} ms)" bash -c "[ \$(( ${resumed:-0} - ${kept:-0} )) -lt 1500 ] && [ \$(( ${kept:-0} - ${resumed:-0} )) -lt 1500 ]"
sleep 0.5
shot resumed
focus
k ctrl+w
check "closed" ended

# --- audio: the cover, the album, no gap ---------------------------------------------
tool "$M/album/01 Morning.mp3"
check "audio shows its cover" wait_more "ui: player audio page 01 Morning.mp3 cover=1" 0 60
sleep 0.5
shot audio
check "the next track follows by itself" wait_more "ui: player moved on to 02 Noon.mp3" 0 40
check "with the folder's cover" wait_more "ui: player audio page 02 Noon.mp3 cover=1" 0 20
focus
k Up
k ctrl+w
ended
check "↑ raised the volume, and it is kept" grep -q '^Volume=105' "$CONF"

# --- When a File Ends: Stop -------------------------------------------------------------
kwriteconfig5 --file "$CONF" --group Player --key "At End" stop
before=$(count "player at the end of 03 Evening.mp3")
tool "$M/album/03 Evening.mp3"
check "Stop: the file ends and stays" wait_more "ui: player at the end of 03 Evening.mp3" "$before" 40
check "and nothing follows" bash -c "! grep -q 'moved on to' <(grep -A100 'play 03 Evening.mp3' '$RUNLOG')"
focus
k ctrl+w
check "closed again" ended

# --- drawn in memory (Quick View's and Photos' surface, and OpenGL drawn by the processor) ----
unset PANERO_PLAYER_RENDER
before=$(count "player surface memory")
started=$(count "player started in")
tool "$M/clip-vp8.webm"
check "drawn in memory" wait_more "ui: player surface memory" "$before" 60
check "it plays there too" wait_more "ui: player started in" "$started" 40
sleep 1
shot memory
check "Xvfb's llvmpipe is recognised" grep -q "ui: player opengl renderer llvmpipe.*drawing in memory" "$RUNLOG"

# --- a turned phone video drawn in memory: libmpv 0.37 aborted on it (found 2026-12-17);
# Panero turns the picture itself, and Save Frame's photo is upright too
mkdir -p "$DATA/turned" && cp "$FIX/player/keyframes-turned.mp4" "$DATA/turned/"
before=$(count "player picture turn 270")
started=$(count "player started in")
tool "$DATA/turned/keyframes-turned.mp4"
check "a turned phone video plays drawn in memory" wait_more "ui: player started in" "$started" 40
check "Panero turns its picture (270°)" wait_more "ui: player picture turn 270" "$before" 40
sleep 2
check "the Player keeps running" kill -0 "$APID"
shot turned-memory
focus
centre=$(lastline "player header save-frame" | grep -o '=[0-9]*,[0-9]*' | tr -d '=')
before=$(count "player frame saved")
xdotool mousemove "${centre%,*}" "${centre#*,}" click 1; sleep 0.6
k Down
k Return
sleep 0.8
k Return
check "Save Frame of the turned video" wait_more "ui: player frame saved" "$before"
saved=$(lastline "player frame saved" | sed 's/.*frame saved //')
check "its photo is upright (180x320)" bash -c "identify -format '%wx%h' '$saved' 2>/dev/null | grep -q '^180x320$'"
check "no program was opened" test ! -s "$OPENED"

echo "player: $PASS passed, $FAIL failed (screenshots in $SHOTS)"
[ "$FAIL" -eq 0 ]
