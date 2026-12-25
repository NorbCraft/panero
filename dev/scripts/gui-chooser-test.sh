#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test of Panero's file chooser (D-069): the Open and Save dialog of other
# programs, run as panero-portal runs it (panero --portal-chooser, the request on its
# input, the answer on its output), under Xvfb in a private D-Bus session with a
# throwaway HOME (below build/, made new by tw_setup). The script deletes nothing
# itself except one empty folder it made, and stops only the processes it started.
#
#   A  The sidebar's sections, the path bar, the panels' columns; going around with the
#      tree, Back, Up, typed and pasted paths; hidden files; the folder follows changes
#      on the disk; a recent file; filters.
#   B  Save: New Folder, a folder that may not be written to, a path typed as the name,
#      the choices a program adds.
#   C  A cloud drive (rclone's "alias" of a local folder): connected by the running
#      Panero; by Panero started minimised through the bus when it does not run; and what
#      the dialog says when it cannot be.
#   D  Thumbnails and Quick View, kept for the next dialog; several folders; names with
#      HTML or a path in them; the keys of the underlined letters.
#
# The portal itself: gui-portal-test.sh. Needs Xvfb, xdotool, ImageMagick, FUSE,
# gnome-keyring. Run after `DESTDIR=$PWD/stage cmake --install .` in build/.
#
#   dev/scripts/gui-chooser-test.sh [a|b|c|d]   one part; parts may run at the same time

