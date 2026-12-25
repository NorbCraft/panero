#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Tools > Advanced Search for a text in a folder with a named pipe: the pipe is passed
# over; reading it waits for ever (review 8-16).
#
#   dev/scripts/gui-advanced-search-test.sh
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup "findtext"
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
F="$TW_HOME/files"; rm -rf "$F"; mkdir -p "$F"
echo "hello there" > "$F/a.txt"; mkfifo "$F/pipe"; echo "hello again" > "$F/z.txt"; echo "nothing" > "$F/n.txt"
key() { xdotool key --clearmodifiers "$@"; sleep 0.4; }
answers() { timeout 5 gdbus call --session --dest io.github.norbcraft.panero --object-path /Tools --method io.github.norbcraft.panero.Tools.available >/dev/null 2>&1; }

tw_start --left="$F" --right="$TW_HOME"
main=$(tw_main_window); xdotool windowfocus "$main"; sleep 1.5
tw_check "Panero answers" answers
key ctrl+s; w=$(tw_wait_window '^Search' 6)
tw_check "Advanced Search opens" test -n "$w"
xdotool windowfocus "$w"; sleep 0.4; key alt+t; xdotool type --delay 20 hello; sleep 0.3; tw_shot 1-asked "$w"
key Return; sleep 1.5
tw_check "the search ends although there is a named pipe" answers
tw_shot 2-found "$w"
tw_check "… and has found both files with the text" grep -aq 'ui: advanced search found=2' "$TW_LOG"
key Escape; tw_check "… and the window can be closed" tw_gone '^Search' 5
tw_finish
