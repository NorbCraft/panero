#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: the tools in narrow windows (review 10-4). In half a screen and less every
# command can be reached: the names of buttons go first, then the commands go into the menu
# of a "…" button; Save and Cancel stay where they are.
# (Every width and every text position: autotests/panerobartest.)
#
#   dev/scripts/gui-narrow-test.sh          (needs about 40 seconds)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup narrow
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
F="$TW_HOME/files"; mkdir -p "$F"
convert -size 900x600 gradient:skyblue-navy "$F/photo.jpg"
convert -size 600x800 xc:white -pointsize 40 -annotate +60+100 'Page one' \( -size 600x800 xc:white -annotate +60+100 'Page two' \) "$F/doc.pdf"
printf 'line one\nline two\n' > "$F/note.txt"
ffmpeg -v error -y -f lavfi -i testsrc=duration=4:size=320x240:rate=10 -pix_fmt yuv420p "$F/clip.mp4" 2>/dev/null

last() { grep -ah "$1" "$TW_HOME"/run-*.log 2>/dev/null | tail -1; }
wait_line() { local i; for ((i = 0; i < ${2:-6} * 5; i++)); do [ -n "$(last "$1")" ] && return 0; sleep 0.2; done; return 1; }
more_of() { last "ui: bar $1 " | sed -n 's/.*more=\([0-9]*\),\([0-9]*\).*/\1 \2/p'; } # where "…" is
menu_of() { last "ui: bar $1 " | sed -n 's/.*menu=\([^ ].*\) more=.*/\1/p'; }
wide() { xdotool windowsize --sync "$w" "$1" 700; sleep 0.8; }
open_tool() { tw_start --tool "$1" "$2"; w=$(tw_wait_window "$3" 15); sleep 1.2; xdotool windowmove "$w" 0 0 windowfocus "$w"; sleep 0.3; }
pick() { # entry of the open "…" menu
  local at; at=$(last 'ui: bar menu ' | tr ';' '\n' | sed 's/.*bar menu //' | sed -n "s/^$1=\([0-9]*\),\([0-9]*\)/\1 \2/p")
  [ -n "$at" ] && xdotool mousemove $at click 1
}

# ---- Panero PDF
open_tool pdf "$F/doc.pdf" '^doc.pdf'
pages=$(last 'ui: pdf header pages=' | sed 's/.*pages=\([0-9]*\),\([0-9]*\).*/\1 \2/')
wide 960; tw_shot 01-pdf-960 "$w"
wide 640; tw_shot 02-pdf-640 "$w"
echo "      PDF at 640, in the menu: $(menu_of pdfToolbar)"
at=$(more_of pdfToolbar)
tw_check "PDF, 640 wide: a \"…\" button has what does not fit" test -n "$at"
[ -n "$at" ] && xdotool mousemove $at click 1; sleep 0.8; tw_shot 03-pdf-menu
tw_check "… Properties and Presentation among it" grep -q 'Presentation=.*Properties' <<< "$(last 'ui: bar menu ')"
pick Presentation; sleep 1; xdotool key Escape; sleep 0.5
tw_check "… and a click on an entry does it" wait_line 'ui: pdf presentation' 4
xdotool windowfocus "$w"; before=$(md5sum < "$F/doc.pdf")
wide 420; tw_shot 04-pdf-420 "$w"
wide 1160; xdotool mousemove $pages click 1; sleep 1.5
wide 640; tw_shot 05-pages-640 "$w"
xdotool key ctrl+l; sleep 0.8; xdotool mousemove 595 24 click 1; sleep 2.5; tw_shot 06-pages-saved "$w"
tw_check "PDF Pages, 640 wide: Save is there and saves" test "$(md5sum < "$F/doc.pdf")" != "$before"

# ---- Panero Photos
open_tool photos "$F/photo.jpg" '^photo.jpg'
wide 640; tw_shot 10-photos-640 "$w"
echo "      Photos at 640, in the menu: $(menu_of imageViewerToolbar)"
tw_check "Photos, 640 wide: a \"…\" button has what does not fit" test -n "$(more_of imageViewerToolbar)"
xdotool key e; sleep 1.5; xdotool key ctrl+r; sleep 1; tw_shot 11-edit-640 "$w"
xdotool mousemove 595 24 click 1; sleep 1.5; tw_shot 12-edit-save
tw_check "Photos, editing, 640 wide: Save… is there and asks where" wait_line 'ui: popup .*Save the changes to photo' 3

# ---- Panero Text and Panero Player
open_tool text "$F/note.txt" '^note.txt'
wide 420; tw_shot 20-text-420 "$w"
echo "      Text at 420, in the menu: $(menu_of textToolbar)"
tw_check "Text, 420 wide: a \"…\" button has what does not fit" test -n "$(more_of textToolbar)"
if [ -s "$F/clip.mp4" ] && ls "$PANERO_PLUGIN_DIR"/tools/panero_player.* >/dev/null 2>&1; then
  open_tool player "$F/clip.mp4" '^clip.mp4'
  wide 380; tw_shot 30-player-380 "$w"
  echo "      Player at 380, in the menu: $(menu_of playerToolbar)"
  tw_check "Player, 380 wide: a \"…\" button has what does not fit" test -n "$(more_of playerToolbar)"
fi
tw_finish
