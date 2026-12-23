#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: Duplicates (FM-3) over the other panel, in a private Xvfb session
# with a throwaway HOME (build/duplicates-home):
# - "Find Duplicates…" in the empty-space menu and in a folder's menu;
# - Tools › Find Duplicates… asks first (Include subfolders), then lists the
#   groups, the largest saving first; empty and hidden files are left out;
# - the keep rules Newest, Oldest, Shortest Path and In Folder mark the others;
#   a group always keeps one file (Space and Insert in the list);
# - Enter shows the file in its folder; Tab goes back and forth;
# - Move Marked to Trash asks once, the groups shrink, Ctrl+Z brings the files back;
# - a file changed after the search is left out;
# - Esc closes; Quick View and Duplicates replace each other;
# - cloud folders (a mount, the local copies) are never read, and the search
#   is refused inside one.
#   dev/scripts/gui-duplicates-test.sh   (pictures: build/duplicates-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup duplicates
export PANERO_UI_TRACE=1 PANERO_QUICKVIEW_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Look&Feel" --key "Show Hidden" false
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false

D="$TW_HOME/Dupes"
chmod -R u+w "$TW_HOME/Dupes" 2>/dev/null; rm -rf "$TW_HOME/Dupes" "$TW_HOME/Cloud Offline" "$XDG_CACHE_HOME/panero/mounts" "$XDG_DATA_HOME/Trash"
mkdir -p "$D/sub/deeper" "$D/.hidden"
head -c 307200 /dev/urandom > "$D/big.bin"
cp "$D/big.bin" "$D/sub/big copy.bin"
cp "$D/big.bin" "$D/sub/deeper/big again.bin"
# the same size, the last byte different: not a duplicate
python3 -I -c "import sys; d=bytearray(open(sys.argv[1],'rb').read()); d[-1]^=0x55; open(sys.argv[2],'wb').write(d)" "$D/big.bin" "$D/sub/almost.bin"
printf 'hello\n' > "$D/note.txt"; printf 'hello\n' > "$D/sub/note.txt"; printf 'hello\n' > "$D/.hidden/note.txt"
printf 'world\n' > "$D/other.txt"; : > "$D/empty1"; : > "$D/sub/empty2"
touch -d '2024-01-01 10:00' "$D/big.bin"
touch -d '2025-06-01 10:00' "$D/sub/big copy.bin"
touch -d '2024-06-01 10:00' "$D/sub/deeper/big again.bin"
touch -d '2024-03-01 10:00' "$D/note.txt"
touch -d '2024-02-01 10:00' "$D/sub/note.txt"
# copies on "cloud drives": a mount (a slow path) and the local copies; never read
CLOUD="$XDG_CACHE_HOME/panero/mounts/TestDrive"
mkdir -p "$CLOUD" "$TW_HOME/Cloud Offline/TestDrive"
cp "$D/big.bin" "$CLOUD/big.bin"; cp "$D/big.bin" "$TW_HOME/Cloud Offline/TestDrive/big.bin"

tw_start --left="$D" --right="$CLOUD"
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
rows_now() { lastline "ui: duplicates rows" | sed 's/^.*ui: duplicates rows //'; }
wait_rows() { # the exact rows the list must show
  for _ in $(seq 1 30); do [ "$(rows_now)" = "$1" ] && return 0; sleep 0.2; done
  echo "      rows: $(rows_now)"; return 1
}
button() { # name: x,y of the latest traced buttons (traced 300 ms after a change)
  sleep 0.4
  lastline "ui: duplicates buttons" | grep -o -- " $1=[0-9]*,[0-9]*" | cut -d= -f2
}
click_at() { xdotool mousemove --sync "${1%,*}" "${1#*,}"; sleep 0.3; xdotool click 1; sleep 0.6; }
popup_open() { # heading start, before-count
  wait_more "ui: popup tone=.*heading=\"$1" "$2" && { sleep 0.4; toTop; }
}
menu_entries() { lastline "ui: menu $1" | sed "s/^.*ui: menu $1: //" | tr '|' '\n'; }

# --- the menus offer it -------------------------------------------------------
left_panel
k Home
before=$(count "ui: menu background")
k shift+F10
wait_more "ui: menu background" "$before"
tw_check "the empty-space menu has Find Duplicates…" bash -c "grep -qx 'Find Duplicates…' <<<\"\$1\"" _ "$(menu_entries background)"
k Escape
k Home; xdotool type --delay 60 "sub"; sleep 0.6; k Escape
before=$(count "ui: menu file")
k shift+F10
wait_more "ui: menu file" "$before"
tw_check "a folder's menu has Find Duplicates…" bash -c "grep -qx 'Find Duplicates…' <<<\"\$1\"" _ "$(menu_entries file)"
k Escape

