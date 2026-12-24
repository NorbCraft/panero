#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: Find (FM-2, TOOLS-SPEC §5.2) in a private Xvfb session with a
# throwaway HOME (build/search-home). The desktop's index is not asked here
# (PANERO_SEARCH_NO_INDEX; dev/scripts/search-index-test.sh tests it):
# - Ctrl+F opens Find on top of the list; Enter searches the folder and its
#   subfolders; the results replace the list, with the Folder column;
# - Subfolders off searches only the folder; the chips (Type, Date, Size)
#   narrow it and run it again; with no words and no chip nothing runs;
# - Inside Documents finds a word in a file's text;
# - Esc returns to the folder; a folder in the results opens it and Back
#   shows the results again; Quick View shows a result; Delete moves a
#   result to the Trash and Ctrl+Z brings it back;
# - Compress packs the results with the folders they lie in;
# - a middle click on a folder in the results opens it in a new tab;
# - each panel has its own results; a cloud folder is not searched;
# - the toolbar's search (action "find") opens Find too.
#   dev/scripts/gui-search-test.sh   (pictures: build/search-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup search
export PANERO_UI_TRACE=1 PANERO_QUICKVIEW_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
export PANERO_SEARCH_NO_INDEX=1
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Look&Feel" --key "Show Hidden" false
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Search" --key "Subfolders" true
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Search" --key "Inside Documents" false

F="$TW_HOME/Find"
rm -rf "$F" "$TW_HOME/Cloud Offline" "$XDG_DATA_HOME/Trash" "$XDG_DATA_HOME/panero/virtualfilesystem.db"
mkdir -p "$F/Notes" "$F/Photos" "$F/Big" "$F/Holiday Pictures" "$F/a/b/c" "$F/.hidden"
printf 'Beach trip in 2025.\nBring sun cream.\n' > "$F/Notes/holiday-plan.txt"
printf '# Apple pie\n' > "$F/Notes/recipe.md"
head -c 2000 /dev/zero > "$F/Photos/holiday 2025.jpg"
head -c 500 /dev/zero > "$F/Photos/old.png"
touch -d '2020-05-01 12:00' "$F/Photos/old.png"
head -c 11534336 /dev/zero > "$F/Big/movie.mp4"   # 11 MiB: over 10 MB
printf 'deep\n' > "$F/a/b/c/holiday-deep.txt"
printf 'old\n' > "$F/.hidden/holiday-old.txt"   # hidden: not found while the panel hides them
mkdir -p "$TW_HOME/Cloud Offline/TestDrive"
printf 'far\n' > "$TW_HOME/Cloud Offline/TestDrive/holiday.txt"

tw_start --left="$F" --right="$TW_HOME"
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
popup_open() { # heading start, before-count
  wait_more "ui: popup tone=.*heading=\"$1" "$2" && { sleep 0.4; toTop; }
}
done_line() { lastline "ui: search done" | sed 's/^.*ui: search done //'; }
search() { # expected "found=N" (and more of the done line); runs what the keys before started
  local before=$1 want=$2
  wait_more "ui: search done" "$before" 60 || return 1
  done_line | grep -q -- "$want" || { echo "      done: $(done_line)"; return 1; }
}
results() { # the files the panel read for its results (the virtual folder's list), sorted
  local db; db=$(find "$XDG_DATA_HOME" -name virtualfilesystem.db 2>/dev/null | head -1)
  [ -n "$db" ] || return 0
  kreadconfig5 --file "$db" --group virt_db --key "Item_$1" | tr ',' '\n' | sed "s|^file://$TW_HOME/||" | grep -v '^$' | LC_ALL=C sort | paste -sd'|'
}
guard() { # stops the test when a panel left the test's HOME (keys went where they should not)
  if grep -E 'ui: panel (left|right) shows file://' "$LOG" | grep -v "shows file://$TW_HOME[/ ]" | grep -q .; then
    tw_check "the panels stayed in the test's HOME" false
    cp "$LOG" "$TW_ROOT/build/search-test.log" 2>/dev/null
    tw_finish; exit 1
  fi
}
wait_results() { # name expected
  for _ in $(seq 1 30); do [ "$(results "$1")" = "$2" ] && return 0; sleep 0.3; done
  echo "      results: $(results "$1")"; return 1
}

FOUR="Find/Holiday Pictures|Find/Notes/holiday-plan.txt|Find/Photos/holiday 2025.jpg|Find/a/b/c/holiday-deep.txt"

