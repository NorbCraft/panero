#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: Panero's pop-ups for the file manager's questions (D-059, FM-11).
# - F7: New folder; a name that is here shows a problem and greys Create;
# - F5 with two panels: the Copy pop-up (the other panel's folder), Enter copies;
# - a file that is already there: Panero's pop-up; Enter is Keep Both ("a (1).txt"),
#   Replace replaces; a folder onto a folder is merged without asking;
# - a file that cannot be read: the warning pop-up; Enter skips it;
# - a folder typed into the Copy pop-up is used with one Enter, its completion list open;
# - Esc on the Copy pop-up copies nothing;
# - Extract asks with the folder pop-up and makes a new folder; Folder sizes, Split (and
#   its question about parts that are there), Connect, Compress, Checksums; a refused
#   Trash and Delete and "too large for the Trash" (D-060 B3); Mark by pattern.
#   dev/scripts/gui-popups-test.sh [light|dark]   (pictures: build/popups-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
THEME="${1:-light}"
tw_setup popups
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
if [ "$THEME" = dark ]; then
  printf '\n[Panero Appearance]\nTheme=2\n' >> "$XDG_CONFIG_HOME/panerorc"
fi

L="$TW_HOME/Data/L"; R="$TW_HOME/Data/R"
chmod -R u+w "$TW_HOME/Data" 2>/dev/null; rm -rf "$TW_HOME/Data"; mkdir -p "$L/sub" "$L/Existing" "$R/sub"
echo "new text" > "$L/a.txt"; echo "old" > "$R/a.txt"; touch -d '2026-01-01 10:00' "$R/a.txt"
echo "bee" > "$L/b.txt"
echo "secret" > "$L/locked.txt"; chmod 000 "$L/locked.txt"
mkdir -p "$L/ro"; echo kept > "$L/ro/f.dat"; chmod 555 "$L/ro"         # a refused delete (D-060 B3)
head -c 3000000 /dev/urandom > "$L/large.dat"                            # too large for the Trash (below)
mkdir -p "$XDG_DATA_HOME/Trash/files" "$XDG_DATA_HOME/Trash/info"
printf '[%s]\nUseSizeLimit=true\nPercent=0.0001\nLimitReachedAction=0\n' "$XDG_DATA_HOME/Trash" > "$XDG_CONFIG_HOME/ktrashrc"
echo x > "$L/sub/x.txt"; echo y > "$R/sub/y.txt"
head -c 2500000 /dev/urandom > "$L/big.bin"; echo p > "$L/parts.001"
mkdir -p "$L/pk"; head -c 300M /dev/urandom > "$L/pk/huge.bin"   # packing progress (D-060 C3)
printf '\n[Splitter]\nPart Size Choice=0\n' >> "$XDG_CONFIG_HOME/panerorc"
printf '\n[Panero Popups]\nConnect=true\n' >> "$XDG_CONFIG_HOME/panerorc"   # Connect opens with More options (the port field)
python3 -I -c "import zipfile,sys; z=zipfile.ZipFile(sys.argv[1],'w'); z.writestr('inside.txt','hi\n'); z.close()" "$L/arc.zip"

has() { grep -q -- "$1" "$TW_LOG"; }
popup() { # wait until a pop-up whose heading contains the text has opened (N-th time)
  local want="$1" n="${2:-1}" i
  for ((i = 0; i < 40; i++)); do
    [ "$(grep -c -- "ui: popup tone=.*heading=\"$want" "$TW_LOG")" -ge "$n" ] && break
    sleep 0.25
  done
  sleep 0.4
  "$TW_ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3
}
key() { xdotool key --delay 80 "$@"; sleep 0.4; }
# an action without a shortcut, by its name (in the background: a pop-up waits for its answer)
act() { gdbus call --session --dest io.github.norbcraft.panero --object-path /panero/MainWindow_1 \
        --method org.kde.KMainWindow.activateAction "$1" >/dev/null 2>&1 & sleep 1; }