# --- Tools › Find Duplicates…: asks, then lists ----------------------------------
left_panel; k Home
before=$(count 'popup tone=question heading="Find duplicates in “Dupes”"')
act "panero find duplicates"
tw_check "Tools › Find Duplicates… asks for the panel's folder" popup_open 'Find duplicates in “Dupes”' "$before"
tw_check "… with Include subfolders on" bash -c "grep -q 'ui: duplicates ask \"Dupes\" folders=1 subfolders=1' '$LOG'"
tw_shot 01-ask
before=$(count "ui: duplicates done")
k Return
tw_check "the search ends" wait_more "ui: duplicates done" "$before" 60
tw_check "two groups of seven files; empty, hidden and cloud files left out" \
  bash -c "lastline() { grep -- \"\$1\" '$LOG' | tail -1; }; lastline 'ui: duplicates done' | grep -q 'groups=2 files=7 saving=614406 unreadable=0 skipped=0 stopped=0'"
tw_check "the largest saving first, nothing marked" wait_rows "big.bin|sub/big copy.bin|sub/deeper/big again.bin ; note.txt|sub/note.txt"
sleep 0.6
tw_shot 02-results

# --- the keep rules -------------------------------------------------------------
xy=$(button newest); tw_check "the buttons are traced" test -n "$xy"
click_at "$xy"
tw_check "Keep Newest marks the older copies" wait_rows "*big.bin|sub/big copy.bin|*sub/deeper/big again.bin ; note.txt|*sub/note.txt"
tw_check "… and the footer counts them" bash -c "grep -q 'ui: duplicates marked 3 bytes=614406' '$LOG'"
click_at "$(button oldest)"
tw_check "Keep Oldest" wait_rows "big.bin|*sub/big copy.bin|*sub/deeper/big again.bin ; *note.txt|sub/note.txt"
click_at "$(button shortest)"
tw_check "Keep Shortest Path" wait_rows "big.bin|*sub/big copy.bin|*sub/deeper/big again.bin ; note.txt|*sub/note.txt"
before=$(count "ui: duplicates folders")
click_at "$(button folder)"
tw_check "In Folder lists the result's folders" wait_more "ui: duplicates folders" "$before"
tw_check "… by name" bash -c "grep 'ui: duplicates folders' '$LOG' | tail -1 | grep -q 'folders .|sub|sub/deeper\$'"
tw_shot 03-in-folder
k Down Down Down Return
tw_check "Keep In Folder: the group without a copy there stays unmarked" \
  wait_rows "*big.bin|*sub/big copy.bin|sub/deeper/big again.bin ; note.txt|sub/note.txt"
tw_check "… and says so" bash -c "grep -q 'ui: duplicates rule folder=sub/deeper kept-none=1' '$LOG'"
tw_shot 04-rule-hint

# --- the keyboard: Tab, Space, Insert, Enter --------------------------------------
left_panel
before=$(count "ui: duplicates focus=list")
k Tab
tw_check "Tab in the files moves into the list" wait_more "ui: duplicates focus=list" "$before"
before=$(count "ui: duplicates refused")
k Down Down space
tw_check "the last unmarked file of a group cannot be marked" wait_more "ui: duplicates refused sub/deeper/big again.bin" "$before"
k Down Down Insert
tw_check "Insert marks and goes down" wait_rows "*big.bin|*sub/big copy.bin|sub/deeper/big again.bin ; *note.txt|sub/note.txt"
k space
tw_check "… and the last copy stays unmarked there too" wait_more "ui: duplicates refused sub/note.txt" "$before"
tw_shot 05-marked
before=$(count "ui: reveal folder=$D/sub current=note.txt")
k Return
tw_check "Enter shows the file in its folder" wait_more "ui: reveal folder=$D/sub current=note.txt" "$before"
before=$(count "ui: duplicates focus=list")
k Tab
tw_check "Tab goes back into the list" wait_more "ui: duplicates focus=list" "$before"

# --- the panel's file keys mean the list while it has the keyboard (review 10-8) ------
all=$(find "$D" | LC_ALL=C sort)
before=$(count 'popup tone=question heading="Move these 3 duplicates to the Trash?"')
k F8
tw_check "F8 asks about the marked copies" popup_open 'Move these 3 duplicates to the Trash?' "$before"
k Escape
before=$(count "ui: duplicates file key refused"); popups=$(count "ui: popup")
k F2 F5 F6 shift+F8 ctrl+c
tw_check "F2, F5, F6, Shift+F8 and Ctrl+C do nothing there" \
  test "$(count "ui: duplicates file key refused")" = $((before + 5)) -a "$(count "ui: popup")" = "$popups"
tw_check "… and no file of the panel went away" test "$(find "$D" | LC_ALL=C sort)" = "$all"