# --- Ctrl+F: Find in the folder and its subfolders -------------------------------------
left_panel
before=$(count "ui: search opened folder=Find")
k ctrl+f
tw_check "Ctrl+F opens Find" wait_more "ui: search opened folder=Find" "$before"
tw_check "… it says what Enter will search" grep -q "ui: search status Enter searches Find and its subfolders" "$LOG"
xdotool type --delay 60 "holiday"; sleep 0.4
before=$(count "ui: search done")
k Return
tw_check "Enter searches the folder and its subfolders" search "$before" "found=4 .*stopped=0 capped=0 index=0"
tw_check "… the results replace the list" wait_more "ui: panel left shows virt:" 0
tw_check "… the four found (hidden files not, as the panel hides them)" wait_results "Search Results" "$FOUR"
tw_check "… the status counts them" wait_more "ui: search status Search results in Find · 4 found" 0
tw_check "… the Folder column is shown" bash -c "for _ in \$(seq 1 20); do lastline() { grep -- \"\$1\" '$LOG' | tail -1; }; grep 'ui: column places' '$LOG' | tail -3 | grep -q ' Folder=' && exit 0; sleep 0.25; done; exit 1"
sleep 0.8
tw_shot 01-results

guard
# --- Subfolders off, the chips ------------------------------------------------------
k ctrl+f                      # back in the field
before=$(count "ui: search done")
k Tab space                   # Subfolders off: runs again
tw_check "Subfolders off searches only the folder" search "$before" "found=1 "
tw_check "… the folder whose name matches" wait_results "Search Results" "Find/Holiday Pictures"
before=$(count "ui: search done")
k space                       # Subfolders on again
tw_check "Subfolders on again" search "$before" "found=4 "
before=$(count "ui: search done")
k Tab Tab space               # the Type chip's menu
tw_check "the Type chip opens its menu" wait_more "ui: search menu type" 0
sleep 0.4; toTop
k Down Return                 # Photos
tw_check "Type Photos finds only the photo" search "$before" "found=1 "
tw_check "… the photo" wait_results "Search Results" "Find/Photos/holiday 2025.jpg"
sleep 0.6
tw_shot 02-photos
before=$(count "ui: search done")
k space; sleep 0.4; toTop; k Up Return   # Any Type again
tw_check "Any Type again" search "$before" "found=4 "

guard
# no words: the chips alone
k ctrl+f; k ctrl+a BackSpace
before=$(count "ui: search done")
k Tab Tab Tab Tab space; sleep 0.4; toTop
k Down Down Down Down Return             # Date › This Year (Any Time, Today, This Week, This Month, This Year)
tw_check "Date This Year, no words: every file changed this year" search "$before" "found=5 "
tw_check "… not the old photo" wait_results "Search Results" "Find/Big/movie.mp4|Find/Notes/holiday-plan.txt|Find/Notes/recipe.md|Find/Photos/holiday 2025.jpg|Find/a/b/c/holiday-deep.txt"
before=$(count "ui: search done")
k Tab space; sleep 0.4; toTop
k Down Return                            # Size › Over 10 MB
tw_check "Size Over 10 MB finds the big file" search "$before" "found=1 "
tw_check "… the movie" wait_results "Search Results" "Find/Big/movie.mp4"
before=$(count "ui: search refused empty")
k space; sleep 0.4; toTop; k Up Return   # Any Size
k shift+Tab space; sleep 0.4; toTop; k Up Up Up Up Return   # Any Time
tw_check "no words and no chip: nothing runs, a hint says why" wait_more "ui: search refused empty" "$before"
tw_check "… the hint" wait_more "ui: search status .*Type a name or choose a type, a date or a size." 0

guard
# --- Inside Documents ----------------------------------------------------------------------
k ctrl+f; xdotool type --delay 60 "apple"; sleep 0.3
before=$(count "ui: search done")
k Return
tw_check "a word only in a file's text: nothing found by name" search "$before" "found=0 "
tw_check "… the status says so" wait_more "ui: search status Nothing found in Find" 0
before=$(count "ui: search done")
k Tab Tab space               # Inside Documents on
tw_check "Inside Documents finds the file with the word in its text" search "$before" "found=1 .*index=0"
tw_check "… the recipe" wait_results "Search Results" "Find/Notes/recipe.md"
tw_check "… the text files were read" bash -c "done_line() { grep 'ui: search done' '$LOG' | tail -1; }; done_line | grep -Eq 'read=[3-9]'"
sleep 0.6
tw_shot 03-inside
k space                       # Inside Documents off again (runs again)
sleep 1

guard
# --- Esc returns to the folder ------------------------------------------------------------
k ctrl+f
before=$(count "ui: search closed back=1")
k Escape
tw_check "Esc closes Find and returns to the folder" wait_more "ui: search closed back=1" "$before"
tw_check "… the panel shows the folder again" wait_more "ui: panel left shows file://$F ok=1" 0