toTop() { "$TW_ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3; }
# the cursor on an item of the left panel: Home, then type its name (quick search) and Esc
cursorTo() { toTop; xdotool mousemove "$((MX + 300))" "$((MY + 300))"; key Home; xdotool type --delay 60 "$1"; sleep 0.6; key Escape; }

# a sha256sum of a computer set to another language (review 1-21)
mkdir -p "$TW_HOME/bin"
printf '#!/bin/sh\ncase "${LC_ALL:-${LC_MESSAGES:-$LANG}}" in ""|C|C.*|en*) exec %s "$@";; esac\n%s "$@" >"$0.out"; code=$?\nsed "s/: FAILED/: FEHLSCHLAG/; s/: OK$/: IN ORDNUNG/" "$0.out"; exit $code\n' \
  "$(command -v sha256sum)" "$(command -v sha256sum)" > "$TW_HOME/bin/sha256sum"; chmod +x "$TW_HOME/bin/sha256sum"

PATH="$TW_HOME/bin:$PATH" LC_MESSAGES=de_DE.UTF-8 tw_start --left="$L" --right="$R"
main=$(tw_main_window 20)
tw_check "Panero started" test -n "$main"
eval "$(xdotool getwindowgeometry --shell "$main" | sed 's/^/M/')"
sleep 2
xdotool mousemove "$((MX + 300))" "$((MY + 300))" click 1; sleep 0.5

# ---- F7: New folder
key F7; popup "New folder"
tw_check "F7 opens the New folder pop-up" has 'heading="New folder"'
xdotool type --delay 40 "Existing"; sleep 0.6
tw_check "a name that is here shows a problem" has 'ui: popup problem "A folder named “Existing” is already here."'
tw_shot "$THEME-01-new-folder-exists" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key ctrl+a; xdotool type --delay 40 "Fresh"; sleep 0.4; key Return; sleep 1.5
tw_check "Create makes the folder" test -d "$L/Fresh"
toTop; key F5; popup 'Copy “Fresh”'; key Escape; sleep 0.8
tw_check "… and the cursor is on it" has 'heading="Copy “Fresh”"'

# ---- Shift+F4: New text file, the same way (D-060 D1)
toTop; key shift+F4; popup "New text file"
key ctrl+a; xdotool type --delay 40 "b.txt"; sleep 0.6
tw_shot "$THEME-22-new-file-there" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key ctrl+a; xdotool type --delay 40 "fresh.md"; sleep 0.4; key Return; sleep 2.5
tw_check "Shift+F4 makes the file" test -f "$L/fresh.md"
ed=$(xdotool search --onlyvisible --name 'fresh.md' 2>/dev/null | head -1)
tw_check "… and opens it in the editor" test -n "$ed"
[ -n "$ed" ] && { xdotool windowraise "$ed" windowfocus "$ed"; sleep 0.3; key ctrl+w; sleep 1; }
tw_check "… which closes with Ctrl+W" bash -c "! xdotool search --onlyvisible --name 'fresh.md' >/dev/null"
toTop; key F5; popup 'Copy “fresh.md”'; key Escape; sleep 0.8
tw_check "… with the cursor on it" has 'heading="Copy “fresh.md”"'

# ---- F5 with two panels: the Copy pop-up
cursorTo b.txt
key F5; popup 'Copy “b.txt”'
tw_check "F5 opens the Copy pop-up" has 'heading="Copy “b.txt”"'
tw_shot "$THEME-02-copy" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; sleep 2
tw_check "Enter copies to the other panel's folder" cmp -s "$L/b.txt" "$R/b.txt"

# ---- already there: Enter is Keep Both
cursorTo a.txt
key F5; popup 'Copy “a.txt”'; key Return
popup 'Replace “a.txt”?'
tw_check "a file that is there asks with Panero's pop-up" has 'heading="Replace “a.txt”?'
tw_check "… Keep Both is the default" bash -c "grep 'heading=\"Replace “a.txt”?' '$TW_LOG' | tail -1 | grep -q 'Keep Both\*'"
tw_shot "$THEME-03-file-exists" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; sleep 2
tw_check "Enter keeps both: a (1).txt" cmp -s "$L/a.txt" "$R/a (1).txt"
tw_check "… and the old one stays" grep -qx old "$R/a.txt"

# ---- Replace
cursorTo a.txt
key F5; popup 'Copy “a.txt”' 2; key Return
popup 'Replace “a.txt”?' 2
key alt+r; sleep 2
tw_check "Replace replaces" cmp -s "$L/a.txt" "$R/a.txt"

# ---- a folder onto a folder: merged
cursorTo sub
key F5; popup 'Copy “sub”'; key Return; sleep 2.5
tw_check "a folder onto a folder is merged" bash -c "test -f '$R/sub/x.txt' && test -f '$R/sub/y.txt'"
tw_check "… without a question" has 'ui: ask exists folder merged sub'

# ---- cannot be read: the warning pop-up, Enter skips
cursorTo locked.txt
key F5; popup 'Copy “locked.txt”'; key Return
popup 'Something could not be copied'
tw_check "a file that cannot be read: Panero's warning pop-up" has 'heading="Something could not be copied"'
tw_shot "$THEME-04-cannot-read" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; sleep 1.5
tw_check "Enter skips it" has 'ui: ask skip answer=2'
tw_check "Panero keeps running" tw_alive "$TW_PID"

# ---- a typed folder: its completion list is still open, and one Enter copies
cursorTo b.txt
key F5; popup 'Copy “b.txt”' 2
key ctrl+a; xdotool type --delay 40 "$R/sub"; sleep 1
tw_shot "$THEME-05-copy-typed" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; sleep 2
tw_check "a typed folder: copied there" cmp -s "$L/b.txt" "$R/sub/b.txt"

# ---- Esc on the Copy pop-up copies nothing
cursorTo Fresh
key F5; popup 'Copy “Fresh”' 2; key Escape; sleep 1.5
tw_check "Esc copies nothing" test ! -e "$R/Fresh"

# ---- Extract: the folder pop-up; a folder that is not there is made
cursorTo arc.zip
key alt+shift+u; popup 'Extract “arc.zip”'
tw_check "Extract asks with the folder pop-up" has 'heading="Extract “arc.zip”"'
key ctrl+a; xdotool type --delay 40 "$R/unz"; sleep 0.8
tw_shot "$THEME-06-extract" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; sleep 3
tw_check "Extract: into the new folder" grep -qx hi "$R/unz/inside.txt"

# ---- Folder sizes: the count in a pop-up
cursorTo sub
act calculate; popup 'Size of “sub”'
sleep 1
tw_shot "$THEME-08-folder-sizes" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; sleep 0.5
tw_check "Folder sizes: counted, then OK" has 'ui: folder sizes answer=1 finished=1 .* in 1 folder and 1 file'

# ---- Split: part size, folder, what will be made; parts that are there are asked about
cursorTo big.bin
menu() { # the right-click menu of the current file, traced, [a picture,] then closed
  local before; before=$(grep -c 'ui: menu file' "$TW_LOG"); key shift+F10
  for _ in $(seq 1 20); do [ "$(grep -c 'ui: menu file' "$TW_LOG")" -gt "$before" ] && break; sleep 0.2; done
  [ -n "${1:-}" ] && { sleep 0.4; tw_shot "$1"; }
  key Escape; }
menu "$THEME-23-menu-split"
tw_check "Split is in the file's right-click menu (no Ctrl+P: that is Print)" bash -c "grep 'ui: menu file' '$TW_LOG' | tail -1 | grep -q 'Split File…' && ! grep 'ui: menu file' '$TW_LOG' | tail -1 | grep -q 'Combine Files'"
act split; popup 'Split “big.bin”'
tw_shot "$THEME-09-split" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; for _ in $(seq 1 60); do [ -f "$R/big.bin.crc" ] && break; sleep 0.25; done; sleep 0.5
tw_check "Split: three parts and the check file" bash -c "test -f '$R/big.bin.001' && test -f '$R/big.bin.003' && test ! -e '$R/big.bin.004' && test -f '$R/big.bin.crc'"
cursorTo parts.001; menu
tw_check "… and a part's menu offers Combine instead" bash -c "grep 'ui: menu file' '$TW_LOG' | tail -1 | grep -q 'Combine Files…' && ! grep 'ui: menu file' '$TW_LOG' | tail -1 | grep -q 'Split File'"
cursorTo big.bin
act split; popup 'Split “big.bin”' 2; key Return
popup 'Replace “big.bin.001”?'
tw_check "split again: Panero's question, Stop is the default" bash -c "grep 'heading=\"Replace “big.bin.001”' '$TW_LOG' | tail -1 | grep -q 'Stop\*|Replace'"
tw_shot "$THEME-10-split-exists" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Escape; sleep 1.5

# ---- Connect to a server
act "ftp new connection"; popup 'Connect to a server'
xdotool type --delay 40 "files.example.invalid/pub"; sleep 0.5
tw_shot "$THEME-11-connect" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Escape; sleep 0.8
tw_check "Connect to a server: the pop-up; Esc connects nowhere" has 'ui: connect popup answer=2 url=$'

# ---- Compress: name and kind, the folder; an archive that is there is named in the pop-up
cursorTo b.txt
key alt+shift+p; popup 'Compress “b.txt”'
tw_shot "$THEME-12-compress" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; sleep 3
tw_check "Compress: b.zip in the other panel's folder" bash -c "unzip -l '$R/b.zip' 2>/dev/null | grep -q 'b.txt'"
cursorTo b.txt
key alt+shift+p; popup 'Compress “b.txt”' 2
tw_shot "$THEME-13-compress-there" "$(xdotool getactivewindow 2>/dev/null || echo root)"
# the kind's drop-down list opens under its field with whole rows (the owner's note on 0.10.0~dev.1)
before=$(grep -c 'ui: combo list' "$TW_LOG")
key Tab; key alt+Down; sleep 0.6
tw_shot "$THEME-13b-compress-kinds" root
tw_check "Compress: the kind's list opens under its field with whole rows" bash -c \
  "[ \$(grep -c 'ui: combo list' '$TW_LOG') -gt $before ] && grep 'ui: combo list' '$TW_LOG' | tail -1 \
   | awk '{ for (i = 1; i <= NF; i++) { split(\$i, kv, \"=\"); v[kv[1]] = kv[2] } }
          END { exit !(v[\"rows\"] >= 2 && v[\"row\"] >= 24 && v[\"height\"] >= v[\"rows\"] * v[\"row\"] && v[\"below\"] == 1) }'"
key Escape
key Escape; sleep 0.8
tw_check "… again: the pop-up says it is there (Add to It)" has 'ui: compress popup answer=2 archive=.*/R/b.zip verb=Add to It'

# ---- Packing a big file: the Activity shows the bytes and the file packed now (D-060 C3)
cursorTo pk
key alt+shift+p; popup 'Compress “pk”'
key Return
for i in $(seq 1 80); do has 'ui: activity packing pk/huge.bin' && grep -Eq 'ui: activity pack done=[1-9][0-9]* total=' "$TW_LOG" && break; sleep 0.25; done
tw_shot "$THEME-17-packing" root
tw_check "Packing: the Activity names the file packed now" has 'ui: activity packing pk/huge.bin'
tw_check "Packing: the progress moves in bytes while it packs" bash -c "grep -oE 'ui: activity pack done=[0-9]+ total=[0-9]+' '$TW_LOG' | tr '=' ' ' | awk '\$5 > 0 && \$5 < \$7 { ok = 1 } END { exit !ok }'"
for i in $(seq 1 120); do [ -f "$R/pk.zip" ] && break; sleep 0.5; done
tw_check "Packing: the archive is there at the end" bash -c "unzip -l '$R/pk.zip' 2>/dev/null | grep -q 'pk/huge.bin'"

# ---- Checksums: calculated at once, saved next to the file, then checked
cursorTo b.txt
act "create checksum"; popup 'Checksums of “b.txt”'
sleep 1.5
tw_shot "$THEME-14-checksums" "$(xdotool getactivewindow 2>/dev/null || echo root)"
tw_check "Checksums: calculated at once (SHA-256)" has 'ui: checksums method=sha256 lines=1 errors=0'
key Return; sleep 1
tw_check "Save writes b.txt.sha256 next to the file" bash -c "cd '$L' && sha256sum -c --status b.txt.sha256"
sleep 1; cursorTo b.txt.sha256
act "match checksum"; popup 'Check “b.txt.sha256”'
sleep 1.5
tw_shot "$THEME-15-checksum-check" "$(xdotool getactivewindow 2>/dev/null || echo root)"
tw_check "Check: the file is as recorded" has 'ui: checksum check checked=1 differ=0 fine=1'
key Escape; sleep 0.5
echo changed >> "$L/b.txt"; sleep 1; cursorTo b.txt.sha256
act "match checksum"; popup 'Check “b.txt.sha256”' 2; sleep 1.5
tw_check "Check: a changed file is said, whatever language the desktop has" has 'ui: checksum check checked=1 differ=1 fine=0'
key Escape; sleep 0.5

# ---- Properties: rename, what others may do, Run as a program
echo 'echo hi' > "$L/tool.sh"; chmod 644 "$L/tool.sh"; sleep 1
cursorTo tool.sh
key alt+Return   # no heading: its window title names it
for _ in $(seq 1 40); do xdotool search --onlyvisible --name 'Properties of “tool.sh”' >/dev/null && break; sleep 0.25; done
sleep 0.4; toTop
tw_check "Properties: Panero's pop-up for one item" bash -c "xdotool search --onlyvisible --name 'Properties of “tool.sh”' >/dev/null"
tw_shot "$THEME-16-properties" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key ctrl+a; xdotool type --delay 40 "run.sh"; sleep 0.4
key Return; sleep 1.5
tw_check "Save renames it" bash -c "test -f '$L/run.sh' && test ! -e '$L/tool.sh'"
tw_check "… it showed others: view it, not a program" has 'ui: properties answer=1 name=run.sh others=1 program=0'
tw_check "… and nothing else changed" bash -c "[ \"\$(stat -c %a '$L/run.sh')\" = 644 ]"

# ---- A delete or move to the Trash that fails says so (D-060 B3)
cursorTo ro; key Return; sleep 1; key Home Down
key F8; popup 'Could not move “f.dat” to the Trash'
tw_check "Trash refused: Panero's pop-up names the item and the folder" \
  bash -c "grep 'heading=\"Could not move “f.dat” to the Trash' '$TW_LOG' | tail -1 | grep -q 'tone=error'"
tw_shot "$THEME-18-trash-failed" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; sleep 0.5; toTop   # no window manager: the focus goes back by hand
key Home Down shift+Delete; popup 'Delete this item permanently?'; key alt+d
popup 'Could not delete “f.dat”'
tw_check "Delete refused: the pop-up says so" has 'heading="Could not delete “f.dat”"'
tw_shot "$THEME-19-delete-failed" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; sleep 0.5; toTop
tw_check "… and the file is still there" test -f "$L/ro/f.dat"
key BackSpace; sleep 1
cursorTo large.dat; key F8
popup 'Delete this item permanently?' 2
tw_check "Too large for the Trash: asked, Cancel first" \
  bash -c "grep 'heading=\"Delete this item permanently?' '$TW_LOG' | tail -1 | grep -q 'Cancel\*|Delete Permanently' && test -f '$L/large.dat'"
tw_shot "$THEME-20-too-large" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key alt+d; sleep 1.5
tw_check "… Delete Permanently deletes it" test ! -e "$L/large.dat"

# ---- A message is Panero's pop-up too: Compare by Content with a folder and a file
cursorTo sub; key Tab; key Home; xdotool type --delay 60 a.txt; sleep 0.6; key Escape
act compare; popup 'A folder can only be compared'
tw_check "Compare a folder with a file: Panero's pop-up says why" \
  bash -c "grep 'heading=\"A folder can only be compared' '$TW_LOG' | tail -1 | grep -q 'tone=error'"
tw_shot "$THEME-21-compare-message" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Escape; sleep 0.5
tw_check "… Esc closes it" has 'ui: popup answered [0-9]* "A folder can only be compared'
toTop; key Tab

# ---- Mark by pattern (last: it leaves items marked)
toTop; key ctrl+KP_Add; popup 'Mark by pattern'
xdotool type --delay 40 "*.txt"; sleep 0.6
tw_shot "$THEME-07-mark-pattern" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; sleep 1
tw_check "Mark by pattern: the pop-up counts and marks" has 'ui: mark pattern answer=1 pattern=\*.txt folders=0 found=3'

chmod 600 "$L/locked.txt"; chmod 755 "$L/ro"
# --- a question belongs to the window that asks it, not to the main window (review 8-19) ------
kill "$TW_PID" 2>/dev/null; wait "$TW_PID" 2>/dev/null
D="$TW_HOME/Data/Same"; mkdir -p "$D"; echo a > "$D/a.txt"
tw_start --left="$D" --right="$D"
m=$(tw_main_window 20); xdotool windowfocus "$m"; sleep 1.5
key ctrl+y
w=$(tw_wait_window 'Synchronize Folders' 10); xdotool windowfocus "$w"; sleep 1
before=$(xdotool search --onlyvisible --class panero | sort)
at=$(grep -a 'ui: synchronize buttons' "$TW_LOG" | tail -1 | grep -o ' compare=[0-9,]*' | cut -d= -f2)
xdotool mousemove "${at%,*}" "${at#*,}" click 1   # Compare: the same folder on both sides
q=; for _ in $(seq 1 30); do q=$(comm -13 <(echo "$before") <(xdotool search --onlyvisible --class panero | sort) | head -1); [ -n "$q" ] && break; sleep 0.2; done
sleep 0.4; tw_shot 99-owner
owner=$(xprop -id "${q:-0}" WM_TRANSIENT_FOR 2>/dev/null | grep -o '0x[0-9a-f]*')
tw_check "a question of Synchronize Folders belongs to that window" test -n "$q" -a "$((${owner:-0}))" = "$w"

tw_finish
