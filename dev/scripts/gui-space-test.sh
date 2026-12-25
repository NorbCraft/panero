#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: What Takes Space (FM-6) over the other panel, in a private Xvfb
# session with a throwaway HOME (build/space-home):
# - "What Takes Space" in the empty-space menu and in a folder's menu;
# - Tools › What Takes Space counts the panel's folder: the largest first,
#   hidden files counted, a hard link counted once;
# - Enter and Right go into a folder, Backspace and Left back out;
# - the map is the second view: a click in the middle goes back out;
# - Enter on a file shows it in its folder; Tab goes back and forth;
# - Move to Trash asks once, the sizes shrink, Ctrl+Z brings the file back;
# - a cloud folder is not counted until Enter on its row; counting a cloud
#   folder itself asks first;
# - Esc closes; Quick View and What Takes Space replace each other.
#   dev/scripts/gui-space-test.sh   (pictures: build/space-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup space
export PANERO_UI_TRACE=1 PANERO_QUICKVIEW_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Look&Feel" --key "Show Hidden" false
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Space" --key "View" list

S="$TW_HOME/Space"
rm -rf "$S" "$TW_HOME/Cloud Offline" "$XDG_DATA_HOME/Trash"
mkdir -p "$S/Big/Inner" "$S/Small" "$S/.cache" "$S/Empty"
head -c 3145728 /dev/zero > "$S/Big/video.bin"
head -c 1048576 /dev/zero > "$S/Big/Inner/part.bin"
head -c 2097152 /dev/zero > "$S/loose.bin"
head -c 512000 /dev/zero > "$S/.cache/hidden.bin"
head -c 10240 /dev/zero > "$S/Small/a.txt"
ln "$S/loose.bin" "$S/Small/linked.bin"   # the same file again: counted once
# a cloud drive's local copies: not counted until asked
mkdir -p "$TW_HOME/Cloud Offline/TestDrive"
head -c 65536 /dev/zero > "$TW_HOME/Cloud Offline/TestDrive/far.bin"

tw_start --left="$S" --right="$TW_HOME"
LOG="$TW_LOG"
win=$(tw_main_window 20)
tw_check "Panero starts" test -n "$win"
sleep 2
eval "$(xdotool getwindowgeometry --shell "$win" | sed 's/^/W_/')"
k() { xdotool key --clearmodifiers --delay 80 "$@"; sleep 0.5; }
count() { grep -c -- "$1" "$LOG"; }
lastline() { grep -- "$1" "$LOG" | tail -1; }
wait_more() { # pattern before-count [tries]
  for _ in $(seq 1 "${3:-40}"); do [ "$(grep -c -- "$1" "$LOG")" -gt "$2" ] && return 0; sleep 0.25; done; return 1
}
act() { gdbus call --session --dest io.github.norbcraft.panero --object-path /panero/MainWindow_1 \
        --method org.kde.KMainWindow.activateAction "$1" >/dev/null 2>&1 & sleep 1; }
