#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: Synchronize Folders does what it shows and says what it did not do
# (review 1-23, 1-24).
#
#   errors   a file that cannot be read: Retry copies it, Skip lists it at the end, Stop ends
#            the run; files with a space at the end, "#" and "%" in the name
#   delete   Asymmetric: deletions go to the Trash and come back with Ctrl+Z; a file that
#            changed after the comparison stays, with its folder
#
#   replace  Confirm overwrites: "the same for the others" holds for the questions that wait, too
#
#   slow     a drive that takes 0.15 s for each look (a cloud drive, a server): the window never
#            waits for it, neither for the folders nor for the contents nor for the copies' dates (1-25)
#
#   dev/scripts/gui-synchronize-test.sh errors|delete|replace|slow     (pictures: build/synchronize-*-shots)
set -uo pipefail
source "$(dirname "$0")/lib/files-window-test.sh"
PART=${1:-errors}
fw_setup "synchronize-$PART"
C="$XDG_CONFIG_HOME/panerorc"
[ "$PART" = delete ] && kwriteconfig5 --file "$C" --group Synchronize --key Asymmetric true

[ "$PART" = replace ] && kwriteconfig5 --file "$C" --group Synchronize --key "Confirm overwrites" true
[ "$PART" = slow ] && kwriteconfig5 --file "$C" --group Synchronize --key "Compare By Content" true

compare() { # opens the window and compares
  mark; keys ctrl+y; S=$(tw_wait_window 'Synchronize Folders' 8); xdotool windowfocus "$S"; settle "ui: synchronize buttons" 30
  button compare; sleep 1.2; tw_shot "$1-compared"
}
button() { # compare or go (Synchronize), where the window says it is
  local at; at=$(grep -a "ui: synchronize buttons" "$TW_LOG" | tail -1 | grep -o " $1=[0-9,]*" | cut -d= -f2); xdotool mousemove "${at%,*}" "${at#*,}" click 1
}
begin() { # Synchronize, then Start
  button go; sleep 0.8; tw_shot "$1-start"; "$TW_ROOT/dev/scripts/xfocus-top.sh"; mark; keys alt+s
}
closed() { [ -z "$(xdotool search --onlyvisible --name '^Synchronize')" ]; }

if [ "$PART" = errors ]; then
  echo 1 > "$R/one.txt"; echo 2 > "$R/two.txt"; echo 3 > "$R/a#b 100%25.txt"
  echo "with a space" > "$R/notes.txt "; echo "the other one" > "$L/notes.txt"; cp -p "$L/notes.txt" "$R/"
  chmod 000 "$R/one.txt"
  fw_start; compare 1; begin 1
  tw_check "a file that cannot be read: Panero asks" pop "Something could not be copied"
  tw_shot 1-question; chmod 644 "$R/one.txt"; answer alt+r
  tw_check "Retry copies it" until_ok 40 test -f "$L/one.txt"
  tw_check "… and the windows close" until_ok 40 closed
  tw_check "names with # and % arrive as they are" cmp -s "$R/a#b 100%25.txt" "$L/a#b 100%25.txt"
  tw_check "a name with a space at the end is a file of its own" cmp -s "$R/notes.txt " "$L/notes.txt "
  tw_check "… and the one without it stays" test "$(cat "$L/notes.txt")" = "the other one"
  rm -f "$L/one.txt" "$L/two.txt"; chmod 000 "$R/one.txt"; sleep 0.5
  fw_left; compare 2; begin 2; pop "Something could not be copied"; answer alt+s
  tw_check "Skip: at the end the window names what was not done" pop "1 item was not synchronized"
  tw_shot 2-list; answer alt+a
  tw_check "… and compares again" test -n "$(xdotool search --onlyvisible --name '^Synchronize')"
  tw_check "… the others are copied" test -f "$L/two.txt"
  sleep 1; rm -f "$L/two.txt"; button 60; until_ok 30 closed; sleep 0.5
  fw_left; compare 3; begin 3; pop "Something could not be copied"; answer Escape
  tw_check "Stop ends the run" pop "Synchronizing was stopped"
  tw_shot 3-stopped; answer Escape
  chmod 644 "$R/one.txt"

