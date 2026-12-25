#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: the buttons of the main toolbar stay where they are while files are copied
# (owner, 0.12.0~dev.3). The Activity button shows the percentage and the time on its left,
# in the toolbar's empty middle; Cloud is on its right. A window without that room keeps the
# round button. A toolbar the user changed keeps the changes when the two change places.
#
#   dev/scripts/gui-toolbar-test.sh          (needs about 30 seconds)
set -uo pipefail
source "$(dirname "$0")/lib/files-window-test.sh"
fw_setup toolbar
mkdir -p "$TW_HOME/Drive" "$XDG_CONFIG_HOME/panero/cloud"; chmod 700 "$XDG_CONFIG_HOME/panero/cloud"
printf '[TestDrive]\ntype = alias\nremote = %s\n' "$TW_HOME/Drive" > "$XDG_CONFIG_HOME/panero/cloud/rclone.conf"
chmod 600 "$XDG_CONFIG_HOME/panero/cloud/rclone.conf"

last() { grep -aoE "$1" "$TW_LOG" | tail -1 | grep -oE '[0-9]+,[0-9]+'; }
cloud() { last 'ui: cloud button drives=1 state=[a-z]* running=[0-9]* at [0-9]+,[0-9]+'; }
ring() { last 'ui: activity ring at [0-9]+,[0-9]+'; }
ends() { # picture: what is right of the ring (its colour changes), and what is left of the numbers
  local at; at=$(cloud); eval "$(xdotool getwindowgeometry --shell "$W" | sed 's/^/M/')"
  timeout 5 import -window root "$TW_SHOTS/full.png"
  convert "$TW_SHOTS/full.png" -crop "${MWIDTH}x52+$MX+$MY" +repage "$TW_SHOTS/$1.png"
  convert "$TW_SHOTS/full.png" -crop "$((MX + MWIDTH - ${at%,*} + 16))x44+$((${at%,*} - 16))+$((MY + 4))" +repage "$TW_HOME/$1-right.png"
  convert "$TW_SHOTS/full.png" -crop "560x44+$MX+$((MY + 4))" +repage "$TW_HOME/$1-left.png"
}
same() { local n; n=$(compare -metric AE "$TW_HOME/$1-$3.png" "$TW_HOME/$2-$3.png" null: 2>&1); [ "$n" = 0 ] || { echo "      $3: $n pixels differ"; return 1; }; }
hold() { for p in $(pgrep -x kioslave5); do tr '\0' '\n' < "/proc/$p/environ" 2>/dev/null | grep -qx "HOME=$TW_HOME" && kill "-$1" "$p"; done; }

python3 -I - "$L/many" <<'P'
import os, sys
os.makedirs(sys.argv[1])
for i in range(12000): open(os.path.join(sys.argv[1], "f%05d" % i), "wb").write(b"x" * 1500)
P
fw_start; sleep 1.5; sel many; xdotool mousemove $((MX + 500)) $((MY + MHEIGHT - 160)); sleep 0.4
ends idle; quiet_cloud=$(cloud); quiet_ring=$(ring)
tw_check "Activity is left of Cloud" [ "${quiet_ring%,*}" -lt "${quiet_cloud%,*}" ]
keys F5; pop "Copy “"; answer Return; sleep 0.8; hold STOP; sleep 1.2; ends copying
tw_check "a copy runs: the button shows it" settle 'ui: activity button look=c jobs=1 wide=1'
echo "      Activity $quiet_ring, then $(ring); Cloud $quiet_cloud, then $(cloud)"
tw_check "Activity stays where it is" [ -n "$quiet_ring" -a "$quiet_ring" = "$(ring)" ]
tw_check "Cloud, colours and menu stay where they are" same idle copying right
tw_check "the buttons on the left too" same idle copying left
# no room for the numbers: the round button, and nothing goes into a "»" menu
mark; xdotool windowsize --sync "$W" 830 700; sleep 1; ends narrow
tw_check "a narrow window: the round button" settle 'ui: activity ring at [0-9]+,[0-9]+ wide=0'
tw_check "every button is still there" same idle narrow right
mark; xdotool windowsize --sync "$W" "$MWIDTH" "$MHEIGHT" windowsize --sync "$W" 1280 700; sleep 1
tw_check "wide again: the numbers are back" settle 'ui: activity ring at [0-9]+,[0-9]+ wide=1'
hold CONT; until_ok 300 test -f "$R/many/f11999"; sleep 1.5
round() { grep -aoE 'ui: activity ring at .*' "$TW_LOG" | tail -1 | grep -q 'wide=0'; }
tw_check "the copy is done: round again, in the same place" until_ok 60 round
fw_stop

# a toolbar of the user's own (without Compress), saved by a Panero that had Cloud first
own="$XDG_DATA_HOME/kxmlgui5/panero/paneroui.rc"; mkdir -p "${own%/*}"
python3 -I - "$TW_STAGE/usr/share/kxmlgui5/panero/paneroui.rc" "$own" <<'P'
import re, sys
s = open(sys.argv[1], encoding="utf-8").read()
bar = s.index('name="mainToolBar"')
head, s = s[:bar], s[bar:]
s = re.sub(r'\s*<Action name="(pack|panero jobs)" />', "", s).replace('<Action name="panero cloud" />', '<Action name="panero cloud" />\n  <Action name="panero jobs" />')
open(sys.argv[2], "w", encoding="utf-8").write(re.sub(r'(<gui[^>]*version=")\d+', r"\g<1>45", head) + s)
P
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group Panero --key "Toolbar Layout" 41
fw_start; sleep 1.5; a=$(ring); c=$(cloud); tw_shot own-toolbar "$W"; echo "      Activity $a, Cloud $c"
tw_check "a saved toolbar: Activity left of Cloud too" [ -n "$a" -a "${a%,*}" -lt "${c%,*}" ]
tw_check "… and what the user took out stays out" bash -c "sed -n '/name=\"mainToolBar\"/,/<.ToolBar>/p' '$own' | grep -q 'panero jobs' && ! sed -n '/name=\"mainToolBar\"/,/<.ToolBar>/p' '$own' | grep -q '\"pack\"'"
rm -f "$TW_SHOTS/full.png"
tw_finish