# --- Move Marked to Trash, then Undo ------------------------------------------------
before=$(count 'popup tone=question heading="Move these 3 duplicates to the Trash?"')
click_at "$(button trash)"
tw_check "Move Marked to Trash asks once" popup_open 'Move these 3 duplicates to the Trash?' "$before"
tw_shot 06-trash-question
before=$(count "ui: duplicates gone")
k Return
tw_check "the groups shrink after the Trash" wait_more "ui: duplicates gone 3 groups=0" "$before" 60
tw_check "the marked files are in the Trash" bash -c "[ ! -e '$D/big.bin' ] && [ ! -e '$D/sub/big copy.bin' ] && [ ! -e '$D/note.txt' ] && [ \$(ls '$XDG_DATA_HOME/Trash/files' | wc -l) -eq 3 ]"
tw_check "one copy of each stays" bash -c "[ -e '$D/sub/deeper/big again.bin' ] && [ -e '$D/sub/note.txt' ]"
sleep 0.5
tw_shot 07-after-trash
left_panel
k ctrl+z
k BackSpace   # Enter above showed note.txt in sub: back to Dupes
for _ in $(seq 1 40); do [ -e "$D/big.bin" ] && [ -e "$D/sub/big copy.bin" ] && [ -e "$D/note.txt" ] && break; sleep 0.25; done
tw_check "Ctrl+Z brings them back" bash -c "[ -e '$D/big.bin' ] && [ -e '$D/sub/big copy.bin' ] && [ -e '$D/note.txt' ]"

# --- a file changed after the search is left out -----------------------------------
before=$(count "ui: duplicates done")
click_at "$(button again)"
tw_check "Find Again finds them again" wait_more "ui: duplicates done groups=2" "$before" 60
sleep 0.5
click_at "$(button shortest)"
wait_rows "big.bin|*sub/big copy.bin|*sub/deeper/big again.bin ; note.txt|*sub/note.txt" >/dev/null
printf 'x' >> "$D/sub/big copy.bin"
before=$(count 'popup tone=question heading="Move these 2 duplicates to the Trash?"')
click_at "$(button trash)"
tw_check "a file changed since the search is left out" popup_open 'Move these 2 duplicates to the Trash?' "$before"
tw_check "… and said" bash -c "grep -q 'ui: duplicates trash ask 2 left-out=1' '$LOG'"
before=$(count "ui: duplicates trash cancelled")
k Escape
tw_check "Cancel moves nothing" bash -c "sleep 0.5; [ -e '$D/sub/deeper/big again.bin' ] && [ -e '$D/sub/note.txt' ] && grep -q 'ui: duplicates trash cancelled' '$LOG'"

# --- Esc closes; Quick View and Duplicates replace each other -------------------------
left_panel; k Tab
before=$(count "ui: duplicates closed")
k Escape
tw_check "Esc in the list closes Duplicates" wait_more "ui: duplicates closed" "$before"
left_panel
before=$(count "ui: duplicates done")
act "panero find duplicates"; sleep 0.5; toTop; k Return
wait_more "ui: duplicates done" "$before" 60
before=$(count "ui: duplicates closed")
left_panel; k ctrl+q
tw_check "Quick View replaces Duplicates" bash -c "for _ in \$(seq 1 20); do [ \$(grep -c 'ui: duplicates closed' '$LOG') -gt $before ] && grep -q 'quickview: opened' '$LOG' && exit 0; sleep 0.25; done; exit 1"
before=$(count "quickview: closed")
act "panero find duplicates"; sleep 0.5; toTop; k Return
tw_check "… and Duplicates replaces Quick View" wait_more "quickview: closed" "$before"
sleep 1
tw_shot 08-reopened
left_panel; k Tab; k Escape

# --- cloud folders --------------------------------------------------------------------
# the right panel shows the "cloud drive": the search is refused there
left_panel; k Tab
before=$(count "ui: duplicates refused cloud")
act "panero find duplicates"; sleep 0.5; toTop
tw_check "inside a cloud folder the search is refused" wait_more "ui: duplicates refused cloud" "$before"
tw_shot 09-cloud-refused
k Return
# Home: the mount and the local copies are left out, never read
left_panel; k BackSpace; sleep 1
before=$(count "ui: duplicates done")
act "panero find duplicates"; sleep 0.5; toTop; k Return
tw_check "Home is searched" wait_more "ui: duplicates done" "$before" 80
tw_check "… with the two cloud folders left out" bash -c "grep 'ui: duplicates done' '$LOG' | tail -1 | grep -q 'skipped=2 '"
rows=$(rows_now)
tw_check "… and none of their files listed" bash -c "! grep -Eq 'Cloud Offline|mounts' <<<\"\$1\" && grep -q 'Dupes/big.bin' <<<\"\$1\"" _ "$rows"
sleep 0.5
tw_shot 10-home

cp "$LOG" "$TW_ROOT/build/duplicates-test.log" 2>/dev/null
tw_finish
