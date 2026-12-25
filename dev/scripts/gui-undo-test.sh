#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: a copy or move does what its pop-up says, and Ctrl+Z takes the last
# operation back, not another one (review 1-5 to 1-8, 1-15; D-070 Q3).
#
#   newfolder  F5 and F6 into a folder that is typed and not there yet; Ctrl+Z removes it again
#   undo       Ctrl+Z after Multi-Rename; "moved to the Trash · Undo"; a question for items of
#              several folders; a refused undo stays the next one
#   stop       after a crash: Continue keeps an edited copy, goes on in the folder with the new
#              name; quitting stops all of three operations
#
#   dev/scripts/gui-undo-test.sh newfolder|undo|stop     (pictures: build/undo-*-shots)
set -uo pipefail
source "$(dirname "$0")/lib/files-window-test.sh"
PART=${1:-undo}
fw_setup "undo-$PART"
is() { [ "$(cd "$1" && find . -mindepth 1 | LC_ALL=C sort | tr '\n' ' ')" = "$2" ] || { echo "NOTE  $1 has: $(cd "$1" && find . -mindepth 1 | sort | tr '\n' ' ')"; false; }; }
within() { until_ok 60 is "$@" || is "$@"; } # folder "./a ./b " (6 s)
into() { # key, folder: marks everything, copies or moves it there
  keys Home ctrl+a "$1"; pop "$2" || return 1; keys ctrl+a; ty "$3"; sleep 0.3; }
undo() { mark; keys ctrl+z; }

if [ "$PART" = newfolder ]; then
  mkdir -p "$L/files" "$L/folders/A1" "$L/folders/A2" "$L/one/Pictures"
  echo a > "$L/files/a.txt"; echo b > "$L/files/b.txt"; echo 1 > "$L/folders/A1/1.txt"; echo 2 > "$L/folders/A2/2.txt"; echo p > "$L/one/Pictures/p.jpg"
  fw_start "$L/files"
  into F5 "Copy 2 items" "$R/deep/new"; tw_shot will-be-made; answer Return
  tw_check "two files are copied into the new folder" within "$R" "./deep ./deep/new ./deep/new/a.txt ./deep/new/b.txt "
  sleep 0.5; undo; pop "Undo: delete the 2 copies?"; tw_shot undo-question; answer alt+d
  tw_check "Ctrl+Z removes the copies and the folders made for them" within "$R" ""
  tw_check "… and nothing else" is "$L/files" "./a.txt ./b.txt "
  fw_stop; fw_start "$L/folders"
  into F6 "Move 2 items" "$R/new2"; answer Return
  tw_check "two folders are moved into it as two folders" within "$R" "./new2 ./new2/A1 ./new2/A1/1.txt ./new2/A2 ./new2/A2/2.txt "
  sleep 0.5; undo
  tw_check "Ctrl+Z brings them back and removes the folder" within "$R" ""
  tw_check "… with what is in them" is "$L/folders" "./A1 ./A1/1.txt ./A2 ./A2/2.txt "
  fw_stop; fw_start "$L/one"
  into F5 "Copy “Pictures”" "$R/album"; answer Return
  tw_check "one folder goes into the new folder" within "$R" "./album ./album/Pictures ./album/Pictures/p.jpg "
  chmod 500 "$R"; into F5 "Copy “Pictures”" "$R/no/way"; answer Return
  tw_check "a folder that cannot be made is said" pop "cannot make the folder"
  tw_shot cannot-make; answer Return; chmod 700 "$R"

