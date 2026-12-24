#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: something changes while the user is in the middle of something (review 8-2
# to 8-5, 8-7). Panero must live, and act on what the user saw.
#
#   slow    a slow drive (lib/shims/slowdir.c): a right-click, a middle click and Enter on
#           a file while its folder is read again; tabs closed with a quick Ctrl+W.
#   watch   another program changes the folder: during F2, with a file's menu open, and
#           with the menu of a Recent entry open.
#
#   dev/scripts/gui-meanwhile-test.sh slow|watch     (pictures: build/meanwhile-*-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
PART=${1:-slow}
tw_setup "meanwhile-$PART"
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_SEARCH_NO_INDEX=1 XDG_CURRENT_DESKTOP=GNOME
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false
L="$TW_HOME/L"; R="$TW_HOME/R"; mkdir -p "$L" "$R"
k() { xdotool key --clearmodifiers --delay 40 "$@"; sleep "${KS:-0.3}"; }
ty() { xdotool type --delay 15 "$1"; sleep 0.3; }
seen() { grep -ac -- "$1" "$TW_LOG"; }
wait_more() { # pattern before-count [tenths of a second]
  local i
  for ((i = 0; i < ${3:-50}; i++)); do [ "$(seen "$1")" -gt "$2" ] && return 0; sleep 0.1; done; return 1
}
start() { # left right [library]: Panero, WIN and its place W_X, W_Y
  LD_PRELOAD="${3:-}" tw_start --left="$1" --right="$2"
  WIN=$(tw_main_window 30)
  wait_more "ui: panel right shows" 0 100; sleep 1
  eval "$(xdotool getwindowgeometry --shell "$WIN" | sed 's/^/W_/')"
  xdotool windowfocus "$WIN" 2>/dev/null
}
stop() { kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 8 || kill -9 "$TW_PID" 2>/dev/null; wait "$TW_PID" 2>/dev/null; }
# the first row of the left panel's list (the columns' trace: x and y of the first row)
first_row() {
  local t; t=$(grep -a 'ui: columns view=' "$TW_LOG" | sed 's/.* x=\([0-9]*\) y=\([0-9]*\) .*/\1 \2/' | sort -n | head -1)
  ROW_X=$((${t% *} + 60)); ROW_Y=$((${t#* } + 45)) # (below the heading)
}
row() { echo $((ROW_Y + 24 * $1)); } # 0 = "..", then the entries

if [ "$PART" = slow ]; then
  SLOW=$(tw_shim slowdir); tw_check "the slow drive's library builds" test -s "$SLOW"
  B="$XDG_CACHE_HOME/panero/mounts/SLOWDRIVE" # (Panero reads folders below panero/mounts as a cloud drive's)
  mkdir -p "$B/Docs/sub"; for f in a b c; do echo "$f" > "$B/Docs/$f.txt"; done
  export SLOW_MS=2500
  # 8-2: the files are still there while the folder is read again; each way once
  for mode in right middle compare; do
    start "$B/Docs" "$R" "$SLOW"
    wait_more "ui: panel left shows file://$B/Docs ok=1" 0 80
    sleep 1; first_row
    xdotool mousemove "$ROW_X" "$(row 2)" click 1; sleep 0.4
    before=$(seen "ui: panel left shows file://$B/Docs")
    KS=0.05 k ctrl+r; sleep 0.8
    [ "$(seen "ui: panel left shows file://$B/Docs")" -eq "$before" ] || echo "NOTE  $mode: the folder was read before the click"
    case $mode in
      right) xdotool mousedown 3; sleep 1; xdotool mouseup 3 ;;
      middle) xdotool click 2 ;;
      compare) k alt+shift+c ;;
    esac
    sleep 0.6; tw_shot "slow-$mode"
    tw_check "Panero lives after $mode while the folder is read again" tw_alive "$TW_PID"
    [ $mode = right ] && tw_check "… and the menu is there" grep -aq "ui: menu file:.*" "$TW_LOG"
    stop
  done
  # 8-3: five tabs of the drive, as a saved session has them; Ctrl+W three times, quickly
  for n in 1 2 3 4 5; do mkdir -p "$B/D$n"; echo x > "$B/D$n/f$n.txt"; done
  export SLOW_MS=1500
  start "$B/D1,$B/D2,$B/D3,$B/D4,$B/D5" "$R" "$SLOW"
  wait_more "ui: panel left shows file://$B/D" 0 80; sleep 1.5; first_row
  xdotool mousemove "$ROW_X" $((ROW_Y + 300)) click 1; sleep 0.4
  xdotool key --delay 120 ctrl+w ctrl+w ctrl+w
  sleep 4; tw_shot slow-tabs
  tw_check "Panero lives after three quick Ctrl+W on tabs of a slow drive" tw_alive "$TW_PID"
  tw_check "… and the tab left shows its folder" bash -c "tail -c 4000 '$TW_LOG' | grep -aq 'ui: panel left shows file://$B/D[0-9] ok=1'"
  stop
else
  WATCH=$(tw_watch_shim)
  [ -n "$WATCH" ] && echo "      no file watcher is free: with the stand-in"
  # 8-4: F2, a half-typed name, another program writes into the folder, the rest of the name
  for f in alpha beta gamma delta zeta; do echo $f > "$L/$f.txt"; done
  start "$L" "$R" "$WATCH"; first_row
  xdotool mousemove "$ROW_X" "$(row 1)" click 1; sleep 0.8
  k F2; sleep 0.4; ty "new na"
  echo download > "$L/download.part"; sleep 1.5; tw_shot watch-rename-1
  early=$([ -e "$L/alpha.txt" ] && [ ! -e "$L/new na" ] && echo yes)
  ty "me"; tw_shot watch-rename-2; k Return; sleep 1.2; tw_shot watch-rename-3
  tw_check "a file that appears during F2: the whole name typed is the new name ($(ls "$L" | tr '\n' ' '))" test -e "$L/new name" -a ! -e "$L/alpha.txt"
  tw_check "… nothing was renamed when the file came" test "$early" = yes
  tw_check "… and the new file is shown then" wait_more "ui: folder read after it was put off" 0
  # Esc: nothing is renamed, and the change comes too
  before=$(seen "ui: folder read after it was put off")
  xdotool mousemove "$ROW_X" "$(row 1)" click 1; sleep 0.8
  k F2; sleep 0.4; ty "other"; echo more > "$L/download2.part"; sleep 1; k Escape
  tw_check "Esc after such a change: the change is shown" wait_more "ui: folder read after it was put off" "$before"
  tw_check "… and nothing is renamed ($(ls "$L" | tr '\n' ' '))" test ! -e "$L/other" -a "$(ls "$L" | wc -l)" = 7
  tw_shot watch-rename-4
  stop

  # 8-5: a file's menu is open when that file goes away: its entries never take another file
  for entry in "Move to Trash" "Compress…"; do
    rm -rf "${L:?}" "$XDG_DATA_HOME/Trash"; mkdir -p "$L"; for f in a b c d; do echo $f > "$L/$f.txt"; done
    start "$L" "$R" "$WATCH"; first_row
    xdotool mousemove "$ROW_X" "$(row 2)" click 1; sleep 0.4
    xdotool mousedown 3; sleep 0.9; xdotool mouseup 3; sleep 0.5
    index=$(grep -a 'ui: menu file:' "$TW_LOG" | tail -1 | sed 's/^.*ui: menu file: //' | tr '|' '\n' | grep -v -e '^---$' -e '^Marked:' | grep -nxF "$entry" | head -1 | cut -d: -f1)
    tw_check "the menu of b.txt has $entry" test -n "$index"
    mv "$L/b.txt" "$TW_HOME/elsewhere-b.txt"; sleep 1.5
    for _ in $(seq 1 "${index:-1}"); do xdotool key Down; sleep 0.06; done
    k Return; sleep 1.5; tw_shot "watch-menu-${entry%% *}"
    tw_check "$entry in the menu of a file that is gone says that the folder has changed" grep -aq 'ui: menu target gone' "$TW_LOG"
    tw_check "… and takes no other file ($(ls "$L" | tr '\n' ' '))" \
      test "$(ls "$L" | tr '\n' ' ')" = "a.txt c.txt d.txt " -a -z "$(ls "$XDG_DATA_HOME/Trash/files" 2>/dev/null)"
    stop
  done

  # 8-7: the menu of a Recent entry is open when the list changes
  rm -rf "${L:?}"; mkdir -p "$L"; echo x > "$L/one.txt"; echo y > "$L/two.txt"
  now() { date -u +%Y-%m-%dT%H:%M:%S.123456Z; }
  used() { # files: the desktop's list of recently used files, as another program writes it
    local f x="$XDG_DATA_HOME/recently-used.xbel"
    { echo '<?xml version="1.0" encoding="UTF-8"?><xbel version="1.0">'
      for f in "$@"; do echo "<bookmark href=\"file://$f\" added=\"$(now)\" modified=\"$(now)\" visited=\"$(now)\"/>"; done
      echo '</xbel>'; } > "$x.new"; mv "$x.new" "$x"
  }
  mkdir -p "$XDG_DATA_HOME"; used "$L/one.txt" "$L/two.txt"
  start "$L" "$R" "$WATCH"
  for _ in $(seq 1 40); do xy=$(grep -a 'ui: recent section' "$TW_LOG" | tail -1 | grep -o -- ' one.txt=[0-9]*,[0-9]*' | cut -d= -f2); [ -n "$xy" ] && break; sleep 0.1; done
  tw_check "one.txt is in the Recent list" test -n "$xy"
  xdotool mousemove "${xy%,*}" "${xy#*,}"; sleep 0.3; xdotool click 3; sleep 0.8
  before=$(seen 'ui: recent [0-9]')
  used "$L/two.txt"; wait_more 'ui: recent [0-9]' "$before" 40; sleep 0.5
  k Down; k Return; sleep 1.2; tw_shot watch-recent
  tw_check "Panero lives after Open in the menu of a Recent entry that changed" tw_alive "$TW_PID"
  stop
fi
tw_finish
