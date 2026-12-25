#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: a folder of a server (NFS, SMB) that the computer mounted itself and that
# stopped answering (review 8-9). lib/shims/deadserver.c plays the server: every look at
# the folder takes a second and is written down with the thread that waited. The window
# itself must never wait. No real server is used.
#   dev/scripts/gui-dead-server-test.sh   (pictures: build/dead-server-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup dead-server
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_SEARCH_NO_INDEX=1
SERVER="$TW_HOME/sleeping-nas"; SHARE="$SERVER/share"; L="$TW_HOME/L"
mkdir -p "$SHARE/Sub" "$L"
for i in 1 2 3; do echo x > "$SHARE/f$i.txt"; done
printf 'text\n' > "$SHARE/README"   # no extension: its type is only in its content
echo here > "$L/here.txt"; ln -s "$SHARE" "$L/link"
# the list of mounts: this computer's root and the server's folder
printf '%s\n' "22 1 8:2 / / rw,relatime - ext4 /dev/sda2 rw" "90 22 0:60 / $SERVER rw,relatime shared:9 - nfs4 nas:/export rw,hard" > "$TW_HOME/mounts"
export PANERO_DEAD_FLAG="$TW_HOME/dead-now" PANERO_DEAD_MS=1000 PANERO_DEAD_MOUNTS="$TW_HOME/mounts"
SHIM=$(tw_shim deadserver); tw_check "the server's stand-in builds" test -n "$SHIM"
start() { LD_PRELOAD="$SHIM" tw_start "$@"; WIN=$(tw_main_window 30); sleep "${SETTLE:-2}"; eval "$(xdotool getwindowgeometry --shell "$WIN" | sed 's/^/W_/')"; }
gui() { grep -ac '^dead: GUI' "$TW_LOG"; }
step() { # name seconds command...: the window must not have waited meanwhile
  local name="$1" wait="$2" before; before=$(gui); shift 2
  "$@"; sleep "$wait"
  tw_check "$name" test "$(gui)" -eq "$before"
  grep -a '^dead: GUI' "$TW_LOG" | tail -n +$((before + 1)) | sort | uniq -c | sed 's/^/        /'
}
k() { xdotool key --clearmodifiers --delay 40 "$@"; }
right() { xdotool mousemove $((W_X + W_WIDTH - 200)) $((W_Y + W_HEIGHT * 2 / 3)) click 1; }
left() { xdotool mousemove $((W_X + W_WIDTH / 2 - 200)) $((W_Y + W_HEIGHT * 2 / 3)) click 1; }

# --- the server answers: the folder is shown like any other ----------------------------------
start --left="$L" --right="$SHARE"
tw_check "the server's folder opens" grep -q "ui: panel right shows file://$SHARE" "$TW_LOG"
left; sleep 0.5   # the window in front: Panero asks a server only then
echo new > "$SHARE/new.txt"
tw_check "a file that comes from elsewhere shows up by itself" bash -c "for i in \$(seq 1 40); do grep -aq 'ui: panel right totals files=5' '$TW_LOG' && exit 0; sleep 0.25; done; exit 1"
tw_shot 01-answers

# --- it stops answering ---------------------------------------------------------------------
touch "$PANERO_DEAD_FLAG"
step "a click into its panel does not wait" 2 right
step "Ctrl+R there does not wait" 3 k ctrl+r
tw_shot 02-reading
step "a click into the other panel does not wait" 2 left
step "Ctrl+R in the other panel does not wait" 2 k ctrl+r
step "going into the folder through a link does not wait" 3 bash -c 'xdotool key ctrl+l; sleep 0.2; xdotool key ctrl+a; xdotool type --delay 10 "$1"; xdotool key Return' _ "$L/link"
step "… nor back" 2 k alt+Left
step "a new tab with it does not wait" 3 bash -c 'xdotool mousemove "$1" "$2" click 1; sleep 0.3; xdotool key ctrl+t' _ $((W_X + W_WIDTH - 200)) $((W_Y + W_HEIGHT * 2 / 3))
rm -f "$PANERO_DEAD_FLAG"; sleep 1.5
kill "$TW_PID"; tw_wait_exit "$TW_PID" 10 || kill -9 "$TW_PID"

# --- a start with it --------------------------------------------------------------------------
touch "$PANERO_DEAD_FLAG"
SETTLE=3 start --left="$L" --right="$SHARE"
tw_check "Panero starts without waiting for it" test "$(gui)" -eq 0
grep -a '^dead: GUI' "$TW_LOG" | sort | uniq -c | sed 's/^/        /'
tw_shot 03-start
rm -f "$PANERO_DEAD_FLAG"
tw_finish
