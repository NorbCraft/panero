#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: small things of the main window (review 10-2, 10-7, 10-10, 10-11, 10-15, 10-17).
#   dev/scripts/gui-details-test.sh   (pictures: build/details-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
TW_SCREEN=1280x800 tw_setup details
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_SEARCH_NO_INDEX=1
L="$TW_HOME/L"; mkdir -p "$L/hidden" "$L/photos" "$L/files/Documents" "$L/R&D" "$TW_HOME/R"
echo x > "$L/a.txt"; echo x > "$L/b.txt"; echo x > "$L/hidden/.only"; head -c 2500000 /dev/zero > "$L/files/zz.bin"
python3 -I - "$L/photos" <<'P'
import sys
from PIL import Image
for i in (1, 2):
    e = Image.Exif(); e[0x9003] = '2026:08:10 10:00:00'; e[0x0132] = '2026:08:10 10:00:00'
    Image.new('RGB', (1600, 1200), (40 * i, 90, 160)).save(sys.argv[1] + '/holiday %d.jpg' % i, exif=e)
P
tw_start --left="$L" --right="$TW_HOME/R"
WIN=$(tw_main_window 30); sleep 1.5
eval "$(xdotool getwindowgeometry --shell "$WIN" | sed 's/^/W_/')"
panel() { xdotool windowfocus "$WIN" mousemove $((W_X + W_WIDTH / 2 - 60)) $((W_Y + W_HEIGHT * 2 / 3)) click 1; sleep 0.4; }
key() { xdotool key --clearmodifiers "$@"; sleep 0.5; }
act() { gdbus call --session --dest io.github.norbcraft.panero --object-path /panero/MainWindow_1 --method org.kde.KMainWindow.activateAction "$1" >/dev/null 2>&1 & sleep 0.8; }
wait_for() { local i; for ((i = 0; i < $1 * 5; i++)); do "${@:2}" && return 0; sleep 0.2; done; return 1; }
status() { grep "ui: panel left totals" "$TW_LOG" | tail -1 | grep -q "text=.*$1"; }
go() { panel; key ctrl+l; xdotool type --delay 8 "$1"; key Return; sleep 0.8; }
dialog() { [ -n "$(tw_wait_window "$1" "${2:-4}")" ]; }

panel
key ctrl+h; tw_shot 01-history-empty; key F7
tw_check "Ctrl+H in a new tab, without a history: the keys still work (F7)" dialog '^New Folder'
key Escape; key Escape; xdotool click 1; sleep 0.3
key ctrl+i; xdotool type --delay 20 "log"
tw_check "a filter that fits nothing says so" wait_for 4 status "Nothing matches the filter"
key Escape; key Escape
go "$L/hidden"
tw_check "a folder with only hidden files is not called empty" wait_for 4 status "Only hidden files"
go "$L/R&D"; key ctrl+t
tw_check "a tab shows the & of a folder's name" wait_for 4 grep -q "ui: tab label=R&&D$" "$TW_LOG"
tw_shot 02-tabs; key ctrl+w
go "trash:/"; key ctrl+t
tw_check "the tab of the Trash is called Trash" wait_for 4 grep -q "ui: tab text=Trash$" "$TW_LOG"
tw_check "… and it is empty" wait_for 4 status "Empty folder"
tw_shot 02-trash
key ctrl+w; key ctrl+h; tw_shot 03-history; key Escape

go "$L/files"; key Home; key Down
act unpack; tw_shot 04-extract
tw_check "Extract on a folder does not ask where to" bash -c "! grep -q 'ui: folder popup' '$TW_LOG'; ! xdotool search --onlyvisible --name '^Extract' >/dev/null 2>&1"
tw_check "… it says that a folder is no archive" test "$(xdotool search --onlyvisible --class panero 2>/dev/null | wc -l)" -ge 2
key Escape; panel; key End
act split; tw_shot 05-split; key Escape
tw_check "Split starts with parts that split the file" wait_for 3 grep -q "ui: split popup answer=[0-9-]* size=1048576 " "$TW_LOG"

go "$L/photos"; key Home; key Down; key ctrl+q; sleep 2; tw_shot 06-quickview
name_shown() { grep "ui: quickview name=" "$TW_LOG" | tail -1 | sed 's/.*name=\([0-9]*\)\/\([0-9]*\).*/\1 \2/' | { read -r a b; [ -n "${b:-}" ] && [ "$a" -ge "$b" ]; }; }
tw_check "Quick View of a photo shows the whole name" wait_for 4 name_shown
key ctrl+q

panel; key ctrl+slash; sleep 0.5; xdotool type --delay 20 "touch made-here"; key Return
tw_check "Ctrl+/ shows the command line and goes into it" wait_for 5 test -f "$L/photos/made-here"
tw_shot 07-commandline
panel
key Home; key Down; key F3; V=$(tw_wait_window '^holiday 1' 10); sleep 1.5
xdotool windowfocus "$V"; key i; sleep 0.5; key ctrl+p; sleep 2; tw_shot 08-print; key Escape; sleep 1; tw_shot 09-info "$V"
tw_check "Photos: the Info panel is filled again after Print" bash -c "grep 'ui: viewer info' '$TW_LOG' | tail -1 | grep -q 'on=1 visible=1'"
xdotool windowfocus "$V"; key Escape; key Escape; sleep 0.5

panel; act konfigurator; S=$(tw_wait_window '^Settings' 8); sleep 1; xdotool windowfocus "$S"
key Down; tw_shot 10-settings "$S"
tw_check "Settings: the keyboard starts at the list of pages" wait_for 3 grep -q "ui: settings left " "$TW_LOG"
key Escape; sleep 0.5

tw_finish
