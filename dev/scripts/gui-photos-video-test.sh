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
# - the wheel over the video goes on to the next item, as over a photo;
# - a slideshow plays a video to its end, or its first 10 s (a setting), also the one it
#   starts on; a photo that is read slowly has its whole time;
# - Similar Photos leaves the folder's videos out.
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

# ---- 1b. Similar Photos compares the photos, not the folder's videos
focus "$w"
eval "$(xdotool getwindowgeometry --shell "$w" | sed 's/^/G_/')"
xdotool mousemove $((G_X + G_WIDTH / 2)) $((G_Y + G_HEIGHT / 2)) click 3
tw_check "the photo's menu has Find Similar Photos" wait_log 'ui: photo menu similar=' 5
at=$(grep -o 'photo menu similar=[0-9]*,[0-9]*' "$TW_LOG" | tail -1 | grep -o '[0-9]*,[0-9]*')
[ -n "$at" ] && xdotool mousemove "${at%,*}" "${at#*,}" click 1
tw_check "Similar Photos compares the 2 photos, not the 2 videos" wait_log 'ui: similar mode on photos=2 ' 5
focus "$w"; key Escape
tw_check "Esc leaves Similar Photos" wait_log 'ui: similar mode off' 5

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
player_window() { xdotool search --onlyvisible --class 'panero\.player' 2>/dev/null | head -1; }
for i in $(seq 1 40); do pw=$(player_window); [ -n "$pw" ] && break; sleep 0.25; done
tw_check "the Player window is open" test -n "$pw"
sleep 1; tw_shot 04-player "$pw"
if [ -n "$pw" ]; then focus "$pw"; key ctrl+w; fi
tw_check "Ctrl+W closes the Player" bash -c "for _ in \$(seq 1 20); do xdotool search --onlyvisible --class 'panero\.player' >/dev/null 2>&1 || exit 0; sleep 0.25; done; exit 1"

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

# ---- 6. a slideshow plays a video to its end, or its first 10 s (TOOLS-SPEC §3.3)
# the time from "slideshow next <a>" to "slideshow next <b>" by the log's clock, in
# seconds (empty: not seen)
show_time() { # first next-name, second next-name, seconds to wait
  local i
  for ((i = 0; i < $3 * 4; i++)); do
    grep -q "ui: slideshow next $2" "$TW_LOG" && break
    sleep 0.25
  done
  python3 -I - "$TW_LOG" "$1" "$2" <<'PY'
import re, sys
log, first, second = sys.argv[1:4]
seen = {}
for line in open(log, errors="replace"):
    m = re.match(r"(\d+):(\d+):(\d+\.\d+)-info .*ui: slideshow next (\S+)", line)
    if m and m.group(4) in (first, second) and m.group(4) not in seen:
        seen[m.group(4)] = int(m.group(1)) * 3600 + int(m.group(2)) * 60 + float(m.group(3))
if first in seen and second in seen:
    print("%.2f" % (seen[second] - seen[first]))
PY
}
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group 'Image Viewer' --key 'Slideshow Interval' 3
S="$TW_HOME/Show"; mkdir -p "$S"
convert -size 800x500 gradient:'#1d4ed8'-'#a5f3fc' "$S/1-photo.jpg"
ffmpeg -nostdin -loglevel error -y -f lavfi -i testsrc2=size=320x180:rate=25:duration=6 -c:v libx264 -preset ultrafast \
  -pix_fmt yuv420p "$S/2-short.mp4"
convert -size 600x600 gradient:'#b45309'-'#fde68a' "$S/3-photo.png"
tw_start --tool photos "$S/1-photo.jpg"
w=$(tw_wait_window '1-photo.jpg' 15)
focus "$w"; key F5
# the bar has "Videos" (how long they play) when the show has videos: its menu
wait_log 'ui: slideshow bar ' 5
vb=$(grep -o 'ui: slideshow bar .*' "$TW_LOG" | tail -1 | grep -o 'videos=[0-9]*,[0-9]*' | sed 's/videos=//')
tw_check "slideshow: the bar has Videos" test -n "$vb"
[ -n "$vb" ] && { xdotool mousemove "${vb%,*}" "${vb#*,}" click 1; sleep 0.7; tw_shot 06-slideshow-videos-menu; xdotool key Escape; sleep 0.3; }
tw_check "slideshow: the video plays when the show reaches it" \
  bash -c "for _ in \$(seq 1 40); do grep -q 'ui: slideshow next 2-short.mp4' '$TW_LOG' && grep -q 'ui: image viewer video paused 0' '$TW_LOG' && exit 0; sleep 0.25; done; exit 1"