elif [ "$PART" = undo ]; then
  export PANERO_SEARCH_NO_INDEX=1; kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Search" --key "Subfolders" true
  mkdir -p "$L/sub"; for f in moveme xa xb; do echo "$f" > "$L/$f.txt"; done; echo a > "$L/sub/find-a.dat"; echo b > "$L/find-b.dat"
  fw_start
  sel moveme; keys F6; pop "Move “"; answer Return
  tw_check "a file is moved" until_ok 60 test -f "$R/moveme.txt"
  sel xa; keys Insert Insert ctrl+m; sleep 1.5; "$TW_ROOT/dev/scripts/xfocus-top.sh" "Multi-Rename"; sleep 0.3
  ty "[N]-new"; sleep 0.4; keys Return
  tw_check "Multi-Rename renames two" until_ok 60 test -f "$L/xa-new.txt" -a -f "$L/xb-new.txt"
  sleep 0.8; keys Escape; sleep 0.5; fw_left; undo
  tw_check "Ctrl+Z gives the old names back" until_ok 60 test -f "$L/xa.txt" -a -f "$L/xb.txt" -a ! -e "$L/xa-new.txt"
  tw_check "… and says so" settle 'ui: undo notice "Undone: Multi-Rename of 2 Items"' 30
  tw_check "… and leaves the move before it alone" test -f "$R/moveme.txt" -a ! -e "$L/moveme.txt"
  sleep 0.5; undo
  tw_check "the next Ctrl+Z takes the move back" until_ok 60 test -f "$L/moveme.txt" -a ! -e "$R/moveme.txt"
  tw_check "… and says so" settle 'ui: undo notice "Undone: Move"' 30
  # the Trash says what it did
  sleep 0.5; mark; sel xa; keys Insert Insert F8
  tw_check "two files go to the Trash without a question" until_ok 60 test ! -e "$L/xa.txt" -a ! -e "$L/xb.txt"
  tw_check "… and the window says so" settle 'ui: trash notice "2 items moved to the Trash"'
  sleep 0.4; tw_shot trash-notice
  at=$(since 'ui: notice button' | tail -1 | grep -o '[0-9]*,[0-9]*$'); mark; xdotool mousemove "${at%,*}" "${at#*,}" click 1
  tw_check "Undo in the message brings them back" until_ok 60 test -f "$L/xa.txt" -a -f "$L/xb.txt"
  tw_check "… and the message says that (owner, 0.5.0~rc.1)" settle 'ui: undo notice "2 items restored from the Trash"' 30
  sleep 0.4; tw_shot undo-notice
  # who does not want to wait closes it (owner, 0.12.0~dev.3)
  sleep 1; fw_left; mark; sel xb; keys F8; settle 'ui: trash notice "'; sleep 0.4; tw_shot notice-close
  at=$(since 'ui: notice close at' | tail -1 | grep -o '[0-9]*,[0-9]*$'); xdotool mousemove "${at%,*}" "${at#*,}" click 1
  tw_check "the × closes the message" settle 'ui: notice gone' 8
  tw_check "… and undoes nothing" test ! -e "$L/xb.txt"
  sleep 0.5; undo; until_ok 60 test -f "$L/xb.txt"
  tw_check "Ctrl+Z says it too" settle 'ui: undo notice "“xb.txt” restored from the Trash"' 30
  # refused: the copy stays, and stays the next step
  sleep 1.5; fw_left; sel xa; keys F5; pop "Copy “"; answer Return; until_ok 60 test -f "$R/xa.txt"; sleep 0.5
  undo; pop "Undo: delete the copy?"; answer Escape; sleep 0.4
  tw_check "a refused undo changes nothing" test -f "$R/xa.txt"
  tw_check "… and does not say it worked" bash -c "! tail -n 40 '$TW_LOG' | grep -aq 'ui: undo notice \"Undone: Copy'"
  undo; pop "Undo: delete the copy?" && answer alt+d
  tw_check "… and is asked again, not the step before it" until_ok 60 test ! -e "$R/xa.txt"
  tw_check "… which stays as it is" test -f "$L/xa.txt" -a -f "$L/moveme.txt"
  # an undo that fails says why, and not that it worked
  sleep 0.5; fw_left; sel xa; keys F8; until_ok 60 test ! -e "$L/xa.txt"; sleep 0.5; chmod 500 "$L"; undo; sleep 2; tw_shot undo-failed
  tw_check "a file that cannot come back stays in the Trash" test ! -e "$L/xa.txt" -a -n "$(ls "$XDG_DATA_HOME/Trash/files" | grep '^xa')"
  tw_check "… and no message says it was restored" bash -c "! tail -n +$((FW_SEEN + 1)) '$TW_LOG' | grep -aq 'ui: undo notice'"
  chmod 700 "$L"; keys Escape; sleep 0.5
  # results of a search: from several folders
  fw_left; mark; keys ctrl+f; settle "ui: search opened"; ty "find-"; sleep 0.4; keys Return
  tw_check "Find lists the two" settle "ui: search done .*found=2" 100
  settle "ui: panel left shows virt:"; sleep 0.8; tw_shot found; fw_left; mark; keys ctrl+a F8
  tw_check "items of two folders: the Trash asks first" pop "Move these 2 items to the Trash?"
  tw_check "… and its button says so" settle 'heading="Move these 2 items to the Trash\?" buttons=\[Cancel\|Move to Trash\*\]' 5
  tw_shot several-folders; answer Escape
  tw_check "… Cancel moves nothing" test -f "$L/sub/find-a.dat" -a -f "$L/find-b.dat"

