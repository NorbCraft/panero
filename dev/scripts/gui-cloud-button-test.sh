#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The Cloud button (D-064) beside the Activity button: none without a cloud
# drive; with two stand-in drives (rclone "alias" remotes on throw-away
# folders) a cloud, grey until a drive is opened, then a tick; its flyout has
# the tabs All · TestDrive · Second and the cloud drives' history only, the
# Activity button's flyout the file operations only. In light and dark:
# build/cloud-button-shots/<theme>-{offline,uptodate}.png (the toolbar's end)
# and <theme>-flyout.png. Runs the staged build under Xvfb with a throw-away
# home (lib/tool-window-test.sh).
#
#   dev/scripts/gui-cloud-button-test.sh
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup cloud-button
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_CLOUD_TRANSFER_TRACE=1
# a test keyring on the test's own session bus (opening a drive asks it); it ends with the bus
printf "%s" "panero-test-keyring" | gnome-keyring-daemon --unlock --components=secrets >/dev/null
gnome-keyring-daemon --start --components=secrets >/dev/null 2>&1
D1="$TW_HOME/Drives/one"; D2="$TW_HOME/Drives/two"; L="$TW_HOME/Data/L"
rm -rf "$TW_HOME/Drives" "$TW_HOME/Data"; mkdir -p "$D1/Photos" "$D2" "$L"
printf 'a note\n' > "$L/note.txt"
BASE="$XDG_CONFIG_HOME/panerorc.base"
cp "$XDG_CONFIG_HOME/panerorc" "$BASE"
MNT="$XDG_RUNTIME_DIR/panero-cloud/TestDrive"

stop_panero() {
  kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 10 || kill -9 "$TW_PID" 2>/dev/null
  fusermount3 -u "$MNT" 2>/dev/null
  fusermount3 -u "$XDG_RUNTIME_DIR/panero-cloud/Second" 2>/dev/null
  sleep 1
}
# the toolbar's right end (Cloud, Activity, colours, menu)
toolbar_end() { # picture name
  timeout 5 import -window root "$TW_SHOTS/full.png"
  convert "$TW_SHOTS/full.png" -crop 240x52+$((X + WIDTH - 240))+$Y +repage "$TW_SHOTS/$1.png"
}

# 1. no cloud drive: no button
tw_start --left="$L" --right="$L"
W=$(tw_main_window 20)
sleep 3
tw_check "no cloud drive: no Cloud button" bash -c "! grep -q 'ui: cloud button visible=1' '$TW_LOG'"
stop_panero

# 2. two drives
mkdir -p "$XDG_CONFIG_HOME/panero/cloud"; chmod 700 "$XDG_CONFIG_HOME/panero/cloud"
printf '[TestDrive]\ntype = alias\nremote = %s\n\n[Second]\ntype = alias\nremote = %s\n' "$D1" "$D2" \
  > "$XDG_CONFIG_HOME/panero/cloud/rclone.conf"