elif [ "$PART" = delete ]; then
  mkdir -p "$L/old/deep" "$L/mine"; echo a > "$L/old/deep/a.txt"; echo b > "$L/b.txt"; echo c > "$L/mine/c.txt"; echo d > "$L/mine/d.txt"
  echo same > "$L/keep.txt"; cp -p "$L/keep.txt" "$R/"
  echo "old version" > "$L/both.txt"; touch -d '2024-01-01 10:00' "$L/both.txt"; echo "the new version" > "$R/both.txt"
  echo "old version" > "$L/other.txt"; touch -d '2024-01-01 10:00' "$L/other.txt"; echo "the new version" > "$R/other.txt"
  mkdir -p "$L/later/sub"; echo x > "$L/later/x.txt"; echo y > "$L/later/sub/y.txt"
  fw_start; compare 1
  echo "came after the comparison" > "$L/later/.new.txt"
  echo "written after the comparison" > "$L/mine/c.txt"; echo "written after the comparison" > "$L/both.txt"
  begin 1
  tw_check "what changed after the comparison is named" pop "3 items were not synchronized"
  tw_shot 1-list; answer Escape
  tw_check "… and stays: a file that would be replaced" grep -q "after the comparison" "$L/both.txt"
  tw_check "… and one that would be deleted" grep -q "after the comparison" "$L/mine/c.txt"
  tw_check "the others are replaced" grep -q "the new version" "$L/other.txt"
  tw_check "… and deleted" test ! -e "$L/old" -a ! -e "$L/b.txt" -a ! -e "$L/mine/d.txt" -a -f "$L/keep.txt"
  tw_check "a folder with something that was not in the list stays, with that" grep -q "after the comparison" "$L/later/.new.txt"
  tw_check "… what was in the list is in the Trash" test ! -e "$L/later/x.txt" -a ! -e "$L/later/sub" -a -f "$TRASH/x.txt" -a -f "$TRASH/sub/y.txt"
  tw_check "deleted files are in the Trash" test -f "$TRASH/old/deep/a.txt" -a -f "$TRASH/b.txt"
  button 60; until_ok 30 closed; sleep 0.8; fw_left; keys ctrl+z
  tw_check "Ctrl+Z brings them back" until_ok 60 test -f "$L/old/deep/a.txt" -a -f "$L/b.txt" -a -f "$L/mine/d.txt"

elif [ "$PART" = replace ]; then
  for i in 1 2 3 4 5 6 7 8; do for d in a b; do echo old > "$L/$d$i.txt"; touch -d '2024-01-01 10:00' "$L/$d$i.txt"; done; echo "new $i" > "$R/a$i.txt"; done
  fw_start; compare 1; begin 1
  tw_check "Confirm overwrites: Panero asks before it replaces a file" pop "Replace “a"
  tw_shot 1-question; sleep 1; answer alt+a alt+r # (sleep: by now the others wait, too)
  tw_check "Replace, the same for the others: all are replaced" until_ok 50 sh -c "grep -L new '$L'/a?.txt | grep -c . | grep -qx 0"
  tw_check "… without another question" test "$(grep -ac 'ui: ask exists answer' "$TW_LOG")" = 1
  tw_check "… and the windows close" until_ok 40 closed
  for i in 1 2 3 4 5 6 7 8; do echo "newer $i" > "$R/a$i.txt"; done; touch -d '+1 hour' "$R"/a?.txt; sleep 0.5
  fw_left; compare 2; begin 2; pop "Replace “a"; sleep 1; answer alt+a alt+k
  tw_check "Keep Both, the same for the others: all are there twice" until_ok 50 sh -c "cat '$L'/a*.txt | grep -c newer | grep -qx 8 && cat '$L'/a*.txt | grep -c 'new ' | grep -qx 8"
  tw_check "… without another question" test "$(grep -ac 'ui: ask exists answer' "$TW_LOG")" = 2

elif [ "$PART" = slow ]; then
  D=$(mktemp -d /tmp/panero-slow-sync.XXXXXX); R="$D/panero-slow/far"; mkdir -p "$L/sub/deep" "$R"
  for i in 1 2 3 4; do head -c 700000 /dev/urandom >"$L/sub/same$i"; done; echo one >"$L/sub/deep/x"; cp -a "$L/sub" "$R/"
  head -c 700000 /dev/urandom >"$L/sub/changed"; cp -p "$L/sub/changed" "$R/sub/"; printf Z | dd of="$R/sub/changed" bs=1 seek=690000 conv=notrunc 2>/dev/null
  touch -d '2024-05-05 10:00' "$R/sub/changed"; echo new >"$L/sub/deep/new"; touch -d '2024-01-01 10:00' "$L/sub/deep/new"
  lib=$(tw_shim slowstat); export LD_PRELOAD="$lib:$(tw_watch_shim)" PANERO_SLOWSTAT_MS=150 PANERO_SLOWSTAT_WHEN="$D/now" PANERO_SLOWSTAT_LOG="$D/waited"
  # (the panel looks at its own folder and at the icon of the row "sub", the comparison at what is
  # below it; without a free file watcher KDE would look at the folder again and again)
  waited() { local w; touch "$D/waited"; mv "$D/waited" "$D/waited.last"; w=$(grep "/sub/" "$D/waited.last" | grep -vc "/sub/\.directory$"); [ "${w:-0}" = 0 ] || { echo "  the window waited $w times: $(sort "$D/waited.last" | uniq -c | sort -rn | head -3 | tr "\n" " ")"; false; }; }
  fw_start; touch "$D/now"; compare 1
  tw_check "slow: compared, by content, too" settle "ui: synchronize compared equal=7 different=0 left=0 right=2 delete=0 stopped=0" 300
  tw_check "slow: … and the window never waited for the drive" waited
  begin 1; tw_check "slow: synchronized" settle "ui: synchronize finished left=0 right=2 removed=0 of=2 notdone=0" 300
  tw_check "slow: … the copy has its date" test "$(stat -c %Y "$R/sub/deep/new")" = "$(stat -c %Y "$L/sub/deep/new")"
  tw_check "slow: … and the window never waited" waited
  fw_stop; unset LD_PRELOAD; rm -rf "$D"
fi
tw_finish
