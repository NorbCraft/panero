#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: a folder with 20,000 files (review 8-10). While another program adds one
# file after the other, the panel does not read the whole folder for each of them, and
# shows them all in the end. Thumbnails are made for what is shown, also after a jump to
# the end of the folder.
#   dev/scripts/gui-many-files-test.sh   (pictures: build/many-files-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup many-files
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_SEARCH_NO_INDEX=1
B="$TW_HOME/big"; mkdir -p "$B" "$TW_HOME/R"
python3 -I - "$B" <<'P'
import sys
for i in range(20000):
    with open('%s/file %05d.%s' % (sys.argv[1], (i * 7919) % 20000, ('txt', 'csv', 'log')[i % 3]), 'w') as f: f.write('x' * (i % 50))
P
for i in 1 2 3; do convert -size 200x200 xc:'#d02020' "$B/zz $i.png"; done
LD_PRELOAD="$(tw_watch_shim)" tw_start --left="$B" --right="$TW_HOME/R"
WIN=$(tw_main_window 30)
totals() { grep -c "ui: panel left totals files=" "$TW_LOG"; }
shows() { grep "ui: panel left totals files=" "$TW_LOG" | tail -1 | grep -q "files=$1 "; }
wait_for() { local i; for ((i = 0; i < $1 * 4; i++)); do "${@:2}" && return 0; sleep 0.25; done; return 1; }
tw_check "the folder opens" wait_for 20 shows 20003
sleep 2
eval "$(xdotool getwindowgeometry --shell "$WIN" | sed 's/^/W_/')"
xdotool mousemove $((W_X + W_WIDTH / 2 - 200)) $((W_Y + W_HEIGHT / 2)) click 1; sleep 0.5
before=$(totals)
for i in $(seq 1 10); do echo new > "$B/new $i.part"; sleep 0.6; done
reads=$((($(totals) - before) / 2))   # the line comes twice for each reading
tw_check "ten new files, one after the other: the folder is read a few times, not ten ($reads)" test "$reads" -le 5
tw_check "… and all of them are shown in the end" wait_for 15 shows 20013
red() { # how much of the panel is the pictures' red, in thousandths
  import -window "$WIN" png:- | convert png:- -crop "$((W_WIDTH / 2))x$W_HEIGHT+0+0" +repage -fuzz 12% -fill black +opaque '#d02020' -fill white -opaque '#d02020' -colorspace Gray -format '%[fx:int(1000*mean)]' info:
}
xdotool key --clearmodifiers alt+shift+t; sleep 1; xdotool key --clearmodifiers End
is_red() { [ "$(red)" -ge 5 ]; }
tw_check "the end of the folder as thumbnails: the pictures' own" wait_for 15 is_red
tw_shot end
tw_finish
