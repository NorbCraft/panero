#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: drives that cannot be mounted or unmounted say why, a drive with a password
# is opened (review 8-15). UDisks2 is a stand-in on the test's own system bus with three
# USB sticks (lib/fake-udisks2.py); the computer's own drives are not seen.
#
#   dev/scripts/gui-drives-test.sh   (pictures: build/drives-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup drives
unset SESSION_MANAGER
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" true
out=$(dbus-daemon --session --fork --print-address=1 --print-pid=1) # stands for the system bus
export DBUS_SYSTEM_BUS_ADDRESS="$(sed -n 1p <<<"$out")"; TW_PIDS+=("$(sed -n 2p <<<"$out")")
M="$TW_HOME/media"; rm -rf "$M"; mkdir -p "$M"
python3 -I "$TW_ROOT/dev/scripts/lib/fake-udisks2.py" "$M" >"$TW_HOME/udisks2.log" 2>&1 & TW_PIDS+=($!)
for _ in $(seq 1 40); do grep -q ready "$TW_HOME/udisks2.log" && break; sleep 0.1; done
tw_check "the three sticks are there" grep -q ready "$TW_HOME/udisks2.log"

k() { xdotool key --clearmodifiers "$@"; sleep 0.4; }
seen() { grep -ac -- "$1" "$TW_LOG"; }
wait_more() { # pattern before-count [tenths of a second]
  local i
  for ((i = 0; i < ${3:-60}; i++)); do [ "$(seen "$1")" -gt "$2" ] && return 0; sleep 0.1; done; return 1
}
place() { grep -a 'ui: drive buttons' "$TW_LOG" | grep -o " $1=[0-9]*,[0-9]*" | tail -1 | cut -d= -f2; }
press() { # button [mouse button]
  local at; at=$(place "$1"); [ -n "$at" ] || return 1
  xdotool windowfocus "$main"; xdotool mousemove "${at%,*}" "${at#*,}" click "${2:-1}"; sleep 0.6
}
toTop() { sleep 0.4; "$TW_ROOT/dev/scripts/xfocus-top.sh"; sleep 0.2; }

tw_start --left="$TW_HOME" --right="$TW_HOME"
main=$(tw_main_window); sleep 2
tw_shot 1-start "$main"
tw_check "each has its button, the one with a password too" test -n "$(place DAMAGED)" -a -n "$(place BUSY)" -a -n "$(place SECRET)"

press DAMAGED
tw_check "a damaged drive: a click says why it does not open" wait_more 'ui: popup.*DAMAGED.*could not be mounted' 0
toTop; tw_shot 2-damaged; k Return

press BUSY 3; tw_shot 3-menu; k Down; k Down; k Down; k Return # Open in Other Panel, Properties, Safely Remove
tw_check "a drive in use: Safely Remove says why it stays" wait_more 'ui: popup.*BUSY.*could not be unmounted' 0
toTop; tw_shot 4-busy; k Return

press SECRET
tw_check "a drive with a password asks for it" wait_more 'ui: popup.*SECRET.*is protected' 0
toTop; tw_shot 5-password; xdotool type --delay 30 wrong; k Return
tw_check "... a wrong one is asked again" wait_more 'ui: popup.*Wrong password for .*SECRET' 0
toTop; xdotool type --delay 30 secret; k Return
tw_check "... the right one opens the drive" wait_more "ui: panel .* shows file://$M/SECRET" 0
sleep 1; tw_shot 6-opened "$main"
names=$(grep -a 'ui: drive buttons' "$TW_LOG" | tail -1 | tr ' ' '\n' | grep -c SECRET)
tw_check "... and is listed once per panel, not a second time ($names)" test "$names" = 1
tw_check "nothing of the password is written down" bash -c "! grep -aq 'secret' '$TW_LOG' '$M/calls.txt'"
tw_finish
