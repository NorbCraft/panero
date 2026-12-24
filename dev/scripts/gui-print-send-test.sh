#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Printing photos (review 6-3, 6-11), the whole way: Print, the print dialog, lp and a
# stand-in for CUPS (lib/fake-cups.py). Nothing is printed. "Sent to …" only when CUPS
# took the sheet; what CUPS says when it refuses is shown; a photo that cannot be read
# is named. A printer added while Photos or a PDF is open is there when Print opens
# again (review 6-15).
#
#   dev/scripts/gui-print-send-test.sh
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
command -v lp >/dev/null || { echo "SKIP  print-send: lp (cups-client) is not installed"; exit 0; }
tw_setup "print-send"
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
F="$TW_HOME/photos"; rm -rf "$F"; mkdir -p "$F"
CUPS="$TW_HOME/cups"; rm -f "$CUPS"*
export FAKE_CUPS_NONE="$CUPS-none"; touch "$FAKE_CUPS_NONE"
python3 "$TW_ROOT/dev/scripts/lib/fake-cups.py" "$CUPS.port" "$CUPS.log" "$CUPS-refuses" &
TW_PIDS+=($!)
for _ in $(seq 1 50); do [ -s "$CUPS.port" ] && break; sleep 0.1; done
export CUPS_SERVER="127.0.0.1:$(cat "$CUPS.port")"

key() { xdotool key --clearmodifiers "$@"; sleep 0.4; }
soon() { local n=$(( $1 * 5 )); shift; while (( n-- > 0 )); do "$@" 2>/dev/null && return 0; sleep 0.2; done; return 1; }
seen() { grep -aq "ui: $1" "$TW_LOG"; }
focus() { W=$(tw_wait_window "$1" 10); [ -n "$W" ] || return 1; xdotool windowraise "$W"; sleep 0.3; xdotool windowfocus "$W"; sleep 0.4; }
at() { grep -a 'ui: print geometry' "$TW_LOG" | tail -1 | grep -o " $1=[^ ]*" | cut -d= -f2; }
# "Print…" and the dialog's Print button
send() {
  local go; go=$(at go); focus '^beach'; xdotool mousemove "${go%,*}" "${go#*,}" click 1
  focus '^Print$' || return 1
  sleep 0.6; tw_shot "$1"; key Return
}
jobs() { grep -cE '^(Print-Job|Send-Document)' "$CUPS.log"; }

convert -size 640x480 gradient:red-blue "$F/beach.jpg"; convert -size 640x480 gradient:green-blue "$F/lake.jpg"
tw_start --image-viewer "$F/beach.jpg"; focus '^beach'; soon 8 seen "image viewer decoded"; sleep 0.5
key ctrl+p; soon 8 seen "print status items=1"
tw_check "no printer yet" soon 10 seen "print printers 0"
key Escape; soon 5 seen "print mode off"; rm "$FAKE_CUPS_NONE"; sleep 0.3
key ctrl+p
tw_check "the printer is in the list" soon 10 seen "print printers 1"
target=$(at target); xdotool mousemove "${target%,*}" "${target#*,}" click 1; sleep 0.5; key Home; key Return
tw_check "the printer is chosen" soon 5 seen "print target printer:Test"
sleep 1

touch "$CUPS-refuses"; send 1-dialog
tw_check "CUPS refuses: Panero says so" soon 15 seen "print output failed: "
sleep 0.4; tw_shot 2-refused
tw_check "... in the words of CUPS" bash -c "grep -a 'ui: print output failed' '$TW_LOG' | grep 'not accepting jobs' | grep -qv 'bin/lp'"
tw_check "... and never \"Sent to\"" bash -c "! grep -aqE 'ui: print (printed|result Sent)' '$TW_LOG'"

rm "$CUPS-refuses"; before=$(jobs); send 3-dialog
tw_check "CUPS takes it: Sent to Test" soon 15 seen "print result Sent to Test"
sleep 0.4; tw_shot 4-sent
tw_check "... one sheet, once" bash -c "[ $(jobs) -gt $before ] && [ \"\$(qpdf --show-npages '$CUPS.log.pdf')\" = 1 ]"
pdftoppm -r 40 -png "$CUPS.log.pdf" "$TW_SHOTS/5-sheet" 2>/dev/null
tw_check "... with the photo on it" bash -c "convert '$TW_SHOTS'/5-sheet*.png -resize 1x1 txt:- | grep -qvE '#(FFFFFF|000000)'"

# a photo that goes away after it was put on the sheet
before=$(jobs); mv "$F/beach.jpg" "$TW_HOME/beach.jpg"
send 6-dialog
tw_check "a photo that is gone is named" soon 15 bash -c "grep -a 'ui: print output failed' '$TW_LOG' | tail -1 | grep -q 'beach.jpg'"
sleep 0.4; tw_shot 7-gone
tw_check "... and nothing goes to the printer" [ "$(jobs)" = "$before" ]

kill "$TW_PID"; tw_wait_exit "$TW_PID" 8
# the same in Panero PDF
touch "$FAKE_CUPS_NONE"; convert "$F/lake.jpg" "$F/letter.pdf"
tw_start --tool pdf "$F/letter.pdf"; focus '^letter'; soon 8 seen "pdf opened"; sleep 0.5
key ctrl+p
tw_check "PDF: no printer yet" soon 10 seen "pdf print printers 0"
sleep 0.4; tw_shot 8-pdf-none
key Escape; sleep 0.5; rm "$FAKE_CUPS_NONE"; key ctrl+p
tw_check "PDF: the printer added meanwhile is there" soon 10 seen "pdf print state .*printer=Test"
sleep 0.4; tw_shot 9-pdf-printer
tw_finish
