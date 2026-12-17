#!/bin/bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test (Xvfb, temporary HOME, build/stage): browsing into archives whose
# address the location bar rewrites (D-060 B2, upstream 3ff36af32). KUrlNavigator
# turned krarc: into a .deb or .war into the archive's local path and reported it
# as a new location; the listing was cancelled and the panel said "does not exist".
# Checked: a .deb, a .war and a .zip open, their sub-folders open one after another
# with Enter, Backspace goes up inside and then out of the archive, and the
# location bar follows; a .gz whose name has a space opens and its file views
# (D-060 O2). Pictures in build/archive-shots.
#
#   dev/scripts/gui-archive-test.sh        # needs dpkg-deb and zip

set -u
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup archive
export PANERO_UI_TRACE=1

D="$TW_HOME/Data"; rm -rf "$D"; mkdir -p "$D/pkg/DEBIAN" "$D/pkg/usr/share/doc/demo"
printf 'Package: demo\nVersion: 1.0\nArchitecture: all\nMaintainer: Test <test@example.invalid>\nDescription: demo\n' \
  > "$D/pkg/DEBIAN/control"
echo hi > "$D/pkg/usr/share/doc/demo/readme.txt"
dpkg-deb --build "$D/pkg" "$D/demo.deb" >/dev/null
(cd "$D/pkg" && zip -qr ../demo.zip usr && cp ../demo.zip ../demo.war)
rm -rf "$D/pkg"
printf 'notes\n' > "$D/my notes.txt"; gzip "$D/my notes.txt"      # a name with a space (D-060 O2)

tw_start --left="krarc:$D/demo.deb/" --right="$D"
w=$(tw_main_window 20)
tw_check "the window opened" test -n "$w"
sleep 1
"$TW_ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3
eval "$(xdotool getwindowgeometry --shell "$w" | sed 's/^/M/')"
xdotool mousemove "$((MX + 300))" "$((MY + 300))" click 1; sleep 0.5

# shown <url-suffix>: the left panel listed that folder (the newest listing)
shown() {
  local i
  for i in $(seq 1 30); do
    grep 'ui: panel left shows' "$TW_LOG" | tail -1 | grep -q "shows $1 ok=1 ms=[0-9]*\$" && return 0
    sleep 0.2
  done
  echo "      last: $(grep 'ui: panel left shows' "$TW_LOG" | tail -1)"; return 1
}
# down: Enter on the first entry after ".." (the only folder at each level here)
down() { xdotool key Home Down Return; sleep 1.2; }
up() { xdotool key BackSpace; sleep 1.2; }

for arc in demo.deb demo.war demo.zip; do
  if [ "$arc" != demo.deb ]; then
    up; xdotool key ctrl+l; sleep 0.3; xdotool type --delay 20 "krarc:$D/$arc/"; xdotool key Return; sleep 1.5
  fi
  tw_check "$arc: it opens" shown "krarc:$D/$arc"
  down; down; down; down
  tw_check "$arc: four sub-folders down, one after another" shown "krarc:$D/$arc/usr/share/doc/demo"
  [ "$arc" = demo.deb ] && tw_shot 01-deb-inside "$w"
  up
  tw_check "$arc: Backspace goes up inside it" shown "krarc:$D/$arc/usr/share/doc"
  up; up; up
  tw_check "$arc: … to its top" shown "krarc:$D/$arc"
done
up
tw_check "and out of the archive to its folder" shown "file://$D"
# a gzip file whose name has a space: Enter opens it like a folder, its file whole
xdotool key Home; xdotool type --delay 60 "my notes"; sleep 0.6; xdotool key Escape Return; sleep 1.5
tw_check "“my notes.txt.gz”: Enter opens it like a folder" shown "krarc:$D/my notes.txt.gz"
xdotool key Home Down F3; sleep 2.5
tw_check "… and F3 opens “my notes.txt” in it (the name not cut at the space)" \
  bash -c "xdotool search --onlyvisible --name 'my notes.txt' >/dev/null"
tw_shot 03-gz-viewer root
xdotool key Escape; sleep 0.5
tw_check "no listing was cut off on the way" bash -c "! grep -q 'ok=0' '$TW_LOG'"
tw_shot 02-out "$w"
tw_finish
