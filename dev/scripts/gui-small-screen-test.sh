#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: a small screen, 1024x600 (review 10-5). Every window with many fields opens
# no larger than the screen, can be made smaller than it, and has its buttons in sight;
# the fields scroll. With "large" the screen is 1920x1080, and they open as large as their
# fields ask, without scroll bars.
#   dev/scripts/gui-small-screen-test.sh [large]   (pictures: build/small-screen-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
LARGE=false; [ "${1:-}" = large ] && LARGE=true
WIDE=${TW_SCREEN:-1024x600}; $LARGE && WIDE=1920x1080; export TW_SCREEN=$WIDE
SW=${WIDE%x*}; SH=${WIDE#*x}
tw_setup small-screen$($LARGE && echo -large)
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_SEARCH_NO_INDEX=1
L="$TW_HOME/L"; mkdir -p "$L"; for i in 1 2 3; do echo x > "$L/note $i.txt"; done
tw_start --left="$L" --right="$TW_HOME"
MAIN=$(tw_main_window 30); sleep 1.5
eval "$(xdotool getwindowgeometry --shell "$MAIN" | sed 's/^/W_/')"
xdotool windowfocus "$MAIN"; xdotool mousemove $((W_X + W_WIDTH / 2 - 60)) $((W_Y + W_HEIGHT / 2)) click 1; sleep 0.5; xdotool key ctrl+a; sleep 0.3
act() { gdbus call --session --dest io.github.norbcraft.panero --object-path /panero/MainWindow_1 --method org.kde.KMainWindow.activateAction "$1" >/dev/null 2>&1 & }
min() { xprop -id "$1" WM_NORMAL_HINTS | sed -n 's/.*minimum size: \([0-9]*\) by \([0-9]*\).*/\1 \2/p'; }
window() { # name action title picture [width height it asks for]
  local w g m
  act "$2"; w=$(tw_wait_window "$3" 8)
  if [ -z "$w" ]; then tw_check "$1 opens" false; return; fi
  sleep 1.2
  eval "$(xdotool getwindowgeometry --shell "$w" | sed 's/^/G_/')"; m=$(min "$w"); m=${m:-0 0}
  tw_shot "$4" "$w"
  tw_check "$1 opens within the screen (${G_WIDTH}x$G_HEIGHT)" test "$G_WIDTH" -le "$SW" -a "$G_HEIGHT" -le "$SH"
  tw_check "… and can be as small as the screen (${m/ /x})" test "${m% *}" -le "$((SW - 10))" -a "${m#* }" -le "$((SH - 40))"
  $LARGE && [ -n "${5:-}" ] && tw_check "… and has room for all its fields (${5}x$6)" test "$G_WIDTH" -ge "$5" -a "$G_HEIGHT" -ge "$6"
  xdotool windowfocus "$w" key Escape; sleep 0.8
  if xdotool search --onlyvisible --name "$3" >/dev/null 2>&1; then xdotool windowclose "$w" 2>/dev/null; sleep 0.8; fi
  xdotool windowfocus "$MAIN"; sleep 0.2
}
window "Multi-Rename" multirename '^Multi-Rename' 01-rename 1150 600
window "Advanced Search" "advanced search" '^Search' 02-search 900 620
window "Synchronize Folders" "sync dirs" '^Synchronize Folders' 03-sync 1010 620
window "Manage User Actions" "manage useractions" '^Manage User Actions' 04-actions 800 640
window "Report a Problem" "panero report problem" '^Report a Problem' 05-report
window "What's New" "panero whats new" "^What.s New" 06-news
window "Keyboard Shortcuts" "panero keyboard shortcuts" '^Keyboard Shortcuts' 07-shortcuts
window "Filter Files" "custom files" '^Filter Files' 09-filter 900 620
window "Settings" konfigurator '^Settings' 08-settings
tw_finish
