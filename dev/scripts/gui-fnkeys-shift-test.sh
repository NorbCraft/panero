#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: the function-key bar's Shift layer (the owner's wish on
# 0.6.0~dev.3). Shift held alone shows the Shift+F commands; letting it go
# brings the normal keys back; a capital typed quickly or Shift+arrows do not
# change the bar; every key keeps its place (an F key without a Shift command
# is empty); a click on a Shift key runs its command.
#
#   dev/scripts/gui-fnkeys-shift-test.sh [light|dark]   (pictures: build/fnkeys-shift-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
THEME="${1:-light}"
tw_setup fnkeys-shift
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
[ "$THEME" = dark ] && printf '\n[Panero Appearance]\nTheme=2\n' >> "$XDG_CONFIG_HOME/panerorc"
L="$TW_HOME/Data/L"; R="$TW_HOME/Data/R"
rm -rf "$TW_HOME/Data"; mkdir -p "$L" "$R"
for f in alpha beta gamma; do echo "$f" > "$L/$f.txt"; done

tw_start --left="$L" --right="$R"
W=$(tw_main_window 20)
tw_check "the main window opened" test -n "$W"
sleep 2
eval "$(xdotool getwindowgeometry --shell "$W")"
xdotool mousemove $((X + 700)) $((Y + 300)) click 1; sleep 0.5
has() { grep -q "$1" "$TW_LOG"; }
count() { grep -c "$1" "$TW_LOG"; }
WANT='ui: fnkeys shift: Multi-Rename F2|View… F3|New File F4|Copy Later F5|Move Later F6||Delete F8|$'

# 1. Shift held: the Shift layer
xdotool keydown shift; sleep 0.8
tw_check "Shift held: the bar shows the Shift+F commands" bash -c "grep -q '$WANT' '$TW_LOG'"
tw_shot "$THEME-01-shift-layer" "$W"
convert "$TW_SHOTS/$THEME-01-shift-layer.png" -gravity south -crop 0x56+0+0 +repage "$TW_SHOTS/$THEME-01-shift-bar.png" 2>/dev/null
xdotool keyup shift; sleep 0.5
tw_check "Shift let go: the normal keys again" has 'ui: fnkeys shift off'
tw_shot "$THEME-02-normal" "$W"
convert "$TW_SHOTS/$THEME-02-normal.png" -gravity south -crop 0x56+0+0 +repage "$TW_SHOTS/$THEME-02-normal-bar.png" 2>/dev/null

# 2. a quick Shift with another key (a capital in quick search, Shift+arrows): no layer
ON=$(count 'ui: fnkeys shift:')
xdotool key shift+Down shift+Down; sleep 0.6
xdotool key Escape; sleep 0.3
tw_check "Shift+arrows do not change the bar" test "$(count 'ui: fnkeys shift:')" -eq "$ON"

# 3. a click on a Shift key runs its command: Shift+F4 asks for a new text file
xdotool keydown shift; sleep 0.8
AT=$(grep -o 'ui: fnkeys keys at .*' "$TW_LOG" | tail -1 | awk '{print $7}')   # the third key (New File)
xdotool mousemove "${AT%,*}" "${AT#*,}" click 1; sleep 1.2
xdotool keyup shift; sleep 1
tw_check "a click on New File (Shift+F4) asks for the file's name" has 'ui: popup .*heading="New text file'
xdotool key Escape; sleep 0.8
tw_check "after the pop-up the bar shows the normal keys" bash -c "tail -n 30 '$TW_LOG' | grep 'ui: fnkeys' | tail -1 | grep -q 'shift off'"

# 4. a wide window: the Shift keys have room for their F keys
xdotool windowmove "$W" 0 0; xdotool windowsize "$W" 1560 900; sleep 1.5
xdotool mousemove 700 300 click 1; sleep 0.5   # no window manager: the click makes it the active window again
xdotool keydown shift; sleep 0.8
tw_shot "$THEME-03-shift-wide" "$W"
convert "$TW_SHOTS/$THEME-03-shift-wide.png" -gravity south -crop 0x56+0+0 +repage "$TW_SHOTS/$THEME-03-shift-wide-bar.png" 2>/dev/null
xdotool keyup shift; sleep 0.5
tw_check "a wide window: the Shift keys show their keys too" bash -c "grep -q 'ui: fnkeys shift detail=full' '$TW_LOG'"

echo "--- the bar's traces:"; grep 'ui: fnkeys' "$TW_LOG" | tail -6
tw_finish