elif [ "$PART" = stop ]; then
  J="$XDG_STATE_HOME/panero/operations.jsonl"; mkdir -p "$(dirname "$J")" "$L/Fotos"
  now() { date -u +%Y-%m-%dT%H:%M:%SZ; }
  begun() { printf '{"id":"%s","event":"begin","type":"copy","sources":["file://%s"],"destination":"file://%s","time":"%s"}\n' "$1" "$2" "$3" "$(now)" >> "$J"; }
  seq 1 30000 > "$L/report.txt"; seq 1 2000 > "$R/report.txt"; echo "written after the crash" >> "$R/report.txt"; cp "$R/report.txt" "$TW_HOME/mine"
  begun one "$L/report.txt" "$R/report.txt"
  for i in 1 2 3; do echo "$i" > "$L/Fotos/$i.jpg"; done; mkdir -p "$R/Fotos 2025"; cp "$L/Fotos/1.jpg" "$R/Fotos 2025/"
  begun two "$L/Fotos" "$R/Fotos 2025"
  export PANERO_DEV_ACTIVITY=3000; fw_start; unset PANERO_DEV_ACTIVITY
  FW_SEEN=0; settle "ui: activity flyout interrupted-show at" 100; sleep 0.5
  at=$(grep -a 'ui: activity flyout interrupted-show at' "$TW_LOG" | tail -1 | grep -o '[0-9]*,[0-9]*$'); mark; xdotool mousemove "${at%,*}" "${at#*,}" click 1
  pop "A copy to report.txt was interrupted"; tw_shot interrupted; answer Return
  pop "A copy to Fotos 2025 was interrupted"; answer Return
  tw_check "Continue goes on in the folder with the new name" until_ok 80 test -f "$R/Fotos 2025/3.jpg"
  sleep 0.5; tw_check "… and makes no second one inside" test ! -e "$R/Fotos 2025/Fotos"
  tw_check "a copy that was edited after the crash stays as it is" cmp -s "$R/report.txt" "$TW_HOME/mine"
  fw_stop
  # three operations, held in the middle; then Quit
  rm -rf "$R"/* "$L"/*; python3 -I - "$L" <<'P'
import os, sys
for d in "abc":
    p = os.path.join(sys.argv[1], "dir-" + d); os.makedirs(p)
    for i in range(12000): open(os.path.join(p, "f%05d" % i), "wb").write(b"x" * 1500)
P
  hold() { for p in $(pgrep -x kioslave5); do tr '\0' '\n' < "/proc/$p/environ" 2>/dev/null | grep -qx "HOME=$TW_HOME" && kill "-$1" "$p"; done; }
  fw_start
  for d in a b c; do sel "dir-$d"; keys F5; pop "dir-$d"; answer Return; sleep 0.2; hold STOP; done
  act F10_Quit
  tw_check "Quit asks in Panero's pop-up and names the operations" pop "3 operations are not finished"
  tw_shot quit; keys "${QUIT_KEY:-alt+q}"; sleep 0.5; hold CONT
  tw_check "Stop and Quit ends Panero" tw_wait_exit "$TW_PID" 15
  n=$(ls "$R"/dir-*/ 2>/dev/null | wc -l); sleep 1.5
  tw_check "… and all three operations stop" test "$(ls "$R"/dir-*/ 2>/dev/null | wc -l)" = "$n" -a "$n" -lt 36000
  tw_check "… each written down as ended" test "$(grep -c '"event":"end"' "$J")" -ge 3
  hold CONT; rm -rf "$L"/dir-* "$R"/dir-*
fi
tw_finish
