#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: Settings do only what was asked (review 4-8, 8-11, 10-3).
#
#   pages    every page of Settings opened and left again: nothing was changed, so nothing
#            is asked and nothing is written.
#   restart  "Restart" after a new look, stopped by a text that is not saved: the next quit
#            is only a quit, Panero does not start again.
#   recent   Recent is hidden: folders and files used are not written down, and what was
#            there is gone.
#
#   dev/scripts/gui-settings-keep-test.sh pages|restart|recent   (pictures: build/settings-*-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
PART=${1:-pages}
tw_setup "settings-$PART"
unset SESSION_MANAGER
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
RC="$XDG_CONFIG_HOME/panerorc"
F="$TW_HOME/files"; rm -rf "$F"; mkdir -p "$F/private stuff"; echo x > "$F/note.txt"
k() { xdotool key --clearmodifiers "$@"; sleep "${KS:-0.4}"; }
seen() { grep -ac -- "$1" "$TW_LOG"; }
wait_more() { # pattern before-count [tenths of a second]
  local i
  for ((i = 0; i < ${3:-60}; i++)); do [ "$(seen "$1")" -gt "$2" ] && return 0; sleep 0.1; done; return 1
}
start() { tw_start --left="$F" --right="$F"; main=$(tw_main_window); sleep 1.5; xdotool windowfocus "$main"; xdotool mousemove 500 600 click 1; sleep 0.4; }
settings() { k ctrl+comma; S=$(tw_wait_window '^Settings' 10); [ -n "$S" ] && sleep 1 && xdotool windowfocus "$S" && sleep 0.3 && eval "$(xdotool getwindowgeometry --shell "$S" | sed "s/^/S_/")"; }

if [ "$PART" = pages ]; then
  start
  tw_check "Settings open" settings
  xdotool mousemove $((S_X + 100)) $((S_Y + 28)) click 1; sleep 0.4 # the first page in the list
  for _ in $(seq 1 30); do KS=0.15 k Down; done; sleep 0.5
  tw_shot 1-last-page "$S"
  pages=$(grep -a "ui: settings left" "$TW_LOG" | awk '{print $4}' | sort -u | wc -l)
  tw_check "every page was shown and left ($pages)" test "$pages" -ge 14
  tw_check "none says that it was changed" bash -c "! grep -a 'ui: settings left' '$TW_LOG' | grep -q 'changed=1'"
  tw_check "… and nothing is asked" bash -c "! grep -aq 'ui: popup' '$TW_LOG'"
  k Escape; tw_gone '^Settings' 5
  kill "$TW_PID"; tw_wait_exit "$TW_PID" 8
  tw_check "nothing was written for the mouse" bash -c "! grep -q 'Custom Selection Mode' '$RC'"

elif [ "$PART" = restart ]; then
  # who runs in this test's home
  mine() { local p; for p in $(pgrep -x panero); do tr '\0' '\n' < "/proc/$p/environ" 2>/dev/null | grep -qx "HOME=$TW_HOME" && echo "$p"; done; }
  start
  k ctrl+Home; "$TW_STAGE/usr/bin/panero" --tool=text "$F/note.txt" >/dev/null 2>&1
  T=$(tw_wait_window 'note.txt' 10); tw_check "a text is open" test -n "$T"
  xdotool windowfocus "$T"; sleep 0.4; xdotool type "new words "; sleep 0.4
  xdotool windowraise "$main" windowfocus "$main"; sleep 0.4
  tw_check "Settings open" settings
  xdotool mousemove $((S_X + 510)) $((S_Y + 117)) click 1; sleep 0.8; k Down Return; sleep 0.4 # Appearance: Light
  xdotool mousemove $((S_X + S_WIDTH - 150)) $((S_Y + S_HEIGHT - 37)) click 1 # Apply
  tw_check "it asks for a restart" wait_more 'ui: popup.*heading="Restart' 0
  sleep 0.5; tw_shot 1-restart; "$TW_ROOT/dev/scripts/xfocus-top.sh"; sleep 0.2
  k Return
  tw_check "the text that is not saved stops it" wait_more 'ui: popup.*note.txt' 0
  sleep 0.5; tw_shot 2-unsaved; "$TW_ROOT/dev/scripts/xfocus-top.sh"; sleep 0.2
  k Escape; sleep 1
  tw_check "Cancel: Panero stays" tw_alive "$TW_PID"
  T=$(tw_wait_window 'note.txt' 5); xdotool windowraise "$T" windowfocus "$T"; sleep 0.3; k ctrl+z; k ctrl+z; k ctrl+s; sleep 0.6
  xdotool windowraise "$main" windowfocus "$main"; sleep 0.4; k F10
  "$TW_ROOT/dev/scripts/xfocus-top.sh"; sleep 0.2; tw_alive "$TW_PID" && [ "$(seen 'ui: popup')" -gt 2 ] && k Return
  tw_check "later: a normal quit" tw_wait_exit "$TW_PID" 10
  sleep 3
  again=$(mine)
  tw_check "… and Panero does not start again" test -z "$again"
  for p in $again; do kill "$p"; done # started by this test

else
  start
  recorded() { grep -aq "private\|note.txt" "$RC"; }
  group() { sed -n '/^\[Panero Recent\]/,/^\[/p' "$RC"; }
  xdotool type --delay 60 "private"; sleep 0.4; k Return; sleep 1.2; k BackSpace; sleep 1
  kill "$TW_PID"; tw_wait_exit "$TW_PID" 8
  tw_check "Recent has the folder used" bash -c "$(declare -f group); RC='$RC'; group | grep -q private"
  kwriteconfig5 --file "$RC" --group "Panero Appearance" --key "Show Recent" false
  start
  xdotool type --delay 60 "private"; sleep 0.4; k Return; sleep 1.2
  tw_check "hidden: the folder is opened again" grep -aq "ui: panel .* shows file://.*private" "$TW_LOG"
  k BackSpace; sleep 1
  tw_shot 1-hidden "$main"
  kill "$TW_PID"; tw_wait_exit "$TW_PID" 8
  tw_check "hidden: … nothing is written down, and the list is empty" bash -c "$(declare -f group); RC='$RC'; ! group | grep -q 'private\|files'"
fi
tw_finish
