#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Pictures of the Activity's looks (PANERO_ACTIVITY_LOOK a–h, the owner's dev.3
# wish for a bigger copy state; paneroactivitylooks.h) during a real long copy,
# in light and dark: build/activity-looks-shots/<theme>-<look>-{bar,window}.png
# ("bar": the part of the window the look is about) and an idle picture. Runs
# the staged build under Xvfb with a throw-away home (lib/tool-window-test.sh).
# H (window title, taskbar) is checked here by the window's name and the D-Bus
# signal; its picture with a real taskbar: make-activity-outside-mockup.sh.
#
#   dev/scripts/make-activity-mockups.sh            (all looks)
#   PANERO_MOCKUP_LOOKS="e f" dev/scripts/make-activity-mockups.sh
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
" "$L/Holiday photos" "${PANERO_MOCKUP_FILES:-30000}"
BASE="$XDG_CONFIG_HOME/panerorc.base"
cp "$XDG_CONFIG_HOME/panerorc" "$BASE"

LOOKS=${PANERO_MOCKUP_LOOKS:-a b c d e f g h}
for THEME in light dark; do
  for LOOK in $LOOKS; do
    cp "$BASE" "$XDG_CONFIG_HOME/panerorc"
    [ "$THEME" = dark ] && printf '\n[Panero Appearance]\nTheme=2\n' >> "$XDG_CONFIG_HOME/panerorc"
    rm -rf "$R/Holiday photos"
    MON="$TW_HOME/launcher-$THEME.log"
    if [ "$LOOK" = h ]; then
      dbus-monitor --session "type='signal',interface='com.canonical.Unity.LauncherEntry'" >"$MON" 2>&1 &
      MON_PID=$!
    fi
    PANERO_ACTIVITY_LOOK=$LOOK tw_start --left="$L" --right="$R"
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
    TITLE=$(xdotool getwindowname "$W")
    case $LOOK in
      e) CROP="1000x96+$((X + WIDTH - 1000))+$Y" ;;            # the toolbar and the line under it
      f) CROP="${WIDTH}x110+$X+$((Y + HEIGHT - 110))" ;;        # the panels' status rows
      g) CROP="560x230+$((X + WIDTH - 560))+$((Y + HEIGHT - 230))" ;;
      *) CROP="560x52+$((X + WIDTH - 560))+$Y" ;;
    esac
    convert "$TW_SHOTS/full.png" -crop "$CROP" +repage "$TW_SHOTS/$THEME-$LOOK-bar.png"
    convert "$TW_SHOTS/full.png" -crop "${WIDTH}x${HEIGHT}+$X+$Y" +repage "$TW_SHOTS/$THEME-$LOOK-window.png"
    case $LOOK in
      e) tw_check "$THEME e: the line under the toolbar is shown" grep -q 'ui: activity line shown' "$TW_LOG" ;;
      f) tw_check "$THEME f: the status row of the panel the files go to (R) fills" grep -q 'ui: activity row shown in R$' "$TW_LOG"
         tw_check "$THEME f: not the panel they come from" bash -c "! grep -q 'ui: activity row shown in L\$' '$TW_LOG'" ;;
      g) tw_check "$THEME g: the card is shown" grep -q 'ui: activity card shown' "$TW_LOG" ;;
      h) tw_check "$THEME h: the window title starts with the percentage ($TITLE)" bash -c "[[ '$TITLE' =~ ^[0-9]+\ %\ ·\  ]]"
         sleep 0.5; kill "$MON_PID" 2>/dev/null
         tw_check "$THEME h: the taskbar's progress is sent (LauncherEntry)" grep -q 'progress-visible' "$MON" ;;
    esac
    tw_check "$THEME $LOOK: the copy ran while the picture was taken" \
      bash -c "n=\$(ls '$R/Holiday photos' 2>/dev/null | wc -l); [ \$n -gt 0 ] && [ \$n -lt ${PANERO_MOCKUP_FILES:-30000} ]"
    kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 10 || kill -9 "$TW_PID" 2>/dev/null
    sleep 1
  done
done
rm -f "$TW_SHOTS/full.png"
# for the page: each look in light above dark, while copying and idle
for LOOK in $LOOKS; do
  convert "$TW_SHOTS/light-$LOOK-bar.png" "$TW_SHOTS/dark-$LOOK-bar.png" -append "$TW_SHOTS/look-$LOOK.png" 2>/dev/null
done
[ -f "$TW_SHOTS/light-a-idle.png" ] && convert "$TW_SHOTS/light-a-idle.png" "$TW_SHOTS/dark-a-idle.png" -append "$TW_SHOTS/look-idle.png" 2>/dev/null
tw_finish
