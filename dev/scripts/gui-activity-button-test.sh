#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The Activity button's looks during a real long copy (Settings › Look,
# "Activity Button": ring, progress - the default - or card;
# paneroactivitylooks.h), in light and dark:
# build/activity-looks-shots/<theme>-<look>-{idle,bar,window}.png and
# look-<look>.png. Checks the look each setting gives. Runs the staged build
# under Xvfb with a throw-away home (lib/tool-window-test.sh).
#
#   dev/scripts/gui-activity-button-test.sh
#   PANERO_MOCKUP_LOOKS="card" dev/scripts/gui-activity-button-test.sh
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup activity-looks
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
L="$TW_HOME/Data/L"; R="$TW_HOME/Data/R"
rm -rf "$TW_HOME/Data"; mkdir -p "$L/Holiday photos" "$R"
# a copy that runs long enough: many small files
python3 -I -c "
import os, sys
d = sys.argv[1]
for i in range(int(sys.argv[2])):
    with open(os.path.join(d, 'IMG_%05d.jpg' % i), 'wb') as f:
        f.write(os.urandom(4096))
" "$L/Holiday photos" "${PANERO_MOCKUP_FILES:-80000}"
BASE="$XDG_CONFIG_HOME/panerorc.base"
cp "$XDG_CONFIG_HOME/panerorc" "$BASE"

# "default" writes no setting: the button must be "progress" (C)
LOOKS=${PANERO_MOCKUP_LOOKS:-default ring card}
for THEME in light dark; do
  for LOOK in $LOOKS; do
    cp "$BASE" "$XDG_CONFIG_HOME/panerorc"
    {
      printf '\n[Panero Appearance]\n'
      [ "$THEME" = dark ] && printf 'Theme=2\n'
      [ "$LOOK" != default ] && printf 'Activity Button=%s\n' "$LOOK"
    } >> "$XDG_CONFIG_HOME/panerorc"
    case $LOOK in ring) WANT=b ;; card) WANT=d ;; *) WANT=c ;; esac
    rm -rf "$R/Holiday photos"
    tw_start --left="$L" --right="$R"
    W=$(tw_main_window 20)
    [ -n "$W" ] || { echo "FAIL  no main window ($THEME $LOOK)"; continue; }
    sleep 2
    eval "$(xdotool getwindowgeometry --shell "$W")"
    xdotool mousemove $((X + 500)) $((Y + 300)) click 1; sleep 0.5
    timeout 5 import -window root "$TW_SHOTS/full.png"
    convert "$TW_SHOTS/full.png" -crop 560x52+$((X + WIDTH - 560))+$((Y)) +repage "$TW_SHOTS/$THEME-$LOOK-idle.png"
    xdotool key Home; sleep 0.3; xdotool key Down; sleep 0.3
    xdotool key F5; sleep 1.5; xdotool key Return; sleep 2.5
    xdotool key Escape; sleep 2   # the flyout that opened for the copy
    timeout 5 import -window root "$TW_SHOTS/full.png"
    convert "$TW_SHOTS/full.png" -crop 560x52+$((X + WIDTH - 560))+$Y +repage "$TW_SHOTS/$THEME-$LOOK-bar.png"
    convert "$TW_SHOTS/full.png" -crop "${WIDTH}x${HEIGHT}+$X+$Y" +repage "$TW_SHOTS/$THEME-$LOOK-window.png"
    tw_check "$THEME $LOOK: the button has look $WANT while the copy runs" grep -q "ui: activity button look=$WANT jobs=1" "$TW_LOG"
    tw_check "$THEME $LOOK: the copy ran while the picture was taken" \
      bash -c "n=\$(ls '$R/Holiday photos' 2>/dev/null | wc -l); [ \$n -gt 0 ] && [ \$n -lt ${PANERO_MOCKUP_FILES:-80000} ]"
    kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 10 || kill -9 "$TW_PID" 2>/dev/null
    sleep 1
  done
done
rm -f "$TW_SHOTS/full.png"
# for a page: each look in light above dark
for LOOK in $LOOKS; do
  convert "$TW_SHOTS/light-$LOOK-bar.png" "$TW_SHOTS/dark-$LOOK-bar.png" -append "$TW_SHOTS/look-$LOOK.png" 2>/dev/null
done
tw_finish