sleep 1; tw_shot 06-slideshow-video "$w"
took=$(show_time 2-short.mp4 3-photo.png 20)
echo "      the 6 s video stayed ${took:-?} s (the interval is 3 s)"
tw_check "slideshow: the video plays to its end, then the next photo" \
  bash -c "[ -n '$took' ] && (( \$(echo '$took >= 5.5 && $took < 10' | bc) )) && grep -q 'ui: image viewer video ended' '$TW_LOG'"
kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 10

kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group 'Image Viewer' --key 'Slideshow Videos' first10
cp "$P/b-clip.mp4" "$S/2-short.mp4"   # now 20 s long
tw_start --tool photos "$S/1-photo.jpg"
w=$(tw_wait_window '1-photo.jpg' 15)
focus "$w"; key F5
took=$(show_time 2-short.mp4 3-photo.png 30)
echo "      the 20 s video stayed ${took:-?} s (its first 10 s)"
tw_check "slideshow, \"Play the First 10 Seconds\": the next photo after 10 s" \
  bash -c "[ -n '$took' ] && (( \$(echo '$took >= 9 && $took < 13' | bc) ))"
kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 10

# ---- 7. the show starts on a video: it plays to its end too (review 5-15)
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group 'Image Viewer' --key 'Slideshow Videos' whole
V="$TW_HOME/First"; mkdir -p "$V"
ffmpeg -nostdin -loglevel error -y -f lavfi -i testsrc2=size=320x180:rate=25:duration=7 -c:v libx264 -preset ultrafast \
  -pix_fmt yuv420p "$V/1-first.mp4"
cp "$S/1-photo.jpg" "$V/2-photo.jpg"; cp "$S/3-photo.png" "$V/3-photo.png"
tw_start --tool photos "$V/2-photo.jpg"
w=$(tw_wait_window '2-photo.jpg' 15)
focus "$w"; key Left; wait_log 'ui: image viewer video 1-first.mp4' 5; sleep 0.5; key F5
tw_check "slideshow started on a video: it plays" wait_log 'ui: image viewer video paused 0' 3
tw_check "… to its end, then the photo" wait_log 'ui: slideshow next 2-photo.jpg' 12
tw_check "… not after the photos' 3 s" grep_log 'ui: image viewer video ended'
kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 10

# ---- 8. a photo that takes long to read (a large RAW, a network folder) has its whole
# time on the screen: the 3 s start when it is shown (review 5-15)
W="$TW_HOME/panero-slow"; mkdir -p "$W"
for n in 1 2 3 4 5; do cp "$S/1-photo.jpg" "$W/$n-photo.jpg"; done
export PANERO_SLOWSTAT_WORKERS=1 PANERO_SLOWSTAT_MS=2300
LD_PRELOAD="$(tw_shim slowstat)" tw_start --tool photos "$W/1-photo.jpg"
unset PANERO_SLOWSTAT_WORKERS PANERO_SLOWSTAT_MS
w=$(tw_wait_window '1-photo.jpg' 40); wait_log 'ui: image viewer decoded' 30
focus "$w"; key F5
wait_log 'ui: slideshow next 4-photo.jpg' 60
stayed=$(python3 -I - "$TW_LOG" <<'PY'
import re, sys
shown = None
seen = False
for line in open(sys.argv[1], errors="replace"):
    m = re.match(r"(\d+):(\d+):(\d+\.\d+)-info .*ui: (.*)", line)
    if not m:
        continue
    t = int(m.group(1)) * 3600 + int(m.group(2)) * 60 + float(m.group(3))
    if m.group(4).startswith("slideshow next 3-photo.jpg"):
        seen = True
    elif seen and shown is None and m.group(4).startswith("image viewer decoded"):
        shown = t
    elif m.group(4).startswith("slideshow next 4-photo.jpg"):
        print("%.2f" % (t - shown) if shown else "never")
        break
PY
)
echo "      the slow photo was on the screen for ${stayed:-?} s"
tw_check "slideshow: a photo that is read slowly is shown for its whole time" \
  bash -c "[ -n '$stayed' ] && [ '$stayed' != never ] && (( \$(echo '$stayed >= 2.8' | bc) ))"
kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 10
tw_finish
