#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# One Panero (D-070 Q1; review 4-2, 4-9):
#
#   folders  a tool's window is open first, then Panero: folders from other programs go to
#            Panero's window, also after the tool has closed; relative paths; several folders at
#            once; a photo's "Show in Panero"
#   windows  two starts at the same moment make one window; New Window makes a second one, and
#            so does Panero started without anything to show (D-075), but not when the first
#            window was started for a cloud drive and nobody has seen it yet; the second one
#            takes over when the first closes; a Panero that does not answer is not
#            waited for; a start while the window is being built is not lost
#
#   dev/scripts/gui-one-panero-test.sh [folders|windows]   (default: both)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
CASES=${1:-folders windows}
tw_setup "one${1:+-$1}"
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
F="$TW_HOME/Files"; mkdir -p "$F"/{A,B,C,D,E,G}/sub; echo hello > "$F/A/x.txt"
convert -size 200x120 xc:orange "$F/G/photo.jpg"

soon() { local i n=$1; shift; for ((i = 0; i < n * 4; i++)); do "$@" && return 0; sleep 0.25; done; return 1; }
paneros() { # how many Panero processes of this test run
  local p n=0; for p in "${TW_PIDS[@]}"; do [ "$(readlink "/proc/$p/exe" 2>/dev/null)" = "$(readlink -f "$TW_STAGE/usr/bin/panero")" ] && n=$((n + 1)); done; echo $n
}
are() { [ "$(paneros)" -eq "$1" ]; }
owner() { gdbus call --session --dest org.freedesktop.DBus --object-path / --method org.freedesktop.DBus.GetConnectionUnixProcessID "$1" 2>/dev/null | grep -o 'uint32 [0-9]*' | cut -d' ' -f2; }
shown() { grep -aqF -- "$1" "$2"; } # text, log
started() { [ -n "$(tw_main_window 25)" ]; }
APP=io.github.norbcraft.panero

case_folders() {
  kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Integration" --key "Default File Manager" true
  printf '[Default Applications]\ninode/directory=%s.desktop\n' "$APP" > "$XDG_CONFIG_HOME/mimeapps.list"
  tw_start --tool text "$F/A/x.txt"; local tool=$TW_PID; tw_wait_window 'x\.txt' 15 >/dev/null; sleep 1
  tw_start --left="$F/A" --right="$F/A"; local main=$TW_PID log=$TW_LOG
  tw_check "folders: Panero's window opens beside the tool's" started; sleep 3
  tw_start "$F/B"
  tw_check "folders: a folder from another program: no second Panero" soon 8 are 2
  tw_check "folders: it is a tab of the open window" soon 5 shown "ui: filemanager1 folder=$F/B tab=new" "$log"
  kill "$tool"; tw_wait_exit "$tool" 10; sleep 0.5
  tw_check "folders: the tool closed: Panero has the program's name" bash -c "[ '$(owner $APP)' = '$main' ]"
  kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Integration" --key "Default File Manager" --delete
  rm "$XDG_CONFIG_HOME/mimeapps.list"
  tw_start "$F/C"
  tw_check "folders: also when Panero is not the default file manager" soon 8 are 1
  tw_check "folders: … in a tab" soon 5 shown "ui: filemanager1 folder=$F/C tab=new" "$log"
  (cd "$F/D" && exec "$TW_STAGE/usr/bin/panero" sub) >/dev/null 2>&1 & TW_PIDS+=($!)
  tw_check "folders: a relative path is the one of the terminal" soon 8 shown "ui: filemanager1 folder=$F/D/sub tab=new" "$log"
  tw_start "$F/D"; tw_start "$F/E"
  tw_check "folders: two at once: the first" soon 8 shown "ui: filemanager1 folder=$F/D tab=new" "$log"
  tw_check "folders: two at once: the second" soon 8 shown "ui: filemanager1 folder=$F/E tab=new" "$log"
  soon 8 are 1
  tw_shot folders-1
  kill "$main"; tw_wait_exit "$main" 10

  tw_start --image-viewer "$F/G/photo.jpg"; local viewer=$TW_PID; local w; w=$(tw_wait_window 'photo\.jpg' 15); sleep 1
  tw_start --left="$F/A" --right="$F/A"; main=$TW_PID; log=$TW_LOG
  tw_check "folders: Panero's window opens beside a photo's" started; sleep 3
  xdotool windowfocus --sync "$w"; sleep 0.3; xdotool key ctrl+Return
  tw_check "folders: Show in Panero: the photo's folder in the open window" soon 8 shown "ui: reveal folder=$F/G current=photo.jpg" "$log"
  sleep 1; tw_shot folders-2
  kill "$viewer" "$main" 2>/dev/null; tw_wait_exit "$main" 10; tw_wait_exit "$viewer" 10
}