guard
# --- using the results: Quick View, a folder, Back, Delete and Undo -----------------------
left_panel
k ctrl+f; xdotool type --delay 60 "holiday"; sleep 0.3
before=$(count "ui: search done")
k Return
search "$before" "found=4 " >/dev/null
k Down; k End                  # the last row: holiday-plan.txt
before=$(count "quickview: load item=")
k ctrl+q
tw_check "Quick View shows a result" bash -c "for _ in \$(seq 1 30); do grep 'quickview: load item=' '$LOG' | tail -1 | grep -q 'holiday-plan.txt' && exit 0; sleep 0.25; done; exit 1"
sleep 1
tw_shot 04-quickview
k ctrl+q; sleep 0.6
left_panel; k End
before=$(count "ui: popup tone=")
trash_before=$(ls "$XDG_DATA_HOME/Trash/files" 2>/dev/null | wc -l)
# Delete only while the panel shows the results (never a file outside the test's folder)
lastline "ui: panel left shows" | grep -q "shows virt:" && k Delete
if wait_more "ui: popup tone=" "$before" 8; then sleep 0.4; toTop; tw_shot 05-delete-question; k Return; fi
tw_check "Delete moves the result to the Trash" bash -c "for _ in \$(seq 1 30); do [ ! -e '$F/Notes/holiday-plan.txt' ] && [ \$(ls '$XDG_DATA_HOME/Trash/files' 2>/dev/null | wc -l) -gt $trash_before ] && exit 0; sleep 0.25; done; exit 1"
tw_check "… the results lose it" wait_results "Search Results" "Find/Holiday Pictures|Find/Photos/holiday 2025.jpg|Find/a/b/c/holiday-deep.txt"
left_panel; k ctrl+z
tw_check "Ctrl+Z brings it back" bash -c "for _ in \$(seq 1 30); do [ -e '$F/Notes/holiday-plan.txt' ] && exit 0; sleep 0.25; done; exit 1"
left_panel; k Home Down        # the first row after "..": the folder
before=$(count "ui: search left")
k Return
tw_check "Enter on a folder in the results opens it, Find closes" wait_more "ui: search left" "$before"
tw_check "… the folder" wait_more "ui: panel left shows file://$F/Holiday Pictures ok=1" 0
before=$(count "ui: panel left shows virt:")
k alt+Left
tw_check "Back shows the results again" wait_more "ui: panel left shows virt:" "$before"
sleep 0.6
tw_shot 06-back
# Compress what was found: it lies in several folders, the archive keeps them (review 1-13)
left_panel; k ctrl+a; before=$(count "ui: popup tone=")
k alt+shift+p
if wait_more "ui: popup tone=" "$before" 12; then sleep 0.4; toTop; k ctrl+a; xdotool type --delay 40 found; tw_shot 07-compress; k Return; fi
tw_check "Compress in the results packs what was found" bash -c "for _ in \$(seq 1 40); do [ -s '$TW_HOME/found.zip' ] && exit 0; sleep 0.25; done; exit 1"
tw_check "… with the folders it lies in" bash -c \
  "list=\$(unzip -Z1 '$TW_HOME/found.zip' 2>/dev/null); for f in 'Holiday Pictures/' 'Photos/holiday 2025.jpg' a/b/c/holiday-deep.txt; do grep -qxF \"\$f\" <<< \"\$list\" || exit 1; done"
left_panel; act "unselect all"
# a middle click on the folder in the results: a tab with that folder (review 8-8)
hy=$(grep "ui: columns view" "$LOG" | tail -1 | sed -n 's/.* y=\([0-9]*\).*/\1/p')
before=$(count "ui: panel left shows file://$F/Holiday Pictures ok=1"); virt=$(count "ui: panel left shows virt:")
xdotool mousemove $((W_X + 320)) $((${hy:-0} + 66)); sleep 0.2; xdotool click 2
tw_check "A middle click on a folder in the results opens it in a new tab" \
  wait_more "ui: panel left shows file://$F/Holiday Pictures ok=1" "$before"
sleep 0.6; tw_shot 06b-middle
k ctrl+w; wait_more "ui: panel left shows virt:" "$virt" 8; left_panel

# --- the Name column grows past the panel, to read long names (owner, p30-dev1) ---------------
leftcols() { grep "ui: columns view" "$LOG" | awk -v mid=$((W_X + W_WIDTH / 2)) '{split($4, a, "="); if (a[2] < mid) l = $0} END {print l}'; }
field() { sed -n "s/.* $1=\([0-9-]*\).*/\1/p"; }
c0=$(leftcols); hx=$(field x <<<"$c0"); hy=$(field y <<<"$c0"); n0=$(field name <<<"$c0")
if [ -n "$hx" ] && [ -n "$n0" ]; then
  ex=$((hx + n0 - 1)); ey=$((hy + 10))
  xdotool mousemove "$ex" "$ey"; sleep 0.3; xdotool mousedown 1; sleep 0.2
  for s in $(seq 1 40); do xdotool mousemove $((ex + s * 10)) "$ey"; sleep 0.05; done
  xdotool mouseup 1; sleep 1
