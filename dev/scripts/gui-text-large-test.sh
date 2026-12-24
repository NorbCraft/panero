#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: large files in Panero Text (review 7-12, 7-14). Markdown with 12 camera
# photos and Markdown of 450 KB never freeze Panero (the longest answer over D-Bus), when
# they open and while the user types; a log over 50 MB with long lines can be scrolled to
# the end of a line, and copying more than 4 MB of it says that only a part was copied.
#
#   dev/scripts/gui-text-large-test.sh   (pictures: build/text-large-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup text-large
unset SESSION_MANAGER
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
F="$TW_HOME/files"; rm -rf "$F"; mkdir -p "$F"
convert -size 750x500 plasma: -resize 6000x4000! -quality 90 "$F/p1.jpg"
for i in $(seq 2 12); do cp "$F/p1.jpg" "$F/p$i.jpg"; done
{ echo "# Photos"; for i in $(seq 12); do printf '\nPhoto %d\n\n![photo %d](p%d.jpg)\n' "$i" "$i" "$i"; done; } > "$F/photos.md"
python3 -I - "$F" <<'P'
import sys
d = sys.argv[1]
with open(d + "/long.md", "w") as f:
    for i in range(6000):
        f.write("## Section %d\n\nSome **bold** text and a [link](a.md) in line %d.\n\n" % (i, i))
line = b"2026-12-24 12:00:00 INFO " + b"field=value " * 160 + b"END OF LINE\n"
with open(d + "/wide.log", "wb") as f:
    f.write(line * (52 * 1024 * 1024 // len(line) + 1))
P
seen() { grep -ac -- "$1" "$TW_LOG"; }
wait_more() { # pattern before-count [tenths of a second]
  local i
  for ((i = 0; i < ${3:-60}; i++)); do [ "$(seen "$1")" -gt "$2" ] && return 0; sleep 0.1; done; return 1
}
front() { W=$(tw_wait_window "$1" 10); xdotool windowraise "$W" 2>/dev/null; xdotool mousemove 300 500; sleep 0.2; xdotool windowfocus "$W" 2>/dev/null; sleep 0.3; }
# the longest answer of the running Panero over D-Bus, in ms, while the command runs
slowest() {
  python3 -I - "$TW_HOME/stop" > "$TW_HOME/slowest" <<'P' &
import os, sys, time
from gi.repository import Gio, GLib
bus = Gio.bus_get_sync(Gio.BusType.SESSION)
worst = 0
while not os.path.exists(sys.argv[1]):
    start = time.monotonic()
    bus.call_sync("io.github.norbcraft.panero", "/Tools", "io.github.norbcraft.panero.Tools", "loaded", None, None, 0, 30000)
    worst = max(worst, time.monotonic() - start)
    time.sleep(0.02)
print(int(worst * 1000))
P
  local asker=$!
  rm -f "$TW_HOME/stop"; sleep 0.3; "$@"; touch "$TW_HOME/stop"; wait "$asker"; rm -f "$TW_HOME/stop"
  SLOWEST=$(cat "$TW_HOME/slowest"); echo "      the longest answer: ${SLOWEST:-?} ms ($*)"
}
type_letters() { for _ in 1 2 3 4 5; do xdotool type a; sleep 0.6; done; sleep 1; }
open_file() { "$TW_STAGE/usr/bin/panero" --tool text "$F/$1" >/dev/null 2>&1; wait_more "ui: text opened $1" 0; wait_more "ui: text preview shows" "${2:-0}" 150; sleep 0.5; }

echo one > "$F/a.txt"; tw_start --tool text "$F/a.txt"; tw_wait_window '^a.txt' 20 >/dev/null; sleep 1
slowest open_file photos.md
tw_check "Markdown with 12 photos opens without a freeze" test "${SLOWEST:-9999}" -lt 450
sleep 2; front '^photos.md'; tw_shot photos "$W"
slowest type_letters
tw_check "… and typing in it does not freeze Panero" test "${SLOWEST:-9999}" -lt 250
before=$(seen "ui: text preview shows")
slowest open_file long.md "$before"
tw_check "Markdown of 450 KB opens without a freeze" test "${SLOWEST:-9999}" -lt 700
tw_check "… and its preview shows" test "$(seen "ui: text preview shows")" -gt "$before"
front '^long.md'; slowest type_letters
tw_check "… and typing in it does not freeze Panero" test "${SLOWEST:-9999}" -lt 450
tw_shot long "$W"
"$TW_STAGE/usr/bin/panero" --tool text "$F/wide.log" >/dev/null 2>&1; front '^wide.log'; sleep 0.8
columns=$(grep -a 'ui: text raw columns=' "$TW_LOG" | tail -1 | grep -o '[0-9]*$')
tw_check "the view scrolls to the end of the longest line (${columns:-400} of 1957 columns)" test "${columns:-0}" -ge 1957
for _ in $(seq 40); do xdotool click 7; done; sleep 0.5; tw_shot wide "$W"
xdotool mousemove 60 200 click 1; sleep 0.2; xdotool key --clearmodifiers ctrl+a; sleep 0.3; xdotool key --clearmodifiers ctrl+c; sleep 0.8
tw_shot copied "$W"
tw_check "copying more than 4 MB says that only a part was copied" grep -aq "ui: text raw copy cut at 4194304" "$TW_LOG"
tw_check "Panero is still running" tw_alive "$TW_PID"
tw_finish
