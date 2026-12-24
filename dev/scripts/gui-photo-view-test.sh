#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Looking at photos in Photos:
#   sharp    100 % is sharp again after Rotate (review 5-12).
#   outside  another program deletes and replaces photos (5-13): the strip and the message.
#   types    a TGA and a PCX open (5-2), and a JPEG named .jpe or .jfif, a BMP named .dib
#            (5-19); an animation too large to play says so (5-9).
#   ends     Home and End show the first and the last photo (5-19).
#
#   dev/scripts/gui-photo-view-test.sh [sharp|outside|types|ends]   (default: all)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
CASES=${1:-sharp outside types ends}
tw_setup "pview-${1:-all}"
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_PRINT_NO_PRINTERS=1
F="$TW_HOME/photos"; rm -rf "$F"; mkdir -p "$F"

key() { xdotool key --clearmodifiers "$@"; sleep 0.4; }
soon() { local n=$(( $1 * 5 )); shift; while (( n-- > 0 )); do "$@" 2>/dev/null && return 0; sleep 0.2; done; return 1; }
seen() { grep -aq "ui: $1" "$TW_LOG"; }
focus() { W=$(tw_wait_window "$1" 10); [ -n "$W" ] || return 1; xdotool windowraise "$W"; sleep 0.3; xdotool windowfocus "$W"; sleep 0.4; }
stop() { kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 8 || kill -9 "$TW_PID" 2>/dev/null; }
# how much the middle of the window differs from one grey (per cent)
contrast() { import -window "$W" png:- | convert - -gravity center -crop 160x160+0-40 +repage -colorspace Gray -format '%[fx:int(100*standard_deviation)]' info:; }
is_sharp() { [ "$(contrast)" -gt 30 ]; }

case_sharp() {
  # lines two pixels wide: grey when it is the preview made larger
  convert -size 4x4 xc:white -fill black -draw 'rectangle 0,0 1,3' "$TW_HOME/tile.png"
  convert -size 4000x3000 tile:"$TW_HOME/tile.png" -quality 95 "$F/lines.jpg"
  tw_start --image-viewer "$F/lines.jpg"; focus '^lines'; soon 8 seen "image viewer decoded"; sleep 0.8
  key 1; tw_check "sharp: 100 % shows the lines" soon 6 is_sharp
  # (Rotate shows the whole photo; 100 % is asked for before the file is written, and after it)
  xdotool key ctrl+r; key 1; soon 10 seen "image rotated lines.jpg"
  tw_check "sharp: ... after Rotate too" soon 6 is_sharp
  tw_shot sharp-1 "$W"
  key 0; key 1
  tw_check "sharp: ... and after Fit and 100 % again" soon 6 is_sharp
  key ctrl+r; key ctrl+r; soon 10 bash -c "[ \$(grep -ac 'ui: image rotated' '$TW_LOG') -ge 2 ]"; sleep 1; key 1
  tw_check "sharp: ... after two more turns" soon 6 is_sharp
  tw_shot sharp-2 "$W"
  stop
}

