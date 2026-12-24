#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: Split and Combine, and a new text file that cannot be made (review 1-22),
# in a private Xvfb session with a throwaway HOME (build/split-home):
# - an empty file is not split: Panero says so (it waited for ever);
# - parts of which one is damaged: the file that has the name stays, nothing is left;
# - the right parts: the file is put together;
# - a part that is empty does not end Panero;
# - Shift+F4 in a folder that may not be changed says why nothing was made.
#   dev/scripts/gui-split-test.sh   (pictures: build/split-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup split
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
F="$TW_HOME/files"; chmod -R u+w "$F" 2>/dev/null; rm -rf "$F"; L="$F/L"; R="$F/R"; mkdir -p "$L/ro" "$R"
: > "$L/empty.txt"; : > "$L/none.txt.001"; echo before > "$R/film.bin"; chmod 555 "$L/ro"
python3 -I - "$L" <<'PY'
import os, sys, zlib
folder = sys.argv[1]
data = os.urandom(2500000)
open(folder + '/original', 'wb').write(data)
for i in range(3):
    open(f'{folder}/film.bin.00{i + 1}', 'wb').write(data[i << 20:(i + 1) << 20])
open(folder + '/film.bin.crc', 'w').write(f'filename=film.bin\nsize={len(data)}\ncrc32={zlib.crc32(data):08X}\n')
PY
cp "$L/film.bin.002" "$TW_HOME/right.002"
printf X | dd of="$L/film.bin.002" bs=1 seek=5000 conv=notrunc status=none

count() { grep -c -- "$1" "$TW_LOG"; }
popup() { # heading [n-th]: waits, then focuses it
  local i; for ((i = 0; i < 32; i++)); do [ "$(count "ui: popup tone=.*heading=\"$1")" -ge "${2:-1}" ] && break; sleep 0.25; done
  sleep 0.4; "$TW_ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3
  [ "$(count "ui: popup tone=.*heading=\"$1")" -ge "${2:-1}" ]
}
key() { xdotool key --clearmodifiers --delay 80 "$@"; sleep 0.4; }
act() { gdbus call --session --dest io.github.norbcraft.panero --object-path /panero/MainWindow_1 \
        --method org.kde.KMainWindow.activateAction "$1" >/dev/null 2>&1 & sleep 0.6; }
soon() { local n=$(( $1 * 5 )); shift; while (( n-- > 0 )); do "$@" 2>/dev/null && return 0; sleep 0.2; done; return 1; }
cursorTo() { xdotool windowfocus "$win"; xdotool mousemove "$((X + WIDTH / 2 - 60))" "$((Y + HEIGHT * 2 / 3))" click 1; sleep 0.3; key Home; xdotool type --delay 60 "$1"; sleep 0.6; key Escape; }
clean() { ! ls -A "$R" | grep -q '^\.panero-'; }

tw_start --left="$L" --right="$R"
win=$(tw_main_window 20); sleep 1.5; eval "$(xdotool getwindowgeometry --shell "$win")"

cursorTo empty.txt; act split
tw_check "Split of an empty file: said, nothing waits" soon 6 grep -q 'ui: popup .*heading="[^"]*is empty: there is nothing to split' "$TW_LOG"
tw_shot 1-empty; popup "" >/dev/null; key Escape

combine() { cursorTo "$1"; act combine; popup "Combine “$2" "${3:-1}"; key Return; }
combine film.bin.001 film.bin
popup 'Replace “film.bin”?' && key alt+r
tw_check "Combine with a damaged part: said" popup '“film.bin” is damaged'
tw_shot 2-damaged; key Return; sleep 0.6
tw_check "... the file that had the name is as it was" grep -qx before "$R/film.bin"
tw_check "... nothing else is left" clean

cp "$TW_HOME/right.002" "$L/film.bin.002"
combine film.bin.001 film.bin 2
popup 'Replace “film.bin”?' 2 && key alt+r
tw_check "Combine with the right parts: the original again" soon 8 cmp -s "$L/original" "$R/film.bin"
tw_check "... nothing else is left" clean

combine none.txt.001 none.txt
sleep 1; "$TW_ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3; tw_shot 3-no-check-file; key Return # without a check file: Continue
tw_check "Combine an empty part: an empty file" soon 5 test -e "$R/none.txt"
tw_check "... and Panero is still there" kill -0 "$TW_PID"

xdotool windowfocus "$win"; key shift+F4; popup "New text file"
key ctrl+a; xdotool type --delay 30 "$L/ro/a.txt"; sleep 0.4; key Return
tw_check "A text file that cannot be made: Panero says why" soon 6 grep -q 'ui: popup .*heading="[^"]*“a.txt” was not created' "$TW_LOG"
tw_shot 4-not-created
chmod 755 "$L/ro"
tw_finish
