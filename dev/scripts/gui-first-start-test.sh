#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: the first-start assistant (D-057 FS1, TOOLS-SPEC §7) in a private
# Xvfb session with a throwaway HOME (build/first-start-home):
# - a new profile gets the assistant, step 1 of 6; Next waits for a way of
#   working; the commander card, Dark, a pinned folder left out, Add Cloud once
#   the window is open; Skip keeps a step's defaults; Start Panero;
# - the choices are in panerorc, the sidebar pins the others, Add Cloud opens;
# - Set Up Later on a new profile starts at once with the defaults (the first
#   step's default: "Two panels", a click selects);
# - Help › Welcome Assistant shows the steps with the current choices;
# - step 5 shows the tools on (they open their files from the first start, D-063,
#   D-064) and folders off; skipped, the first start's defaults apply; a box
#   turned off there stays off.
#   dev/scripts/gui-first-start-test.sh   (pictures: build/first-start-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup first-start
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1
unset PANERO_NO_FIRST_START_ASSISTANT
RC="$XDG_CONFIG_HOME/panerorc"
for d in Desktop Documents Downloads Music Pictures Videos; do mkdir -p "$TW_HOME/$d"; done

k() { xdotool key --clearmodifiers --delay 80 "$@"; sleep 0.5; }
rcvalue() { kreadconfig5 --file "$RC" --group "$1" --key "$2"; }
assistant() { xdotool search --name '^Welcome to Panero$' 2>/dev/null | head -1; }
focus_assistant() { local w; w=$(assistant); [ -n "$w" ] && xdotool windowfocus --sync "$w" 2>/dev/null; sleep 0.3; }
wait_line() { # pattern [tries]: a line in the newest run's log
  for _ in $(seq 1 "${2:-40}"); do grep -q -- "$1" "$TW_LOG" 2>/dev/null && return 0; sleep 0.25; done; return 1
}
new_profile() { rm -f "$RC" "$XDG_CONFIG_HOME/mimeapps.list"; }

# --- 1. a new profile: the steps --------------------------------------------------------
new_profile
tw_start --left="$TW_HOME" --right="$TW_HOME"
tw_check "a new profile opens the assistant at step 1 of 6" wait_line "ui: first start step 1 of 6" 60
sleep 1; focus_assistant
tw_shot 01-working
k Return
sleep 0.5
tw_check "… Next waits for a way of working" bash -c "! grep -q 'ui: first start step 2 of 6' '$TW_LOG'"
k Right space                    # the second card (arrows move between the cards): two panels, commander
k Return
tw_check "Next goes to the look" wait_line "ui: first start step 2 of 6"
k Right Right                    # System › Light › Dark
sleep 0.4
tw_shot 02-look
k Return
tw_check "… then the folders" wait_line "ui: first start step 3 of 6"
k Tab Tab Tab Tab Tab space      # Home, Desktop, Documents, Downloads, Pictures, Music: Music off
sleep 0.4
tw_shot 03-folders
k Return
tw_check "… then cloud drives" wait_line "ui: first start step 4 of 6"
k Tab space                      # Connect a cloud drive when Panero opens
sleep 0.4
tw_shot 04-cloud
k Return
tw_check "… then what opens with Panero" wait_line "ui: first start step 5 of 6"
tw_check "… the tools on (the first start's defaults), folders off" \
  wait_line "ui: first start open with folders=0 photos=1 pdf=1 player=1"
sleep 0.4
tw_shot 05-open-with
k alt+s                          # Skip: the first start's defaults
tw_check "Skip goes to the last step" wait_line "ui: first start step 6 of 6"
tw_check "… and is remembered as skipped" wait_line "ui: first start skipped step=5"
sleep 0.4
tw_shot 06-ready
k Return                         # Start Panero
tw_check "Start Panero saves the confirmed steps" wait_line "ui: first start saved steps=1,2,3,4"
win=$(tw_main_window 30)
tw_check "the main window opens" test -n "$win"
sleep 2
tw_check "the commander card: mouse selection 5" test "$(rcvalue 'Look&Feel' 'Mouse Selection')" = 5
tw_check "Dark" test "$(rcvalue 'Panero Appearance' Theme)" = 2
tw_check "Music left out of the pins" bash -c "grep 'ui: pins' '$TW_LOG' | tail -1 | grep -q 'Documents' && ! grep 'ui: pins' '$TW_LOG' | tail -1 | grep -q 'Music'"
tw_check "… remembered for the sidebar" grep -q "file://$TW_HOME/Music" <<<"$(rcvalue 'Panero Pins' 'Left Out Defaults')"
tw_check "the skipped step: the tools open their files, folders stay with the desktop" \
  bash -c "for _ in \$(seq 1 40); do grep -q '^application/pdf=io.github.norbcraft.panero.pdf.desktop' '$XDG_CONFIG_HOME/mimeapps.list' 2>/dev/null && break; sleep 0.25; done
           grep -q '^application/pdf=io.github.norbcraft.panero.pdf.desktop' '$XDG_CONFIG_HOME/mimeapps.list' && ! grep -q '^inode/directory=.*panero' '$XDG_CONFIG_HOME/mimeapps.list'"
