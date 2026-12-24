#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test (Xvfb, a local folder as the "cloud" through an rclone alias): a pinned
# folder of a cloud drive that is not connected yet, as after every sign-in. A click
# connects the drive and opens the folder; "is not available" is not said (review 8-14).
#
#   dev/scripts/gui-cloud-pin-test.sh   (pictures: build/cloud-pin-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup cloud-pin
unset SESSION_MANAGER
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
DATA="$TW_HOME/clouddata"; mkdir -p "$DATA/Documents" "$TW_HOME/Here"; echo x > "$DATA/Documents/a.txt"
C="$XDG_CONFIG_HOME/panero/cloud"; mkdir -p "$C"; chmod 700 "$C"
printf '[TestDrive]\ntype = alias\nremote = %s\n' "$DATA" > "$C/rclone.conf"; chmod 600 "$C/rclone.conf"
MNT="$XDG_RUNTIME_DIR/panero-cloud/TestDrive"
RC="$XDG_CONFIG_HOME/panerorc"
kwriteconfig5 --file "$RC" --group "Panero Pins" --key Urls "file://$TW_HOME/Here,file://$MNT/Documents"
kwriteconfig5 --file "$RC" --group "Panero Pins" --key Labels "Here,CloudDocs"
kwriteconfig5 --file "$RC" --group "Panero Navigation" --key Visible true

tw_start --left="$TW_HOME" --right="$TW_HOME"
main=$(tw_main_window); sleep 2; xdotool windowfocus "$main"
tw_check "Panero's window" test -n "$main"
tw_check "… the drive is not connected yet" bash -c "! mountpoint -q '$MNT'"
at=$(grep -a 'ui: recent section' "$TW_LOG" | tail -1 | grep -o 'pinned=[0-9]*,[0-9]*' | cut -d= -f2)
tw_check "the sidebar says where Pinned is ($at)" test -n "$at"
# the rows below the section's title: Here, CloudDocs
xdotool mousemove $((${at%,*} + 20)) $((${at#*,} + 50)) click 1
shown() { local i; for ((i = 0; i < 60; i++)); do grep -aq "ui: panel .* shows file://$MNT/Documents" "$TW_LOG" && return 0; sleep 0.25; done; return 1; }
tw_check "a click opens the pinned folder" shown
tw_shot 1-clicked
tw_check "… without a question" bash -c "! grep -a 'ui: popup' '$TW_LOG' | grep -qi 'pinned\|available'"
tw_check "… and the drive is connected" mountpoint -q "$MNT"
kill "$TW_PID"; tw_wait_exit "$TW_PID" 12 || kill -9 "$TW_PID"
for _ in $(seq 1 20); do mountpoint -q "$MNT" || break; sleep 0.25; done
mountpoint -q "$MNT" && fusermount3 -u "$MNT"
tw_finish
