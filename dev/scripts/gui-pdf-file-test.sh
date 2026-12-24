#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# A PDF that is open while something happens to its file (review 3-5, 3-10):
#   changed   another program writes a new version: Pages, Fill & Sign and Print read it
#             again first, so Save never puts the old pages over it. The file is gone:
#             the window says so.
#   readonly  a file whose permissions say "no changes" is not replaced.
#
#   dev/scripts/gui-pdf-file-test.sh [changed|readonly]   (default: both)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
CASES=${1:-changed readonly}
tw_setup "pdffile-${1:-all}"
command -v qpdf >/dev/null || { echo "qpdf is needed (Pages saves with it)"; tw_finish; exit 1; }
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_PRINT_NO_PRINTERS=1
F="$TW_HOME/files"; rm -rf "$F"; mkdir -p "$F"; T="$XDG_DATA_HOME/Trash/files"
python3 -I - "$TW_HOME" <<'PY'
import sys
from PIL import Image
for count in (5, 12):
    pages = [Image.new('L', (420, 594), 255 - 5 * i) for i in range(count)]
    pages[0].save(f'{sys.argv[1]}/pages-{count}.pdf', save_all=True, append_images=pages[1:])
PY

key() { xdotool key --clearmodifiers "$@"; sleep 0.4; }
soon() { local n=$(( $1 * 5 )); shift; while (( n-- > 0 )); do "$@" 2>/dev/null && return 0; sleep 0.2; done; return 1; }
seen() { grep -aq "ui: $1" "$TW_LOG"; }
times() { grep -ac "ui: $1" "$TW_LOG"; }
more() { [ "$(times "$1")" -gt "$2" ]; }
pages() { qpdf --show-npages "$1" 2>/dev/null; }
have() { [ "$(pages "$1")" = "$2" ]; }
last() { grep -aoP "ui: $1" "$TW_LOG" | tail -1; }
click() { xdotool mousemove "${1%,*}" "${1#*,}" click 1; sleep "${2:-0.4}"; }
focus() { W=$(tw_wait_window "$1" 10); [ -n "$W" ] || return 1; xdotool windowraise "$W"; sleep 0.3; xdotool windowfocus "$W"; sleep 0.4; }
doc() { tw_start --tool pdf "$1"; focus "^$(basename "$1")" && soon 8 seen "pdf header fill="; sleep 0.8; }
# another program's new version: written beside the file, then renamed over it
replace() { cp "$1" "$2.new"; mv "$2.new" "$2"; }
pages_mode() { "$TW_STAGE/usr/bin/panero" --tool pdf --position pages "$1" >/dev/null 2>&1; }
stop() { kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 8 || kill -9 "$TW_PID" 2>/dev/null; }

case_changed() {
  cp "$TW_HOME/pages-5.pdf" "$F/report.pdf"
  doc "$F/report.pdf"
  replace "$TW_HOME/pages-12.pdf" "$F/report.pdf"
  pages_mode "$F/report.pdf"; focus '^report'
  tw_check "changed: Pages shows the new version's 12 pages" soon 8 seen "pdf pages on pages=12"
  tw_shot changed-1 "$W"
  key Home; key Delete; key ctrl+s; soon 10 seen "pdf pages saved"
  tw_check "changed: one page out of 12, not of the old 5" have "$F/report.pdf" 11
  soon 5 more "pdf opened" 2; sleep 0.6
  # Fill & Sign
  replace "$TW_HOME/pages-5.pdf" "$F/report.pdf"
  click "$(last 'pdf header fill=\K[0-9]+,[0-9]+')" 1
  tw_check "changed: Fill & Sign reads the new version, too" soon 8 seen "pdf fill on pages=5"
  tw_shot changed-2 "$W"
  key Escape; sleep 0.6
  # Print
  replace "$TW_HOME/pages-12.pdf" "$F/report.pdf"
  local n; n=$(times "pdf opened")
  key ctrl+p
  tw_check "changed: Print, too" soon 8 more "pdf opened" "$n"
  tw_check "changed: ... all 12 pages" soon 5 bash -c "grep -a 'ui: pdf print state' '$TW_LOG' | tail -1 | grep -q 'pages=12'"
  key Escape; sleep 0.6
  # nothing changed: nothing is read again
  n=$(times "pdf opened"); click "$(last 'pdf header fill=\K[0-9]+,[0-9]+')" 1; soon 5 more "pdf fill on" 1
  tw_check "changed: the same version is not read again" [ "$(times "pdf opened")" = "$n" ]
  key Escape; sleep 0.6
  rm "$F/report.pdf"; click "$(last 'pdf header fill=\K[0-9]+,[0-9]+')" 1
  tw_check "changed: the file is gone: the window says so" soon 5 seen "pdf file gone report.pdf"
  tw_check "changed: ... and starts nothing" [ "$(times "pdf fill on")" = 2 ]
  tw_shot changed-3
  stop
}

case_readonly() {
  cp "$TW_HOME/pages-5.pdf" "$F/ro.pdf"; chmod 444 "$F/ro.pdf"
  doc "$F/ro.pdf"
  pages_mode "$F/ro.pdf"; focus '^ro'; soon 8 seen "pdf pages on pages=5"
  key Home; key Delete; key ctrl+s; sleep 2
  tw_shot readonly-1
  tw_check "readonly: Pages does not change the file" have "$F/ro.pdf" 5
  tw_check "readonly: ... and says why" seen "pdf pages error .*read-only"
  tw_check "readonly: nothing went to the Trash" bash -c "[ -z \"\$(ls -A '$T' 2>/dev/null)\" ]"
  stop
}

for c in $CASES; do "case_$c"; done
tw_finish