tw_check "Add Cloud opens once the window is there" bash -c "for _ in \$(seq 1 40); do xdotool search --name '^Add Cloud' >/dev/null 2>&1 && exit 0; sleep 0.25; done; exit 1"
sleep 0.6
tw_shot 07-add-cloud
xdotool windowfocus --sync "$(xdotool search --name '^Add Cloud' | head -1)" 2>/dev/null; k Escape
tw_check "… only once (the flag is gone)" test -z "$(rcvalue Panero 'Connect Cloud After Start')"
tw_check "the assistant is remembered" test "$(rcvalue Panero 'First Start Assistant Shown')" = true

# --- 2. Help › Welcome Assistant: the current choices ------------------------------------
gdbus call --session --dest io.github.norbcraft.panero --object-path /panero/MainWindow_1 \
  --method org.kde.KMainWindow.activateAction "panero first start" >/dev/null 2>&1 &
sleep 1
tw_check "Help › Welcome Assistant opens it again" bash -c "for _ in \$(seq 1 40); do [ \$(grep -c 'ui: first start step 1 of 6' '$TW_LOG') -ge 2 ] && exit 0; sleep 0.25; done; exit 1"
focus_assistant
k Return                         # the current way of working is chosen: Next works at once
tw_check "… with the current way of working chosen" bash -c "for _ in \$(seq 1 20); do [ \$(grep -c 'ui: first start step 2 of 6' '$TW_LOG') -ge 2 ] && exit 0; sleep 0.25; done; exit 1"
sleep 0.4
tw_shot 08-help
k alt+l                          # Cancel (from Help)
sleep 1
tw_check "Cancel closes it without saving" test "$(grep -c 'ui: first start saved' "$TW_LOG")" -eq 1

# --- 3. Set Up Later: a new profile with the defaults ------------------------------------
kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 15   # only the Panero this test started
new_profile
tw_start --left="$TW_HOME" --right="$TW_HOME"
tw_check "a new profile again: the assistant" wait_line "ui: first start step 1 of 6" 60
sleep 1; focus_assistant
k alt+l                          # Set Up Later
tw_check "Set Up Later starts at once, nothing saved" wait_line "ui: first start saved steps=none"
win=$(tw_main_window 30)
tw_check "… the main window opens" test -n "$win"
sleep 2
tw_check "… the default pins (Music too)" bash -c "grep 'ui: pins' '$TW_LOG' | tail -1 | grep -q 'Music'"
tw_check "… \"Two panels\": a click selects (Q6 of p30-dev1)" test "$(rcvalue 'Look&Feel' 'Mouse Selection')" = 0
tw_check "… the assistant is remembered" test "$(rcvalue Panero 'First Start Assistant Shown')" = true

# --- 4. step 5 confirmed with Panero PDF turned off -------------------------------------
kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 15
new_profile
tw_start --left="$TW_HOME" --right="$TW_HOME"
tw_check "a new profile: the assistant" wait_line "ui: first start step 1 of 6" 60
sleep 1; focus_assistant
k space                          # the first card
k Return; wait_line "ui: first start step 2 of 6"
k Return; wait_line "ui: first start step 3 of 6"
k Return; wait_line "ui: first start step 4 of 6"
k Return
tw_check "… step 5" wait_line "ui: first start step 5 of 6"
k Tab Tab space                  # folders, Photos, PDF: PDF off
k Return
tw_check "… saved with PDF off" bash -c "for _ in \$(seq 1 20); do grep -q 'ui: first start step 6 of 6' '$TW_LOG' && exit 0; sleep 0.25; done; exit 1"
k Return                         # Start Panero
tw_check "… step 5 saved: PDF off, Photos and the Player on" \
  wait_line "ui: first start open with saved folders=0 photos=1 pdf=0 player=1"
win=$(tw_main_window 30)
sleep 4                          # the first start's defaults come 2 s after the window
tw_check "… PDFs stay with the desktop's program, Photos and the Player are Panero's" \
  bash -c "! grep -q '^application/pdf=io.github.norbcraft.panero.pdf' '$XDG_CONFIG_HOME/mimeapps.list' && grep -q '=io.github.norbcraft.panero.player.desktop' '$XDG_CONFIG_HOME/mimeapps.list' && grep -q '=io.github.norbcraft.panero.imageviewer.desktop' '$XDG_CONFIG_HOME/mimeapps.list'"
tw_check "… remembered as the user's answer" test "$(rcvalue 'Panero Integration' 'Default Program pdf')" = false

cp "$TW_LOG" "$TW_ROOT/build/first-start-test.log" 2>/dev/null
tw_finish