rects() { # the main windows, the widest (the oldest) first: x,y,w,h
  local w; for w in $(xdotool search --onlyvisible --class panero 2>/dev/null | sort -n); do
    (eval "$(xdotool getwindowgeometry --shell "$w")"; [ "$WIDTH" -gt 400 ] && echo "$X,$Y,$WIDTH,$HEIGHT"); done | sort -t, -k3nr
}
two() { [ "$(rects | wc -l)" -ge 2 ]; } # windows on the screen
beside() { # the newest window: inside the one before it, with an edge on every side
  python3 -I - $(rects | tail -2) <<'PY'
import sys
r = [tuple(map(int, a.split(','))) for a in sys.argv[1:]]
ok = len(r) == 2 and r[1][0] >= r[0][0] + 20 and r[1][1] >= r[0][1] + 20 and r[1][0] + r[1][2] <= r[0][0] + r[0][2] - 20 and r[1][1] + r[1][3] <= r[0][1] + r[0][3] - 20
print('' if ok else '      windows: ' + ' '.join(sys.argv[1:]), end='' if ok else '\n'); sys.exit(not ok)
PY
}
saved() { kreadconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group Private --key "Start Size"; }

case_windows() {
  local log
  # the plain start, as a desktop runs it for the icon and for its own "New Window"
  tw_start; local p=$TW_PID; sleep 0.3; tw_start; local q=$TW_PID
  tw_check "windows: a double click on the icon: one Panero" soon 12 are 1
  started; sleep 2.5; tw_start; local r=$TW_PID
  tw_check "windows: Panero started again: a second window" soon 12 beside >/dev/null
  tw_check "windows: … by a process of its own" are 2
  kill "$p" "$q" "$r" 2>/dev/null; for p in "$p" "$q" "$r"; do tw_wait_exit "$p" 10; done
  tw_start --background; p=$TW_PID; log=$TW_LOG; soon 15 shown "ui: panel right shows" "$log"; sleep 2.5
  tw_start; tw_check "windows: started for a cloud drive, not seen yet: that window shows" soon 8 shown "ui: filemanager1 raise" "$log"
  tw_check "windows: … no second one" soon 8 are 1
  kill "$p"; tw_wait_exit "$p" 10

  tw_start "$F/A"; local a=$TW_PID; tw_start "$F/B"; local b=$TW_PID
  tw_check "windows: two starts at the same moment: one Panero stays" soon 12 are 1
  sleep 3; local one=$a; tw_alive "$one" || one=$b
  tw_start --new-window --left="$F/D" --right="$F/D"; local two=$TW_PID; log=$TW_LOG
  soon 15 shown "shows file://$F/D" "$log"; soon 15 two; sleep 1.5
  tw_check "windows: New Window: a second Panero" are 2
  tw_check "windows: the first one's edges are seen around it" beside
  tw_start "$F/C"; soon 8 are 2
  tw_check "windows: … a folder goes to the first one" bash -c "! grep -aqF 'filemanager1 folder=$F/C' '$log'"
  kill "$one"; tw_wait_exit "$one" 10; sleep 0.5; local usual; usual=$(saved)
  tw_check "windows: the one of the same moment had both folders" bash -c "grep -q 'Url=file://$F/A' '$XDG_CONFIG_HOME/panerorc' && grep -q 'Url=file://$F/B' '$XDG_CONFIG_HOME/panerorc'"
  tw_start "$F/E"
  tw_check "windows: the first one closed: the second one takes it" soon 8 shown "ui: filemanager1 folder=$F/E tab=new" "$log"
  soon 8 shown "shows file://$F/E" "$log"; sleep 0.5
  # the menu's New Window (KDE's own D-Bus access to the main window's actions)
  gdbus call --session --dest "$APP" --object-path /panero/MainWindow_1 --method org.kde.KMainWindow.activateAction new_window >/dev/null 2>&1
  tw_check "windows: File › New Window starts one with the same folders" soon 10 pgrep -xf "$(readlink -f "$TW_STAGE/usr/bin/panero") --new-window --left=file://$F/D --right=file://$F/E"
  soon 15 two; sleep 1.5
  tw_check "windows: … inside the edges of the one it came from" beside
  local third; third=$(pgrep -xf "$(readlink -f "$TW_STAGE/usr/bin/panero") --new-window --left=file://.*" | tail -1)
  tw_shot windows-1; [ -n "$third" ] && { TW_PIDS+=("$third"); kill "$third"; tw_wait_exit "$third" 10; }
  tw_check "windows: closing it does not make the next Panero smaller" bash -c "[ -n '$usual' ] && [ '$(saved)' = '$usual' ]"
  # a Panero that does not answer
  kill -STOP "$two"
  tw_start "$F/G"; local own=$TW_PID; log=$TW_LOG
  tw_check "windows: a Panero that does not answer is not waited for" soon 20 shown "shows file://$F/G" "$log"
  kill -CONT "$two"; sleep 0.5; kill "$two" "$own"; tw_wait_exit "$two" 10; tw_wait_exit "$own" 10
}

for c in $CASES; do "case_$c"; done
tw_finish