toTop() { "$TW_ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3; }
refocus() { xdotool windowfocus --sync "$win" 2>/dev/null; sleep 0.3; }
left_panel() { refocus; xdotool mousemove $((W_X + 300)) $((W_Y + W_HEIGHT * 2 / 3)) click 1; sleep 0.5; }
rows_now() { lastline "ui: space rows" | sed 's/^.*ui: space rows //'; }
wait_rows() { # the exact rows the list must show
  for _ in $(seq 1 30); do [ "$(rows_now)" = "$1" ] && return 0; sleep 0.2; done
  echo "      rows: $(rows_now)"; return 1
}
button() { # name: x,y of the latest traced buttons
  lastline "ui: space buttons" | grep -o -- " $1=[0-9]*,[0-9]*" | cut -d= -f2
}
click_at() { xdotool mousemove --sync "${1%,*}" "${1#*,}"; sleep 0.3; xdotool click 1; sleep 0.6; }
popup_open() { # heading start, before-count
  wait_more "ui: popup tone=.*heading=\"$1" "$2" && { sleep 0.4; toTop; }
}
menu_entries() { lastline "ui: menu $1" | sed "s/^.*ui: menu $1: //" | tr '|' '\n'; }

ROWS_ROOT="folder=. size=6813696 count=5: Big/=4194304, loose.bin=2097152, .cache/=512000, Small/=10240, Empty/=0"
ROWS_BIG="folder=Big size=4194304 count=2: video.bin=3145728, Inner/=1048576"

# --- the menus offer it -------------------------------------------------------
left_panel
k Home
before=$(count "ui: menu background")
k shift+F10
wait_more "ui: menu background" "$before"
tw_check "the empty-space menu has What Takes Space" bash -c "grep -qx 'What Takes Space' <<<\"\$1\"" _ "$(menu_entries background)"
k Escape
k Home; xdotool type --delay 60 "Big"; sleep 0.6; k Escape
before=$(count "ui: menu file")
k shift+F10
wait_more "ui: menu file" "$before"
tw_check "a folder's menu has What Takes Space" bash -c "grep -qx 'What Takes Space' <<<\"\$1\"" _ "$(menu_entries file)"
k Escape

# --- Tools › What Takes Space: counts the panel's folder ---------------------------
left_panel; k Home
before=$(count "ui: space done")
act "disk usage"
tw_check "Tools › What Takes Space counts the panel's folder" wait_more "ui: space done" "$before" 60
tw_check "… six files, the hard link once, hidden files counted" \
  bash -c "grep 'ui: space done' '$LOG' | tail -1 | grep -q 'files=6 folders=6 bytes=6813696 skipped=0 unreadable=0 stopped=0'"
tw_check "the largest first" wait_rows "$ROWS_ROOT"
sleep 0.6
tw_shot 01-list

# --- into folders and back out ------------------------------------------------------
left_panel
before=$(count "ui: space focus=list")
k Tab
tw_check "Tab in the files moves into the list" wait_more "ui: space focus=list" "$before"
k Return
tw_check "Enter goes into the folder" wait_rows "$ROWS_BIG"
k Down Right
tw_check "Right goes into a folder too" wait_rows "folder=Big/Inner size=1048576 count=1: part.bin=1048576"
k BackSpace
tw_check "Backspace goes back out, the cursor on the folder" wait_rows "$ROWS_BIG"
tw_shot 02-big
k Left
tw_check "Left goes back out too" wait_rows "$ROWS_ROOT"
before=$(count "ui: reveal folder=$S current=loose.bin")
k Down Return
tw_check "Enter on a file shows it in its folder" wait_more "ui: reveal folder=$S current=loose.bin" "$before"
before=$(count "ui: space focus=list")
k Tab
tw_check "… the files get the focus, Tab returns to the list" wait_more "ui: space focus=list" "$before"
before=$(count "ui: space focus=panel")
k Tab
tw_check "Tab in the list goes back to the files" wait_more "ui: space focus=panel" "$before"

# --- the map ------------------------------------------------------------------------
left_panel; k Tab; k Home Return
wait_rows "$ROWS_BIG" >/dev/null
before=$(count "ui: space map Big")
click_at "$(button map)"
tw_check "Map shows the rings of the folder" wait_more "ui: space map Big center=" "$before"
sleep 1
tw_shot 03-map
center=$(lastline "ui: space map Big" | grep -o 'center=[0-9]*,[0-9]*' | cut -d= -f2)
before=$(count "ui: space map \. center=")
click_at "$center"
tw_check "a click in the middle goes back out" wait_more "ui: space map \. center=" "$before"
sleep 0.6
tw_shot 04-map-root
before=$(count "ui: space view list")
click_at "$(button list)"
tw_check "List shows the list again" wait_more "ui: space view list" "$before"
tw_check "… of the same folder" wait_rows "$ROWS_ROOT"

# --- the row's menu, Move to Trash, Undo ----------------------------------------------
left_panel; k Tab; k Home Down
before=$(count "ui: space menu")
k shift+F10
tw_check "a row has its menu" wait_more "ui: space menu" "$before"
tw_check "… Show in Panel and Move to Trash" bash -c "grep 'ui: space menu' '$LOG' | tail -1 | grep -q 'menu Show in Panel|Move to Trash\$'"
k Escape
# the panel's file keys mean the list while it has the keyboard (review 10-8)
all=$(find "$S" | LC_ALL=C sort)
before=$(count 'popup tone=question heading="Move “loose.bin” to the Trash?"')
k F8
tw_check "F8 asks about the row of the list" popup_open 'Move “loose.bin” to the Trash?' "$before"
k Escape
before=$(count "ui: space file key refused"); popups=$(count "ui: popup")
k F2 F5 F6 shift+F8 ctrl+c
tw_check "F2, F5, F6, Shift+F8 and Ctrl+C do nothing there" test "$(count "ui: space file key refused")" = $((before + 5)) -a "$(count "ui: popup")" = "$popups"
tw_check "… and no file of the panel went away" test "$(find "$S" | LC_ALL=C sort)" = "$all"
before=$(count 'popup tone=question heading="Move “loose.bin” to the Trash?"')
k Delete
tw_check "Delete asks once" popup_open 'Move “loose.bin” to the Trash?' "$before"
tw_check "… and says the size" bash -c "grep -q 'ui: space trash ask 1 bytes=2097152' '$LOG'"
tw_shot 05-trash-question
before=$(count "ui: space gone")
k Return
tw_check "the sizes shrink after the Trash" wait_more "ui: space gone 1 bytes=2097152" "$before" 60
tw_check "the file is in the Trash" bash -c "[ ! -e '$S/loose.bin' ] && [ \$(ls '$XDG_DATA_HOME/Trash/files' | wc -l) -eq 1 ]"
tw_check "… and gone from the list" wait_rows "folder=. size=4716544 count=4: Big/=4194304, .cache/=512000, Small/=10240, Empty/=0"
sleep 0.5
tw_shot 06-after-trash
left_panel
k ctrl+z
for _ in $(seq 1 40); do [ -e "$S/loose.bin" ] && break; sleep 0.25; done
tw_check "Ctrl+Z brings it back" test -e "$S/loose.bin"
before=$(count "ui: space done files=6 folders=6 bytes=6813696")
click_at "$(button again)"
tw_check "Count Again counts it again" wait_more "ui: space done files=6 folders=6 bytes=6813696" "$before" 60

# --- cloud folders --------------------------------------------------------------------
left_panel; k BackSpace; sleep 1   # Home
before=$(count "ui: space done")
act "disk usage"
tw_check "Home is counted" wait_more "ui: space done" "$before" 80
tw_check "… with the cloud folder not counted" bash -c "grep 'ui: space rows folder=\.' '$LOG' | tail -1 | grep -q 'Cloud Offline/=cloud'"
tw_shot 07-home
left_panel; k Tab
xdotool type --delay 80 "Cloud"; sleep 0.6
before=$(count "ui: space counted")
k Return
tw_check "Enter on its row counts it" wait_more "ui: space counted Cloud Offline bytes=65536 stopped=0" "$before" 60
tw_check "… and the row shows its size" bash -c "grep 'ui: space rows folder=\.' '$LOG' | tail -1 | grep -q 'Cloud Offline/=65536'"
sleep 0.5
tw_shot 08-cloud-counted
# a cloud folder itself: asked first
left_panel; k Home; xdotool type --delay 80 "Cloud"; sleep 0.6; k Escape; k Return; sleep 0.8
before=$(count 'popup tone=question heading="Count what takes space in “Cloud Offline”?"')
act "disk usage"
tw_check "counting a cloud folder asks first" popup_open 'Count what takes space in “Cloud Offline”?' "$before"
tw_shot 09-cloud-question
before=$(count "ui: space done files=1 folders=2 bytes=65536")
k Return
tw_check "… and counts it when asked, all of it" wait_more "ui: space done files=1 folders=2 bytes=65536" "$before" 60

# --- Esc closes; Quick View and What Takes Space replace each other ---------------------
before=$(count "ui: space closed")
left_panel; k Tab; k Escape
tw_check "Esc in the list closes What Takes Space" wait_more "ui: space closed" "$before"
left_panel; k BackSpace; sleep 0.8   # Home again
before=$(count "ui: space done")
act "disk usage"
wait_more "ui: space done" "$before" 60
before=$(count "ui: space closed")
left_panel; k ctrl+q
tw_check "Quick View replaces What Takes Space" bash -c "for _ in \$(seq 1 20); do [ \$(grep -c 'ui: space closed' '$LOG') -gt $before ] && grep -q 'quickview: opened' '$LOG' && exit 0; sleep 0.25; done; exit 1"
before=$(count "quickview: closed")
act "disk usage"
tw_check "… and What Takes Space replaces Quick View" wait_more "quickview: closed" "$before"
sleep 1
tw_shot 10-reopened

cp "$LOG" "$TW_ROOT/build/space-test.log" 2>/dev/null
tw_finish