case_outside() {
  local n; for n in a b c d e; do convert -size 640x480 xc:navy -fill white -pointsize 200 -gravity center -annotate 0 "$n" "$F/$n.jpg"; done
  tw_start --image-viewer "$F/a.jpg"; focus '^a\.jpg'; soon 8 seen "image viewer decoded"; sleep 1.5
  rm "$F/c.jpg" "$F/d.jpg"; convert -size 640x480 xc:orange "$F/b.jpg"
  key Right; soon 5 bash -c "[ -n \"\$(xdotool search --onlyvisible --name '^b\.jpg')\" ]"; sleep 1.5; tw_shot outside-1 "$W"
  # (b.jpg is the strip's second picture: orange, not blue)
  local g; g=$(xdotool getwindowgeometry --shell "$W"); eval "$(grep -E 'WIDTH|HEIGHT' <<<"$g")"
  tw_check "outside: a replaced photo has its new picture in the strip" \
    bash -c "import -window $W png:- | convert - -crop ${WIDTH}x120+0+$((HEIGHT - 150)) +repage -fuzz 12% -fill black +opaque orange -format '%[fx:mean>0.005]' info: | grep -q 1"
  key Right
  tw_check "outside: the deleted photos leave the strip, both at once" soon 6 seen "image viewer gone 2 left 3"
  tw_check "outside: ... and the next one shows" soon 5 bash -c "[ -n \"\$(xdotool search --onlyvisible --name '^e\.jpg')\" ]"
  sleep 0.6; tw_shot outside-2 "$W"
  # Delete on a photo that is gone meanwhile
  rm "$F/e.jpg"; key Delete
  tw_check "outside: Move to Trash of a photo that is gone does not ask" soon 6 seen "image viewer gone 1 left 2"
  tw_check "outside: ... the one before shows" soon 5 bash -c "[ -n \"\$(xdotool search --onlyvisible --name '^b\.jpg')\" ]"
  # the whole folder is away (a drive was taken out): the list stays
  mv "$F" "$F.away"; key Left; sleep 1.5; tw_shot outside-3 "$W"
  tw_check "outside: when the drive is away the list stays" bash -c "[ \$(grep -ac 'ui: image viewer gone' '$TW_LOG') = 2 ]"
  mv "$F.away" "$F"; key Right; key Left; tw_check "outside: ... and shows again when it is back" soon 6 bash -c "[ -n \"\$(xdotool search --onlyvisible --name '^a\.jpg')\" ]"
  sleep 0.6; tw_shot outside-4 "$W"
  tw_check "outside: Photos still runs" tw_alive "$TW_PID"
  stop
}

case_types() {
  convert -size 320x240 gradient:red-blue "$F/one.tga"; convert "$F/one.tga" "$F/two.pcx"
  convert -size 300x200 gradient:red-blue "$F/f.png"; local list=() i; for i in $(seq 0 299); do list+=("$F/f.png"); done
  convert -delay 10 "${list[@]}" "$F/z-long.gif"; rm "$F/f.png"
  tw_start --image-viewer "$F/one.tga"; focus '^one'
  tw_check "types: a TGA opens" soon 6 seen "image viewer decoded tga 320x240"
  key Right; tw_check "types: a PCX opens" soon 6 seen "image viewer decoded pcx 320x240"
  key Right; tw_check "types: a long animation says that it does not play" soon 8 seen "image viewer animation does not play"
  sleep 0.5; tw_shot types-1 "$W"
  stop
  rm -f "$F"/*; convert -size 320x240 gradient:red-blue "$F/one.jpg"; cp "$F/one.jpg" "$F/two.jpe"; mv "$F/one.jpg" "$F/three.jfif"
  convert -size 300x200 gradient:red-blue "BMP3:$F/four.dib"
  tw_start --image-viewer "$F/two.jpe"
  tw_check "types: a .jpe opens" soon 8 seen "image viewer decoded jpe 320x240"
  focus '^two'; key Left; tw_check "types: a .jfif opens" soon 6 seen "image viewer decoded jfif 320x240"
  key Left; tw_check "types: a .dib opens" soon 6 seen "image viewer decoded dib 300x200"
  stop
}

case_ends() {
  local n; for n in a b c d e; do convert -size 640x480 xc:navy "$F/$n.jpg"; done
  shows() { [ -n "$(xdotool search --onlyvisible --name "^$1\.jpg")" ]; }
  tw_start --image-viewer "$F/c.jpg"; focus '^c\.jpg'; soon 8 seen "image viewer decoded"; sleep 0.5
  key End; tw_check "ends: End shows the last photo" soon 5 shows e
  key Home; tw_check "ends: Home shows the first one" soon 5 shows a
  # a slider in Edit keeps its own Home and End
  key e; soon 5 seen "image edit started"; key End; sleep 0.8
  tw_check "ends: ... not in Edit" shows a
  key Escape; stop
}

for c in $CASES; do rm -rf "$F" "$F.away"; mkdir -p "$F"; "case_$c"; done
tw_finish