fi
c1=$(leftcols)
echo "      before: $c0"; echo "      after:  $c1"
# only the room its longest name needs (owner, 0.12.0~dev.1: "not overly dimensioned"): these
# names are short, so the drag to the right end must not push the other columns out
tw_check "the Name column can be widened, not further than its longest name" \
  bash -c "[ '$(field name <<<"$c1")' -ge '${n0:-99999}' ] && [ '$(field sum <<<"$c1")' = '$(field width <<<"$c1")' ]"
tw_shot 06b-name-wide

guard
# --- each panel its own results; a cloud folder is not searched ---------------------------
left_panel; k Tab               # the right panel: Home
before=$(count "ui: search opened folder=Home")
k ctrl+f
tw_check "Find in the other panel" wait_more "ui: search opened folder=Home" "$before"
xdotool type --delay 60 "holiday"; sleep 0.3
before=$(count "ui: search done")
k Return
tw_check "the search from Home skips the cloud folder" search "$before" "found=4 .*skipped=1"
tw_check "… its own results" wait_more "ui: panel right shows virt:" 0
tw_check "… in its own results folder" wait_results "Search Results 2" "$FOUR"
tw_check "… the other panel's results stay" bash -c "[ \"\$(kreadconfig5 --file \"\$(find '$XDG_DATA_HOME' -name virtualfilesystem.db | head -1)\" --group virt_db --key 'Item_Search Results' | tr ',' '\n' | grep -ci holiday)\" -ge 3 ]"
tw_check "… the status names the cloud folder not searched" wait_more "ui: search status Search results in Home · 4 found · 1 cloud folder not searched" 0
sleep 0.6
tw_shot 07-other-panel
k Escape
tw_check "Esc returns the other panel to Home" wait_more "ui: panel right shows file://$TW_HOME ok=1" 0

guard
# --- the toolbar's search opens Find --------------------------------------------------
left_panel; k BackSpace; sleep 0.6
before=$(count "ui: search opened")
act "find"
tw_check "the toolbar's search (find) opens Find" wait_more "ui: search opened" "$before"
k Escape

# --- the keys of the field change the text, never the files (review 8-1) -----------------
trashed() { ls "$XDG_DATA_HOME/Trash/files" 2>/dev/null | wc -l; }
words() { lastline "ui: search started" | sed 's/^.*words="\(.*\)" subfolders=.*$/\1/'; }
mkdir -p "$F/Keys/sub"; for n in 1 2 3; do echo $n > "$F/Keys/sub/report $n.txt"; done; echo x > "$F/Keys/first.txt"
left_panel; k ctrl+l; k ctrl+a; xdotool type --delay 30 "$F/Keys"; k Return
wait_more "ui: panel left shows file://$F/Keys ok=1" 0; sleep 0.6
left_panel; k End; trash_before=$(trashed)
k ctrl+f; xdotool type --delay 60 "xreport"; k Home Delete; sleep 0.8
tw_check "Del in the Find field takes no file" test "$(trashed)" = "$trash_before" -a -e "$F/Keys/first.txt"
before=$(count "ui: search done")
k Return
tw_check "… but the letter after the cursor" search "$before" "found=3 "
tw_check "… the word is report" test "$(words)" = report
before=$(count "ui: search done")
k ctrl+a Delete; sleep 1
tw_shot 08-cleared
tw_check "after a search, Ctrl+A and Del clear the field, not the results" \
  test "$(trashed)" = "$trash_before" -a "$(ls "$F/Keys/sub" | wc -l)" = 3
xdotool type --delay 60 'fir`'; k Insert BackSpace Return
tw_check "… a new word can be typed at once, \` and Insert included" search "$before" "found=1 "
tw_check "… the word is fir" test "$(words)" = fir
k Down; before=$(count "ui: search left"); k Return
tw_check "Down goes into the results" wait_more "ui: panel left shows virt:" 0
k Escape
left_panel; k ctrl+l; k ctrl+a; xdotool type --delay 30 "$F/Keys"; k Return; sleep 1
left_panel; k Home; xdotool type --delay 60 "first"; sleep 0.4; k Left Left Delete; sleep 0.8
tw_check "Del in the quick search takes no file either" test "$(trashed)" = "$trash_before" -a -e "$F/Keys/first.txt"
k Escape

cp "$LOG" "$TW_ROOT/build/search-test.log" 2>/dev/null
tw_finish
