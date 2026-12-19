#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: videos in Panero Photos (PH-1, TOOLS-SPEC §3.3, Phase 27).
# - the folder's videos are in Photos' list, with a frame and the length in the strip;
# - a video is shown paused at its first frame; Space plays it; Print and Edit are
#   off for it, Mark and Trash are on;
# - "Open in Player" pauses it and continues in Panero Player at the same time;
# - a photo after it is shown as before; a damaged video shows a message;
# - the wheel over the video goes on to the next item, as over a photo.
# Needs Panero Player in the stage (libmpv) and ffmpeg for the test video. No sound
# is made (PANERO_PLAYER_AUDIO_OUTPUT=null).
#
#   dev/scripts/gui-photos-video-test.sh
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup photos-video

if ! ls "$PANERO_PLUGIN_DIR"/tools/panero_player.* >/dev/null 2>&1 || ! command -v ffmpeg >/dev/null; then
  echo "SKIP  Panero Player is not staged, or ffmpeg is missing"; tw_finish; exit 0
fi
export PANERO_UI_TRACE=1 PANERO_PLAYER_AUDIO_OUTPUT=null
P="$TW_HOME/Holiday"; mkdir -p "$P"
convert -size 800x500 gradient:'#0f766e'-'#fde68a' "$P/a-photo.jpg"
ffmpeg -nostdin -loglevel error -y -f lavfi -i testsrc2=size=640x360:rate=25:duration=20 \
  -f lavfi -i sine=frequency=440:duration=20 -c:v libx264 -preset ultrafast -pix_fmt yuv420p -c:a aac -shortest "$P/b-clip.mp4"
convert -size 600x600 gradient:'#7c3aed'-'#f472b6' "$P/c-photo.png"
head -c 200000 /dev/urandom > "$P/d-broken.mp4"
echo "not shown" > "$P/e-notes.txt"

grep_log() { grep -q "$1" "$TW_LOG"; }
wait_log() { # pattern [seconds]
  local i; for ((i = 0; i < ${2:-10} * 4; i++)); do grep_log "$1" && return 0; sleep 0.25; done; return 1
}
focus() { xdotool windowfocus --sync "$1" 2>/dev/null; sleep 0.3; }
key() { xdotool key --clearmodifiers "$@"; sleep 0.5; }

# ---- 1. Photos alone, on the first photo: the video is in the strip with its length
tw_start --tool photos "$P/a-photo.jpg"
w=$(tw_wait_window 'a-photo.jpg' 15)
tw_check "Photos opened on the photo" test -n "$w"
tw_check "the strip shows the video's frame and length" wait_log 'ui: photos strip video b-clip.mp4 length=20000' 10
sleep 1; tw_shot 01-strip "$w"

# ---- 2. the video: paused at its first frame, Print and Edit off, Mark and Trash on
focus "$w"; key Right
tw_check "Right shows the video" wait_log 'ui: image viewer video b-clip.mp4' 10
tw_check "Print and Edit are off for it, Mark and Trash on" grep_log 'ui: image viewer video b-clip.mp4 print=0 edit=0 mark=1 trash=1'
sleep 2; tw_shot 02-video "$w"
colours=$(convert "$TW_SHOTS/02-video.png" -crop 400x220+300+200 +repage -format %k info: 2>/dev/null)
echo "      video frame colours: ${colours:-?}"
tw_check "the first frame is drawn" test "${colours:-0}" -gt 40
tw_check "it waits paused" bash -c "! grep -q 'ui: image viewer video paused 0' '$TW_LOG'"
key space
tw_check "Space plays it" wait_log 'ui: image viewer video paused 0' 5
sleep 2; tw_shot 03-playing "$w"

# ---- 3. Open in Player continues at the same time
at=$(grep -o 'image viewer video open-in-player=[0-9]*,[0-9]*' "$TW_LOG" | tail -1 | grep -o '[0-9]*,[0-9]*')
tw_check "Open in Player: its place is known" test -n "$at"
xdotool mousemove "${at%,*}" "${at#*,}" click 1
tw_check "the Player plays the video" wait_log 'ui: player play b-clip.mp4 from' 10
from=$(grep -o 'ui: player play b-clip.mp4 from [0-9-]*' "$TW_LOG" | tail -1 | grep -o '[0-9-]*$')
echo "      continued at ${from:-?} ms"
tw_check "… at the time Photos was at" test "${from:-0}" -ge 1000
tw_check "Photos paused it" bash -c "grep 'ui: image viewer video paused' '$TW_LOG' | tail -1 | grep -q 'paused 1'"
pw=$(tw_wait_window 'Panero Player' 10)
tw_check "the Player window is open" test -n "$pw"
sleep 1; tw_shot 04-player "$pw"
if [ -n "$pw" ]; then focus "$pw"; key ctrl+w; fi
tw_check "Ctrl+W closes the Player" tw_gone 'Panero Player' 5

# ---- 4. a photo after the video; a damaged video
focus "$w"; key Right
tw_check "the next photo is shown as before" wait_log 'ui: image viewer decoded png 600x600' 10
key Right
tw_check "a damaged video: a message" wait_log 'ui: player failed' 10
sleep 0.5; tw_shot 05-damaged "$w"
key Left; key Left
tw_check "back on the video" bash -c "[ \"\$(grep -c 'ui: image viewer video b-clip.mp4 print' '$TW_LOG')\" -ge 2 ]"
# ---- 5. the wheel over the video goes on, as over a photo (owner, 0.8.0~dev.2: it stopped there)
before=$(grep -c 'ui: image viewer decoded png 600x600' "$TW_LOG")
eval "$(xdotool getwindowgeometry --shell "$w")"
xdotool mousemove $((X + WIDTH / 2)) $((Y + HEIGHT / 2)); sleep 0.4; xdotool click 5
tw_check "the wheel over the video goes on to the next photo" \
  bash -c "for _ in \$(seq 1 40); do [ \"\$(grep -c 'ui: image viewer decoded png 600x600' '$TW_LOG')\" -gt $before ] && exit 0; sleep 0.25; done; exit 1"
sleep 0.5; xdotool click 4
tw_check "… and back to the video" bash -c "for _ in \$(seq 1 20); do [ \"\$(grep -c 'ui: image viewer video b-clip.mp4 print' '$TW_LOG')\" -ge 3 ] && exit 0; sleep 0.25; done; exit 1"
tw_close "$w"
tw_check "Esc closes Photos" tw_gone 'b-clip.mp4' 5
tw_check "Photos alone ends with its window" tw_wait_exit "$TW_PID" 10
grep -E 'ui: (image viewer|photos strip|player play|player failed|tool)' "$TW_LOG" > "$TW_SHOTS/trace.txt"
tw_finish
