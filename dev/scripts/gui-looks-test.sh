#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: one look in the whole program (review 10-16): the symbol of the marked menu
# row, the Settings window without scroll bars, Dark chosen while Panero runs, the map of What Takes Space in the dark look,
# the Player's start page with the recent files.
#   dev/scripts/gui-looks-test.sh   (pictures: build/looks-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
TW_SCREEN=1600x1000 tw_setup looks
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
L="$TW_HOME/L"; mkdir -p "$L/Work" "$L/Music"
for i in 1 2 3; do head -c $((i * 300000)) /dev/urandom > "$L/Work/report $i.bin"; head -c $((i * 200000)) /dev/urandom > "$L/Music/song $i.bin"; done
look() { # 1 light, 2 dark
  printf '\n[Panero Appearance]\nTheme=%s\nIcon Set=line\n' "$1" >> "$TW_HOME/config/panerorc"
}
wait_for() { local i; for ((i = 0; i < $1 * 5; i++)); do "${@:2}" && return 0; sleep 0.2; done; return 1; }
key() { xdotool key --clearmodifiers "$@"; sleep 0.5; }
act() { gdbus call --session --dest io.github.norbcraft.panero --object-path /panero/MainWindow_1 --method org.kde.KMainWindow.activateAction "$1" >/dev/null 2>&1 & sleep 1; }
begin() {
  tw_start --left="$L" --right="$TW_HOME"
  WIN=$(tw_main_window 30); sleep 1.5
  eval "$(xdotool getwindowgeometry --shell "$WIN" | sed 's/^/W_/')"
  xdotool windowfocus "$WIN" mousemove $((W_X + W_WIDTH / 2 - 60)) $((W_Y + W_HEIGHT * 2 / 3)) click 1; sleep 0.4
}
# share PICTURE X Y W H CONDITION: how many of 100 pixels of the area fit (r, g, b)
share() {
  python3 -I - "$@" <<'P'
import sys
from PIL import Image
name, x, y, w, h, condition = sys.argv[1], *map(int, sys.argv[2:6]), sys.argv[6]
area = Image.open(name).convert('RGB').crop((x, y, x + w, y + h))
print(round(100 * sum(1 for r, g, b in area.getdata() if eval(condition)) / (w * h)))
P
}

# ---- the light look: a menu, Settings
look 1; begin
act options_show_menubar; xdotool windowfocus "$WIN"; key alt+f; tw_shot 01-menu
symbol=$(share "$TW_SHOTS/01-menu.png" $((W_X + 6)) $((W_Y + 23)) 24 26 'min(r, g, b) > 225')
tw_check "the symbol of the marked menu row is white, like its text ($symbol %)" test "$symbol" -ge 4
key Escape Escape; xdotool windowfocus "$WIN"
act konfigurator; S=$(tw_wait_window '^Settings' 8); sleep 1.5; tw_shot 02-settings "$S"
tw_check "Settings › Appearance fits its window: no scroll bars" wait_for 4 grep -q "ui: settings room .* missing=0x0" "$TW_LOG"
xdotool windowfocus "$S"; key Escape; xdotool windowfocus "$WIN"

# ---- Dark in Quick Settings: every part of the window, without a restart
act "panero view colors"; key Right; sleep 1.5; key Escape; tw_shot 02b-dark-chosen
white=$(share "$TW_SHOTS/02b-dark-chosen.png" "$W_X" "$W_Y" "$W_WIDTH" "$W_HEIGHT" 'min(r, g, b) > 235')
tw_check "Dark reaches the file lists too, at once ($white % white)" test "$white" -lt 5
kill "$TW_PID"; wait "$TW_PID" 2>/dev/null

# ---- the dark look: the map
look 2; begin
act "disk usage"; sleep 1.5
map=$(grep -a "space buttons" "$TW_LOG" | tail -1 | grep -o ' map=[^ ]*' | cut -d= -f2)
xdotool mousemove "${map%,*}" "${map#*,}" click 1; sleep 1.5; tw_shot 03-map
white=$(share "$TW_SHOTS/03-map.png" $((${map%,*} - 200)) $((${map#*,} + 60)) 220 400 'min(r, g, b) > 235')
tw_check "the map of What Takes Space is dark in the dark look ($white % white)" test "$white" -lt 10
kill "$TW_PID"; wait "$TW_PID" 2>/dev/null

# ---- the Player: its title, its start page
if [ -n "$(find "$TW_STAGE/usr/lib" -name panero_player.so 2>/dev/null)" ] && command -v ffmpeg >/dev/null; then
  ffmpeg -v error -f lavfi -i testsrc=s=320x180:d=20 "$L/holiday film.mp4"
  tw_start --tool player "$L/holiday film.mp4"
  P=$(tw_wait_window '^holiday film\.mp4$' 10)
  tw_check "the Player's window is called like the file, as in the other tools" test -n "$P"
  sleep 1; kill "$TW_PID"; wait "$TW_PID" 2>/dev/null
  tw_start --tool player
  P=$(tw_wait_window '^Panero Player$' 10); sleep 1; tw_shot 04-player-start "$P"
  tw_check "the Player starts with the files played last" wait_for 4 grep -q "ui: player recent 1$" "$TW_LOG"
  at=$(grep -a "ui: player start " "$TW_LOG" | tail -1)
  clear=$(echo "$at" | grep -o 'clear=[0-9,]*' | cut -d= -f2)
  open=$(echo "$at" | grep -o 'open=[0-9,]*' | cut -d= -f2)
  if [ -n "$clear" ]; then
    # the list's first row lies between Open… and Clear the List
    xdotool windowfocus "$P" mousemove "${open%,*}" $((${clear#*,} - 44)) click 1; sleep 0.3
    xdotool click --repeat 2 --delay 80 1
  fi
  tw_check "a click on one plays it" wait_for 6 grep -q "ui: player play holiday film.mp4" "$TW_LOG"
  tw_shot 05-player-playing
else
  echo "SKIP  Panero Player is not staged, or ffmpeg is missing"
fi

tw_finish