set -u
source "$(dirname "${BASH_SOURCE[0]}")/lib/tool-window-test.sh"
PART="${1:-}"
tw_setup "chooser${PART:+-$PART}"
[ "$HOME" = "$TW_ROOT/build/chooser${PART:+-$PART}${PANERO_TEST_TAG:+-$PANERO_TEST_TAG}-home" ] || { echo "not the test's HOME: $HOME"; exit 2; }
cleanup() { local i; for ((i = ${#TW_PIDS[@]} - 1; i >= 0; i--)); do kill "${TW_PIDS[$i]}" 2>/dev/null; done; }
test_on_exit cleanup
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 XDG_CURRENT_DESKTOP=GNOME
D="$HOME/Documents"
mkdir -p "$HOME"/{Desktop,Downloads,Music,Videos,Projects/Enclosure,Locked} "$D/Letters/2026" "$D/Taxes" "$HOME/Pictures/Holiday" "$XDG_DATA_HOME"
for f in "report 2.pdf" "report 10.pdf" notes.txt archive.tar.gz .secret.txt; do printf 'x\n' > "$D/$f"; done
convert -size 900x600 gradient:'#7db9e8-#fbe3b5' -fill '#4a7c59' -draw "polygon 0,420 200,300 420,410 650,260 900,400 900,600 0,600" "$HOME/Pictures/a.jpg" # hills
convert -size 900x600 gradient:'#ff9a5a-#ffd8a8' -fill '#35506b' -draw "rectangle 0,430 900,600" -fill '#fff4e0' -draw "circle 640,330 640,285" "$HOME/Pictures/b.jpg" # the sea
chmod a-w "$HOME/Locked"
ago() { date -u -d "$1" +%Y-%m-%dT%H:%M:%S.123456Z; }
cat > "$XDG_DATA_HOME/recently-used.xbel" <<XBEL
<?xml version="1.0" encoding="UTF-8"?>
<xbel version="1.0" xmlns:bookmark="http://www.freedesktop.org/standards/desktop-bookmarks" xmlns:mime="http://www.freedesktop.org/standards/shared-mime-info">
  <bookmark href="file://$HOME/Pictures/b.jpg" added="$(ago '2 hours ago')" modified="$(ago '2 hours ago')" visited="$(ago '1 hour ago')"/>
</xbel>
XBEL

N=0
start() { # name title rest-of-the-request: the dialog; LOG, OUT, W
  N=$((N + 1)); LOG="$TW_HOME/$N-$1.log"; OUT="$TW_HOME/$N-$1.out"
  printf '{"title":"%s",%s}\n' "$2" "$3" > "$TW_HOME/request.json"
  "$TW_STAGE/usr/bin/panero" --portal-chooser <"$TW_HOME/request.json" >"$OUT" 2>"$LOG" &
  PID=$!; TW_PIDS+=("$PID"); MARK=0
  W=$(tw_wait_window "^$2\$" 8)
  xdotool windowfocus --sync "$W" 2>/dev/null; xdotool windowraise "$W" 2>/dev/null; sleep 0.3
}
wait_for() { # pattern seconds [lines to skip]
  local i
  for ((i = 0; i < ${2:-5} * 5; i++)); do tail -n +"$(( ${3:-0} + 1 ))" "$LOG" 2>/dev/null | grep -q -- "$1" && return 0; sleep 0.2; done
  return 1
}
mark() { MARK=$(wc -l < "$LOG"); }
then_log() { wait_for "$1" "${2:-5}" "$MARK"; } # after the last key or click
answered() { local i; for ((i = 0; i < 25; i++)); do grep -qF -- "$1" "$OUT" && return 0; sleep 0.2; done; echo "      answer: $(cat "$OUT")"; return 1; }
row() { # "pinned/Home": its place on the screen, once the sidebar is laid out
  local i at
  for ((i = 0; i < 15; i++)); do
    at=$(grep 'ui: chooser geometry' "$LOG" | tail -1 | python3 -I -c '
import re, sys
found = re.search(r" " + re.escape(sys.argv[1]) + r"=(\d+),(\d+)", sys.stdin.read())
print(*found.groups() if found else ())' "$1")
    [ -n "$at" ] && { echo "$at"; return 0; }
    sleep 0.2
  done
  return 1
}
click() { local at; sleep 0.5; at=$(row "$1") || { echo "      no row $1"; return 1; }; mark; xdotool mousemove $at click 1; sleep 0.3; }
k() { mark; xdotool key --clearmodifiers "$@"; sleep 0.3; }
write() { xdotool type --delay 15 "$1"; sleep 0.2; }
go() { k ctrl+l; write "$1"; k Return; }
quit() { k Escape; tw_wait_exit "$PID" 5; }
bus() { gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus --method "org.freedesktop.DBus.$1" "${@:2}"; }

# ======================================================================= A: going around
if [[ "${PART:-a}" == a ]]; then
start open "Open File" "\"kind\":\"open\",\"accept\":\"Open\",\"multiple\":true,\"folder\":\"$D\",\"filters\":[{\"name\":\"Documents\",\"patterns\":[\"*.pdf\",\"*.TXT\"]},{\"name\":\"All Files\",\"patterns\":[\"*\"]}],\"filter\":1"
tw_check "the dialog opens and says it is shown" bash -c "[ -n '$W' ] && grep -q 'PANERO-CHOOSER shown' '$OUT'"
tw_check "Pinned: the sidebar's folders" wait_for "ui: chooser places Home|Desktop|Documents|Downloads|Pictures|Music|Videos" 3
tw_check "Recent: files too when opening" wait_for "ui: chooser recent b.jpg\$" 3
tw_check "Devices: the system's disk" wait_for "ui: chooser devices .*System" 3
tw_check "the files, folders with them, no hidden ones" wait_for "ui: chooser listed 6: Letters|Taxes|archive.tar.gz|notes.txt|report 10.pdf|report 2.pdf" 3
tw_check "the folder tree is open down to the folder shown" bash -c "$(declare -f row); LOG='$LOG'; row tree/Letters >/dev/null"
tw_shot a1-open "$W"
click "tree/Letters"
tw_check "a click in the tree shows the folder" then_log "ui: chooser listed 1: 2026"
k alt+Left
tw_check "Alt+Left: back" then_log "ui: chooser folder $D\$"
k alt+Right
tw_check "Alt+Right: forward" then_log "ui: chooser folder $D/Letters\$"
k BackSpace
tw_check "Backspace: the folder above" bash -c "tail -n +$MARK '$LOG' | grep -q 'ui: chooser folder $D\$'"
sleep 0.4; k Return
tw_check "… with the cursor on the folder it came from (Enter goes back in)" then_log "ui: chooser folder $D/Letters\$"
k ctrl+l; tw_shot a2-path-typing "$W"
write "~/Pictures"; k Return
tw_check "Ctrl+L and a typed path" then_log "ui: chooser listed 3: Holiday|a.jpg|b.jpg"
k slash; write "nowhere/at all"; k Return
tw_check "a path typed in the list starts the path bar; one that is not there is said" then_log "ui: chooser typed refused: There is no “/nowhere/at all”."
tw_shot a3-not-there "$W"
xdotool key ctrl+a; write "file://$HOME/Projects"; xdotool key ctrl+a; xdotool key ctrl+x; sleep 0.2; k Return # empty: back to the files
k ctrl+l; k Escape
tw_check "Esc leaves the path bar, not the dialog" tw_alive "$PID"
k ctrl+v; k Return
tw_check "the address of a folder pasted (Ctrl+V)" then_log "ui: chooser folder $HOME/Projects\$"
sleep 0.5; mark; mkdir "$HOME/Projects/Added"
tw_check "a folder made by another program appears" then_log "ui: chooser listed 2: Added|Enclosure"
go "$HOME/Projects/Added"; then_log "ui: chooser listed 0"; sleep 0.5; mark; rmdir "$HOME/Projects/Added"
tw_check "the folder shown is removed: the one above" then_log "ui: chooser folder $HOME/Projects\$"
click "pinned/Documents"
tw_check "a pinned folder" then_log "ui: chooser listed 6"
k ctrl+h
tw_check "Ctrl+H: hidden files" then_log "ui: chooser listed 7: .secret.txt"
k ctrl+h
tw_check "… and without them again" then_log "ui: chooser listed 6"
click "recent/b.jpg"
tw_check "a recent file is shown in its folder" then_log "ui: chooser listed 3: Holiday|a.jpg|b.jpg"
sleep 0.3; tw_shot a4-recent-file "$W"
k ctrl+Return
tw_check "… chosen already: Open takes it" answered "\"paths\":[\"$HOME/Pictures/b.jpg\"]"
tw_check "… and the dialog ends" tw_wait_exit "$PID" 5

start filter "Open Text" "\"kind\":\"open\",\"accept\":\"Open\",\"folder\":\"$D\",\"filters\":[{\"name\":\"Text\",\"patterns\":[\"*.TXT\"]},{\"name\":\"All Files\",\"patterns\":[\"*\"]}],\"filter\":0"
tw_check "a filter: only its files, small or capital letters" wait_for "ui: chooser listed 3: Letters|Taxes|notes.txt" 3
sleep 0.5
tw_check "… and no recent files of another kind" bash -c "! grep -q 'ui: chooser recent .*jpg' '$LOG'"
go "$D/report 2.pdf"
tw_check "another kind typed in full is taken (the program's filter only suggests)" answered "report 2.pdf\"]"

start folder "Choose a Folder" "\"kind\":\"folder\",\"accept\":\"Choose\",\"folder\":\"$D\""
tw_check "a folder is wanted: folders only" wait_for "ui: chooser listed 2: Letters|Taxes" 3
k ctrl+Return
tw_check "… the folder shown is the answer" answered "\"paths\":[\"$D\"]"

fi
# ======================================================================= B: Save
if [[ "${PART:-b}" == b ]]; then
start save "Save Page As" "\"kind\":\"save\",\"accept\":\"Save\",\"name\":\"page.html\",\"folder\":\"$D\",\"choices\":[{\"id\":\"enc\",\"label\":\"Encoding\",\"value\":\"u8\",\"options\":[{\"id\":\"u8\",\"label\":\"UTF-8\"},{\"id\":\"l1\",\"label\":\"Latin 1\"}]},{\"id\":\"bak\",\"label\":\"Keep a copy\",\"value\":\"true\",\"options\":[]}]"
wait_for "ui: chooser listed" 3; tw_shot b1-save "$W"
k F7
tw_check "F7 asks for a new folder" then_log "ui: chooser new folder asked"
sleep 0.6; write "Letters"; sleep 0.3; tw_shot b2-new-folder-exists
xdotool key ctrl+a; write "Saved pages"; k Return
tw_check "the new folder is made and shown" bash -c "for i in \$(seq 20); do grep -q 'ui: chooser folder $D/Saved pages\$' '$LOG' && exit 0; sleep 0.2; done; exit 1"
tw_check "… it is there" test -d "$D/Saved pages"
xdotool windowfocus --sync "$W"; sleep 0.2
go "$HOME/Locked/typed.html" # review 4-12: a typed path there, too
tw_check "a path into a folder that may not be written to: refused" then_log "ui: chooser note You may not save files in “Locked”"
sleep 0.3; tw_shot b3-read-only-path "$W"
tw_check "… nothing is saved there" bash -c "! grep -q result '$OUT'"
go "$HOME/Locked"
tw_check "a folder that may not be written to" then_log "ui: chooser listed 0"
sleep 0.3; tw_shot b3-read-only "$W"
k ctrl+Return; sleep 0.5
tw_check "… nothing is saved there" bash -c "! grep -q result '$OUT'"
go "$D/Saved pages/index.html"
tw_check "a path to a new file typed: saved there" answered "\"paths\":[\"$D/Saved pages/index.html\"]"
tw_check "the program gets its own choices back" answered '"choices":{"bak":"true","enc":"u8"}'

start save2 "Save Copy" "\"kind\":\"save\",\"accept\":\"Save\",\"name\":\"\",\"folder\":\"$D\""
write "no/such/folder.txt"; k Return
tw_check "a name in a folder that is not there is refused" then_log "ui: chooser no folder $D/no/such"
tw_shot b4-no-folder "$W"
quit
tw_check "Esc: response 1, no file" answered '"paths":[],"response":1'

# review 4-12: several files into a folder that takes none; a program that only reads it may
printf 'there\n' > "$D/Saved pages/two.txt"
start files "Save Files" "\"kind\":\"savefiles\",\"accept\":\"Save\",\"files\":[\"one.txt\",\"two.txt\"],\"folder\":\"$HOME/Locked\""
tw_check "several files into a folder that may not be written to: Save is off and says why" wait_for "ui: chooser note You may not save files in “Locked”" 3
sleep 0.3; tw_shot b5-files-read-only "$W"
k ctrl+Return; sleep 0.5; tw_check "… nothing is saved there" bash -c "! grep -q result '$OUT'"
go "$D/Saved pages"; wait_for "ui: chooser listed" 3; sleep 0.4; mark; k ctrl+Return
sleep 0.8; tw_shot b6-files-replace; "$TW_ROOT/dev/scripts/xfocus-top.sh" "Replace"; k alt+r
tw_check "… into another one: what is there is asked about" answered "\"paths\":[\"$D/Saved pages\"]"
start read "Open Folder" "\"kind\":\"folder\",\"accept\":\"Open\",\"folder\":\"$HOME/Locked\""
wait_for "ui: chooser listed 0" 3; k ctrl+Return
tw_check "a folder to be read may be a read-only one" answered "\"paths\":[\"$HOME/Locked\"]"
mkdir -p "$HOME/Closed"; chmod 000 "$HOME/Closed"
start closed "Open Folder" "\"kind\":\"folder\",\"accept\":\"Open\",\"folder\":\"$HOME/Closed\""
wait_for "ui: chooser not listed" 3; k ctrl+Return; sleep 0.5
tw_check "… but not one that cannot be looked into" bash -c "! grep -q result '$OUT'"
quit; chmod 755 "$HOME/Closed"

fi
# ======================================================================= C: a cloud drive
if [[ "${PART:-c}" == c ]]; then
CLOUD="$TW_HOME/cloud-data"; mkdir -p "$CLOUD/Scans"
printf 'scan\n' > "$CLOUD/Scans/scan.txt"; printf 'top\n' > "$CLOUD/top.txt"
mkdir -p "$XDG_CONFIG_HOME/panero/cloud"; chmod 700 "$XDG_CONFIG_HOME/panero/cloud"
printf '[TestDrive]\ntype = alias\nremote = %s\n' "$CLOUD" > "$XDG_CONFIG_HOME/panero/cloud/rclone.conf"
chmod 600 "$XDG_CONFIG_HOME/panero/cloud/rclone.conf"
MNT="$XDG_RUNTIME_DIR/panero-cloud/TestDrive"
# a keyring of the test's own bus and HOME, stopped at the end by its PID
gnome-keyring-daemon --foreground --unlock --components=secrets < <(printf 'panero-test-keyring') >"$TW_HOME/keyring.log" 2>&1 &
TW_PIDS+=("$!"); sleep 1
OPEN="\"kind\":\"open\",\"accept\":\"Attach\",\"folder\":\"$D\""
start nodrive "Attach File" "$OPEN"
tw_check "no drive known yet: no Cloud section" wait_for "ui: chooser cloud $" 3
quit

tw_start --left="$HOME" --right="$HOME"; MAINPID=$TW_PID
tw_check "Panero runs" test -n "$(tw_main_window 40)"
for _ in $(seq 1 60); do grep -q "TestDrive" "$XDG_CONFIG_HOME/panerorc" && break; sleep 0.25; done
start cloud "Attach File" "$OPEN"
tw_check "the dialog lists the cloud drive" wait_for "ui: chooser cloud TestDrive" 5
wait_for "ui: chooser geometry" 3; tw_shot c1-cloud "$W"
click "cloud/TestDrive"
tw_check "… a click asks the running Panero to connect it" then_log "ui: places asks Panero for rclone:TestDrive"
tw_check "… and shows it" then_log "ui: chooser listed 2: Scans|top.txt" 20
sleep 0.5; tw_shot c2-connected "$W"
go "Scans/scan.txt"
tw_check "a file on the drive is the answer, as a path" answered "\"paths\":[\"$MNT/Scans/scan.txt\"]"
tw_check "… the program can read it after the dialog is gone" bash -c "sleep 0.5; [ \"\$(cat '$MNT/Scans/scan.txt')\" = scan ]"
start again "Attach File" "$OPEN"
click "cloud/TestDrive"
tw_check "the next dialog: connected already, shown at once" then_log "ui: chooser listed 2: Scans|top.txt" 3
quit
kill "$MAINPID"; tw_check "Panero is closed" tw_wait_exit "$MAINPID" 15

# the bus starts Panero (the installed service file, with this build's program)
SERVICE=io.github.norbcraft.panero.Cloud
mkdir -p "$XDG_DATA_HOME/dbus-1/services"
sed "s#^Exec=.*#Exec=$TW_STAGE/usr/bin/panero --background#" "$TW_STAGE/usr/share/dbus-1/services/$SERVICE.service" > "$XDG_DATA_HOME/dbus-1/services/$SERVICE.service"
bus ReloadConfig >/dev/null
start start "Attach File" "\"kind\":\"open\",\"accept\":\"Attach\",\"folder\":\"$MNT/Scans\""
tw_check "Panero does not run, the program asks for a folder on the drive: the dialog says it is connecting" \
  wait_for "ui: chooser says Connecting to “TestDrive”" 3
tw_shot c3-connecting "$W"
tw_check "… Panero is started and connects it" wait_for "ui: chooser listed 1: scan.txt" 40
BG=$(bus GetConnectionUnixProcessID "$SERVICE" | grep -o 'uint32 [0-9]*' | cut -d' ' -f2)
[ -n "$BG" ] && TW_PIDS+=("$BG")
tw_check "… it is the one the bus started, minimised" bash -c "tr '\0' ' ' < '/proc/$BG/cmdline' | grep -q -- '--background'"
quit
[ -n "$BG" ] && { kill "$BG"; tw_wait_exit "$BG" 15; }

printf '#!/bin/sh\nexit 1\n' > "$TW_HOME/fails.sh"; chmod +x "$TW_HOME/fails.sh"
printf '[D-BUS Service]\nName=%s\nExec=%s\n' "$SERVICE" "$TW_HOME/fails.sh" > "$XDG_DATA_HOME/dbus-1/services/$SERVICE.service"
bus ReloadConfig >/dev/null
start fails "Attach File" "$OPEN"
click "cloud/TestDrive"
tw_check "Panero cannot be started: the dialog says so and stays" then_log "ui: chooser says Panero could not be started" 10
tw_shot c4-not-started "$W"
go "$D"
tw_check "… other folders still work" then_log "ui: chooser listed" 5
quit
fi

# ======================================================================= D: views, Quick View, names
if [[ "${PART:-d}" == d ]]; then
export PANERO_QUICKVIEW_TRACE=1
printf 'first line\n' > "$D/Letters/a letter.txt"
start pictures "Open Picture" "\"kind\":\"open\",\"accept\":\"Open\",\"multiple\":true,\"folder\":\"$HOME/Pictures\""
wait_for "ui: chooser geometry" 5
sleep 0.3; tw_shot d0-details "$W"
places() { grep 'ui: chooser geometry' "$LOG" | tail -1 | grep -oE ' (newfolder|hidden|details|thumbnails|sort|quickview)=[0-9,]+' | tr -d '\n'; }
framed() { # picture: how many of the four sides' middles of the files' frame have the accent colour
  python3 -I - "$1" $(xdotool getwindowgeometry --shell "$W" | grep -oE '^[XY]=[0-9]+' | cut -d= -f2) $(row list) <<'PY'
import sys
from PIL import Image
i = Image.open(sys.argv[1]).convert('RGB'); x = int(sys.argv[4]) - int(sys.argv[2]); n = 0
for y in range(i.height // 2, i.height): # downwards, over the frame's lower side, beside every file
    r, g, b = i.getpixel((min(x + 250, i.width - 1), y)); n += b > r + 70
print(n); sys.exit(n != 0)
PY
}
tw_check "Details: no accent line around the files" framed "$TW_SHOTS/d0-details.png"
before=$(places); click thumbnails
tw_check "Thumbnails: the button switches the view" then_log "ui: chooser view thumbnails 96"
sleep 0.4; echo "      $before |$(places)"
tw_check "every button stays where it is" [ "$before" = "$(places)" -a "${before#* sort=}" != "$before" ]
tw_check "… the pictures are there" then_log "ui: chooser thumbnails 2 of 2"
sleep 0.3; tw_shot d1-thumbnails "$W"
click thumbnails
tw_check "a second click on the same place: Details again, as in the panels" then_log "ui: chooser view details"
click details; then_log "ui: chooser view thumbnails 96"
read -r X Y <<<"$(row list)"; mark; xdotool mousemove "$X" "$Y" keydown ctrl click 4 keyup ctrl; sleep 0.3
tw_check "Ctrl and the wheel: larger" then_log "ui: chooser view thumbnails 112"
k ctrl+q
tw_check "Ctrl+Q: Quick View beside the files" then_log "ui: chooser quick view on"
k Home; k Right
tw_check "… it shows the picture the cursor is on" then_log "quickview: page=image .*a.jpg"
sleep 0.3; tw_shot d2-quick-view "$W"
k Right
tw_check "… and follows it" then_log "quickview: page=image .*b.jpg"
k Tab; k Escape
tw_check "Tab goes into it, Esc back to the files, not out of the dialog" tw_alive "$PID"
k ctrl+Return
tw_check "Open takes the file" answered "\"paths\":[\"$HOME/Pictures/b.jpg\"]"
tw_wait_exit "$PID" 8
start kept "Open Letter" "\"kind\":\"open\",\"accept\":\"Open\",\"folder\":\"$D/Letters\""
tw_check "the next dialog: the same view and size, Quick View on" \
  bash -c "$(declare -f wait_for); LOG='$LOG'; wait_for 'ui: chooser view thumbnails 112' 3 && wait_for 'ui: chooser quick view on' 3"
k End
tw_check "… a text" then_log "quickview: page=text .*a letter.txt"
sleep 0.3; tw_shot d3-text "$W"
k alt+shift+d; tw_check "Alt+Shift+D: Details" then_log "ui: chooser view details"
k ctrl+q; tw_check "Ctrl+Q: Quick View off" then_log "ui: chooser quick view off"
quit

# names that are not UTF-8: Qt has none for them; the dialog says that they are missing (4-12)
mkdir -p "$D/Old"; printf 'x\n' > "$D/Old/"$'caf\xe9.txt'
start old "Open Old" "\"kind\":\"open\",\"accept\":\"Open\",\"folder\":\"$D/Old\""
tw_check "a name that is not UTF-8: the folder is not called empty" wait_for "ui: chooser says One file is not shown" 3
sleep 0.3; tw_shot d6-old-names "$W"
printf 'x\n' > "$D/Old/new.txt"
tw_check "… nor is it hidden among others" wait_for "ui: chooser note One file is not shown" 5
quit

mkdir -p "$D/Three"/{One,Two,Four}
start folders "Select Folders" "\"kind\":\"folder\",\"accept\":\"Select\",\"multiple\":true,\"folder\":\"$D/Three\""
wait_for "ui: chooser listed 3" 3; k ctrl+a; k ctrl+Return
tw_check "three folders marked: three folders are the answer" answered "\"paths\":[\"$D/Three/Four\",\"$D/Three/One\",\"$D/Three/Two\"]"

# names and other programs' texts are shown as they are
mkdir -p "$D/<h1>Big"; printf 'old\n' > "$D/<h1>Big/<u>x"
start markup "Save Markup" "\"kind\":\"save\",\"accept\":\"&Save\",\"name\":\"<u>x\",\"folder\":\"$D/<h1>Big\",\"choices\":[{\"id\":\"a\",\"label\":\"<h1>Keep A & B</h1>\",\"value\":\"1\",\"options\":[{\"id\":\"1\",\"label\":\"One\"},{\"id\":\"2\",\"label\":\"Two\"}]}]"
wait_for "ui: chooser listed 1" 3; sleep 0.4; tw_shot d4-markup-label "$W"
k alt+s
tw_check "Alt and the underlined letter of Save" then_log "ui: chooser replace asked <u>x"
sleep 0.6; tw_shot d5-markup-replace # (that names are plain text: paneropopuptest)
k Return; sleep 0.4; xdotool windowfocus --sync "$W"
quit

# a program's proposal is a name: it does not lead out of the folder that is shown
mkdir -p "$HOME/secret"
for name in '~/secret/x.desktop' 'file:%2F'"$(printf '%s' "${HOME#/}" | sed 's#/#%2F#g')"'%2Fsecret%2Fy.desktop'; do
  start proposal "Save Proposal" "\"kind\":\"save\",\"accept\":\"Save\",\"name\":\"$name\",\"folder\":\"$D/Three\""
  wait_for "ui: chooser listed 3" 3; k Return
  tw_check "proposed “${name:0:9}…”: saved in the folder shown" answered "\"paths\":[\"$D/Three/"
done
fi

tw_check "no dialog crashed or complained about its widgets" bash -c "! grep -hE 'QObject::|QLayout|crashed|ASSERT' '$TW_HOME'/[0-9]*-*.log"
tw_finish