chmod 600 "$XDG_CONFIG_HOME/panero/cloud/rclone.conf"
for THEME in light dark; do
  cp "$BASE" "$XDG_CONFIG_HOME/panerorc"
  [ "$THEME" = dark ] && printf '\n[Panero Appearance]\nTheme=2\n' >> "$XDG_CONFIG_HOME/panerorc"
  tw_start --left="$L" --right="$L"
  W=$(tw_main_window 20)
  [ -n "$W" ] || { echo "FAIL  no main window ($THEME)"; continue; }
  sleep 3
  eval "$(xdotool getwindowgeometry --shell "$W")"
  xdotool mousemove $((X + 500)) $((Y + 400)); sleep 0.3
  tw_check "$THEME: two drives, none opened: the Cloud button, grey" \
    grep -Eq 'ui: cloud button drives=2 state=offline running=0 at ' "$TW_LOG"
  toolbar_end "$THEME-offline"

  # open TestDrive (its row in the sidebar's Cloud section, traced: the section moves
  # when Recent and the pinned folders are shown) and upload a file
  DRIVE=
  for i in $(seq 1 40); do
    DRIVE=$(grep 'ui: cloud rows' "$TW_LOG" | tail -1 | grep -o 'rclone:TestDrive=[0-9]*,[0-9]*' | cut -d= -f2)
    [ -n "$DRIVE" ] && break; sleep 0.25
  done
  DRIVE=${DRIVE:-0,0}
  xdotool mousemove "${DRIVE%,*}" "${DRIVE#*,}" click 1
  for i in $(seq 1 40); do mountpoint -q "$MNT" && break; sleep 0.5; done
  tw_check "$THEME: the drive opened" mountpoint -q "$MNT"
  printf 'uploaded by the test\n' > "$MNT/upload-$THEME.txt"
  for i in $(seq 1 60); do grep -q "Panero cloud writeback completion: uploaded" "$TW_LOG" && break; sleep 0.5; done
  sleep 2
  tw_check "$THEME: one drive up to date: a tick" grep -Eq 'ui: cloud button drives=2 state=uptodate running=0 at ' "$TW_LOG"
  xdotool mousemove $((X + 500)) $((Y + 400)); sleep 0.5
  toolbar_end "$THEME-uptodate"

  # the Cloud button's flyout: All, then each drive
  CB=$(grep -o 'ui: cloud button drives=2 state=[a-z]* running=[0-9]* at [0-9]*,[0-9]*' "$TW_LOG" | tail -1 | sed 's/.* at //')
  [ -n "$CB" ] && xdotool mousemove "${CB%,*}" "${CB#*,}" click 1
  sleep 1.2
  tw_check "$THEME: the Cloud flyout shows the cloud drives' history" \
    grep -Eq 'ui: activity design=flyout scope=cloud source=cloud running=[0-9]+ files=0 cloud=[1-9]' "$TW_LOG"
  FLY=$(grep -o 'ui: activity flyout at [0-9]*,[0-9]* size [0-9]*x[0-9]*' "$TW_LOG" | tail -1)
  if [ -n "$FLY" ]; then
    read -r FX FY FW FH <<<"$(echo "$FLY" | sed -E 's/.* at ([0-9]+),([0-9]+) size ([0-9]+)x([0-9]+)/\1 \2 \3 \4/')"
    timeout 5 import -window root "$TW_SHOTS/full.png"
    # the flyout with the toolbar above it
    convert "$TW_SHOTS/full.png" -crop $((FW + 120))x$((FH + FY - Y + 8))+$((FX - 20))+$Y +repage "$TW_SHOTS/$THEME-flyout.png"
  fi
  # the tabs in the sidebar's order: All, Second, TestDrive
  xdotool key ctrl+Tab; sleep 0.6
  tw_check "$THEME: tab Second: nothing yet" \
    grep -Eq 'ui: activity design=flyout scope=cloud source=rclone:Second running=0 files=0 cloud=0' "$TW_LOG"
  xdotool key ctrl+Tab; sleep 0.6
  tw_check "$THEME: tab TestDrive: that drive only" \
    grep -Eq 'ui: activity design=flyout scope=cloud source=rclone:TestDrive running=[0-9]+ files=0 cloud=[1-9]' "$TW_LOG"
  # several drives: "Open in a Window" from the tab All (Ctrl+Tab goes round) shows
  # all cloud drives in the Activity window
  xdotool key ctrl+Tab; sleep 0.6
  OW=$(grep -o 'ui: activity flyout open-window at [0-9]*,[0-9]*' "$TW_LOG" | tail -1 | sed 's/.* at //')
  [ -n "$OW" ] && xdotool mousemove "${OW%,*}" "${OW#*,}" click 1
  sleep 1.5
  tw_check "$THEME: Open in a Window: all cloud drives in the window" \
    grep -Eq 'ui: activity design=window scope=all source=cloud running=[0-9]+ files=0 cloud=[1-9]' "$TW_LOG"
  timeout 5 import -window root "$TW_SHOTS/full.png"
  convert "$TW_SHOTS/full.png" -crop "${WIDTH}x${HEIGHT}+$X+$Y" +repage "$TW_SHOTS/$THEME-window.png"
  "$TW_ROOT/dev/scripts/xfocus-top.sh" "Activity"; xdotool key Escape; sleep 0.5
  # the Activity button: the file operations only (no cloud results)
  AB=$(grep -o 'ui: cloud button drives=2 state=[a-z]* running=[0-9]* at [0-9]*,[0-9]*' "$TW_LOG" | tail -1 | sed -E 's/.* at ([0-9]+),([0-9]+)/\1 \2/')
  read -r CX CY <<<"$AB"
  xdotool mousemove $((CX + 38)) "$CY" click 1; sleep 1
  tw_check "$THEME: the Activity flyout: no cloud results" \
    grep -Eq 'ui: activity design=flyout scope=files source=files running=0 files=0 cloud=0' "$TW_LOG"
  xdotool key Escape; sleep 0.3
  stop_panero
done
rm -f "$TW_SHOTS/full.png"
# the test keyring outlives the session bus (this test's home only)
source "$TW_ROOT/dev/scripts/lib/stop-home.sh"; stop_home_helpers "$TW_HOME"
for P in offline uptodate; do
  convert "$TW_SHOTS/light-$P.png" "$TW_SHOTS/dark-$P.png" -append "$TW_SHOTS/both-$P.png" 2>/dev/null
done
# for a page: not connected beside up to date, light above dark
convert "$TW_SHOTS/both-offline.png" -bordercolor '#888888' -border 0x0 "$TW_SHOTS/both-uptodate.png" +append "$TW_SHOTS/states.png" 2>/dev/null
convert "$TW_SHOTS/light-flyout.png" "$TW_SHOTS/dark-flyout.png" +append "$TW_SHOTS/flyouts.png" 2>/dev/null
tw_finish
