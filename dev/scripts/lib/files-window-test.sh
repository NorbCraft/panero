# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Shared helper for window tests of the file operations (archives, copies, undo): the two
# panels on the folders $L and $R, below the test's own home. Source it instead of
# tool-window-test.sh:
#
#   source "$(dirname "$0")/lib/files-window-test.sh"
#   fw_setup archive                 # tw_setup, $L and $R
#   fw_start ["$L/sub" ["$R"]]       # Panero, keys to the left panel; window in $W
#   sel notes; keys alt+shift+u      # the cursor on the entry whose name starts like this
#   pop Extract                      # waits for a pop-up with this in its heading, focuses it
#   answer Return                    # keys to it, waits until it is answered
#   settle "ui: …" [tenths]          # waits for one more line like this than at the last `mark`
#   fw_stop                          # ends Panero (tw_finish does too)

source "$(dirname "${BASH_SOURCE[0]}")/tool-window-test.sh"
fw_setup() { # name
  tw_setup "$1"
  unset SESSION_MANAGER
  export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_SEARCH_NO_INDEX=1 XDG_CURRENT_DESKTOP=GNOME
  kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false
  L="$TW_HOME/L"; R="$TW_HOME/R"; TRASH="$XDG_DATA_HOME/Trash/files"
  rm -rf "$L" "$R"; mkdir -p "$L" "$R"
  FW_SEEN=0
}
keys() { xdotool key --clearmodifiers --delay 40 "$@"; sleep "${KS:-0.35}"; }
ty() { xdotool type --delay 25 "$1"; sleep 0.35; }
seen() { grep -acE -- "$1" "$TW_LOG"; }
mark() { FW_SEEN=$(wc -l < "$TW_LOG"); } # what the log says from here on
since() { tail -n "+$((FW_SEEN + 1))" "$TW_LOG" | grep -aE -- "$1"; }
settle() { # pattern [tenths of a second]: it is in the log since the last mark
  local i
  for ((i = 0; i < ${2:-60}; i++)); do since "$1" >/dev/null && return 0; sleep 0.1; done; return 1
}
until_ok() { # tenths-of-a-second command…
  local i n=$1; shift
  for ((i = 0; i < n; i++)); do "$@" >/dev/null 2>&1 && return 0; sleep 0.1; done; return 1
}
fw_start() { # [left [right]]
  tw_start --left="${1:-$L}" --right="${2:-$R}"
  W=$(tw_main_window 30)
  FW_SEEN=0; settle "ui: panel right shows" 100; sleep 0.8
  eval "$(xdotool getwindowgeometry --shell "$W" | sed 's/^/M/')"
  fw_left; mark
}
fw_left() { xdotool windowraise "$W" 2>/dev/null; xdotool windowfocus "$W" 2>/dev/null; xdotool mousemove $((MX + 500)) $((MY + MHEIGHT - 160)) click 1; sleep 0.4; }
fw_stop() { kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 8 || kill -9 "$TW_PID" 2>/dev/null; wait "$TW_PID" 2>/dev/null; }
sel() { keys Home; xdotool type --delay 40 "$1"; sleep 0.5; keys Escape; }
pop() { # text in the heading: the newest pop-up is this one; keys go to it
  local i
  for ((i = 0; i < 80; i++)); do
    since "ui: popup (tone=|answered)" | tail -1 | grep -a "tone=" | grep -qF -- "$1" && break
    sleep 0.1
  done
  [ "$i" -lt 80 ] || { echo "NOTE  no pop-up “$1”; the last one: $(grep -a 'ui: popup' "$TW_LOG" | tail -1)"; return 1; }
  sleep 0.4; "$TW_ROOT/dev/scripts/xfocus-top.sh"; sleep 0.2
}
answer() { # keys: to the pop-up that is open, until it has its answer
  mark; keys "$@"; settle "ui: popup answered" 40; sleep 0.2
  xdotool windowfocus "$W" 2>/dev/null
}
act() { # name of an action (KMainWindow.activateAction), also while it opens a pop-up
  local object
  object=$(gdbus introspect --session --dest io.github.norbcraft.panero --object-path /panero --recurse 2>/dev/null | grep -o '/panero/MainWindow[^ ]*' | head -1)
  gdbus call --session --timeout 2 --dest io.github.norbcraft.panero --object-path "$object" --method org.kde.KMainWindow.activateAction "$1" >/dev/null 2>&1 &
  sleep 0.8
}
