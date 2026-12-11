#!/bin/bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test (Xvfb, temporary HOME, build/stage): sorting a large folder backwards by
# clicking a column header twice (D-060 O3, upstream b0c17fb41: the descending
# comparator was not a strict weak ordering, which can break std::sort when many
# items are equal). 30,000 files of the same size and date; Size, Modified and Name
# are each clicked twice. Panero has to stay running and answer at once; the
# pictures (build/sort-shots) show the order: f30000 first each time.
#
#   dev/scripts/gui-sort-test.sh

set -u
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup sort
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1

D="$TW_HOME/Data/many"; rm -rf "$TW_HOME/Data"; mkdir -p "$D"
(cd "$D" && seq -w 1 30000 | sed 's/^/f/' | xargs touch -d '2026-01-01 10:00')

tw_start --left="$D" --right="$TW_HOME/Data"
w=$(tw_main_window 30)
tw_check "the window opened" test -n "$w"
sleep 4
eval "$(xdotool getwindowgeometry --shell "$w" | sed 's/^/M/')"

# milliseconds Panero's main thread takes to answer a D-Bus ping
answer_ms() {
  local t0 t1
  t0=$(date +%s%N)
  gdbus call --session --dest io.github.norbcraft.panero --object-path / \
    --method org.freedesktop.DBus.Peer.Ping >/dev/null 2>&1 || { echo 99999; return; }
  t1=$(date +%s%N)
  echo $(((t1 - t0) / 1000000))
}

# header x positions in the left panel (window-relative), the header row at y 140
for col in "571 Size" "651 Modified" "300 Name"; do
  x=${col% *}; name=${col#* }
  for click in 1 2; do
    xdotool mousemove $((MX + x)) $((MY + 140)) click 1; sleep 0.05
    ms=$(answer_ms)
    tw_check "$name, click $click: Panero answers at once (${ms} ms)" test "$ms" -lt 500
    sleep 1.2   # not a double-click
  done
  tw_shot "sort-$name" "$w"
done
tw_check "Panero still runs" kill -0 "$TW_PID"
tw_finish
