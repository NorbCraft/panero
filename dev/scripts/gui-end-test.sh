#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Panero is ended from outside: a log-out, a restart, a kill (review 3-8, 4-4, 7-6).
#   photos    a changed photo: the edit is offered at the next start, and only for the same file
#   pages     changed pages, an inserted photo among them, come back
#   fill      a filled form with a note comes back; a password field is not written down
#   main      the main window opened from Photos saves its settings when it is ended
#   tools     Panero Player and Panero Text end in good order, too
#   awake     the desktop is asked to keep the display on while a film plays (not for a pause)
#             and to name unsaved work before it logs out
#   logout    an X11 session asks first: Cancel Log Out, Log Out
#   rate      a rating is undone in the main window; Quit waits for one that is being written
#             instead of refusing without a word (review 3-24)
#   quit      Quit while two PDFs are combined asks first, and no unfinished file stays (review 3-14)
#
#   dev/scripts/gui-end-test.sh [CASE]   (default: all)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
CASES=${1:-photos pages fill main tools awake logout rate quit}
tw_setup "end-${1:-all}"
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
FIX="$TW_ROOT/build/fixtures"; [ -f "$FIX/player/long.mp4" ] || "$TW_ROOT/dev/scripts/make-fixtures.sh" >/dev/null
F="$TW_HOME/files"; rm -rf "$F"; mkdir -p "$F"; U="$XDG_DATA_HOME/panero/unsaved"; rm -rf "$U"

key() { xdotool key --clearmodifiers "$@"; sleep 0.4; }
soon() { local n=$(( $1 * 5 )); shift; while (( n-- > 0 )); do "$@" 2>/dev/null && return 0; sleep 0.2; done; return 1; }
seen() { grep -aq "ui: $1" "$TW_LOG"; }
last() { grep -aoP "ui: $1" "$TW_LOG" | tail -1; }
click() { xdotool mousemove "${1%,*}" "${1#*,}" click 1; sleep "${2:-0.4}"; }
size() { [ "$(identify -format '%wx%h' "$1" 2>/dev/null)" = "$2" ]; }
have() { [ "$(qpdf --show-npages "$1" 2>/dev/null)" = "$2" ]; }
kept() { [ -n "$(ls "$U"/*.json 2>/dev/null)" ]; }
none() { ! kept; }
focus() { W=$(tw_wait_window "$1" 10); [ -n "$W" ] || return 1; xdotool windowraise "$W"; sleep 0.3; xdotool windowfocus "$W"; sleep 0.4; }
photo() { tw_start --image-viewer "$1"; focus "^$(basename "$1")" && soon 8 seen "image viewer decoded"; sleep 0.5; }
turn() { key e; soon 5 seen "image edit started"; key ctrl+r; }
pdf() { tw_start --tool pdf "$@"; focus "^$(basename "${!#}")"; soon 8 seen "pdf header fill="; sleep 0.8; }
# what systemd does at the end of a session; RC is the exit code (143: ended by the signal itself)
term() { kill -TERM "$TW_PID"; tw_wait_exit "$TW_PID" 10 || { echo "  still there after 10 s"; kill -9 "$TW_PID"; }; wait "$TW_PID"; RC=$?; }
in_order() { [ "$RC" = 241 ]; } # quitOnExitSignal: exit(-15)
form() { QT_QPA_PLATFORM=offscreen "$TW_ROOT/build/bin/panero-fixture-pdf" "$1" --form; }

case_photos() {
  convert -size 600x400 gradient:red-blue "$F/beach.jpg"; convert -size 600x400 gradient:red-green "$F/other.jpg"
  photo "$F/beach.jpg"; turn; term
  tw_check "photos: ended in good order with a changed photo" in_order
  tw_check "photos: the edit is kept" kept
  tw_check "photos: … for the user only" bash -c "[ \"\$(stat -c %a '$U' '$U'/*.json | tr '\n' ' ')\" = '700 600 ' ]"
  tw_check "photos: … and the photo is as it was" size "$F/beach.jpg" 600x400
  photo "$F/beach.jpg"; soon 5 seen "unsaved found photos beach.jpg"; sleep 0.6; tw_shot photos-1 "$W"
  tw_check "photos: … with a notice in the middle of the window, below" bash -c "at=\$(grep -aoP 'notice button \"Continue\" at \K[0-9,]+' '$TW_LOG' | tail -1); [ \${at%,*} -gt 400 ] && [ \${at#*,} -gt 300 ]"
  key e
  tw_check "photos: Edit goes on with the change" soon 6 seen "edit kept from last time"
  tw_shot photos-2 "$W"; sleep 1.2
  key ctrl+z; sleep 1
  tw_check "photos: … Undo takes it off, and nothing is kept any more" none
  key ctrl+shift+z; sleep 1.2; key ctrl+s; focus '^Save Edited Photo'; key alt+r; soon 8 seen "image edit saved"
  tw_check "photos: saved, turned" soon 5 size "$F/beach.jpg" 400x600
  tw_check "photos: … and nothing is kept" soon 3 none
  term
  # another photo in its place: the edit is not for that one
  photo "$F/other.jpg"; turn; sleep 1.2; kill -9 "$TW_PID"; wait "$TW_PID" 2>/dev/null
  tw_check "photos: kept after a crash, too" kept
  convert -size 500x300 gradient:blue-white "$F/other.jpg"
  photo "$F/other.jpg"; key e
  tw_check "photos: the other photo is edited" soon 5 seen "image edit started"; sleep 1
  tw_check "photos: … nothing is offered for another photo of the same name" bash -c "! grep -aq 'unsaved found\|kept from last' '$TW_LOG'"
  term
}

case_pages() {
  python3 -I - "$F" <<'PY'
import sys
from PIL import Image
pages = [Image.new('L', (420, 594), 255 - 5 * i) for i in range(5)]
pages[0].save(f'{sys.argv[1]}/report.pdf', save_all=True, append_images=pages[1:])
PY
  convert -size 600x400 xc:'#dc2626' "$F/photo.jpg"
  pdf --position pages "$F/report.pdf"; soon 5 seen "pdf pages on pages=5"; sleep 0.5
  key Home; key Delete; key ctrl+i; soon 5 seen "chooser open"; key ctrl+l; xdotool type --delay 20 "$F/photo.jpg"; key Return
  soon 8 seen "pdf pages inserted"; key r; sleep 0.3; term
  tw_check "pages: ended in good order" in_order
  tw_check "pages: … the file is as it was" have "$F/report.pdf" 5
  pdf "$F/report.pdf"; soon 5 seen "unsaved found pdf-pages"; sleep 0.6; tw_shot pages-1 "$W"
  click "$(last 'pdf header pages=\K[0-9]+,[0-9]+')" 1
  tw_check "pages: 4 pages and the photo are back" soon 8 seen "pdf pages restored pages=5"
  sleep 1; tw_shot pages-2 "$W"
  key ctrl+s; soon 10 seen "pdf pages saved"
  tw_check "pages: … and saved" bash -c "pdfimages -list '$F/report.pdf' | grep -q ' 600 '"
  tw_check "pages: … and nothing is kept" soon 3 none
  term
}

case_fill() {
  form "$F/form.pdf"
  pdf "$F/form.pdf"; click "$(last 'pdf header fill=\K[0-9]+,[0-9]+')" 1; soon 8 seen "pdf fill fields 8"; sleep 0.8
  click "$(last 'pdf fill field name at=\K[0-9]+,[0-9]+')"; key ctrl+a; xdotool type --delay 15 "Grace Hopper"; sleep 0.3
  click "$(last 'pdf fill field agree at=\K[0-9]+,[0-9]+')"
  click "$(last 'pdf fill bar .*notes=\K[0-9]+,[0-9]+')" 0.8
  click "$(last 'pdf fill notes (.* )?5=\K[0-9]+,[0-9]+')"
  local r px py pw ph; r=$(last 'pdf fill page 1=\K[0-9,]+'); IFS=, read -r px py pw ph <<<"$r"
  click "$((px + pw / 2)),$((py + ph * 8 / 10))"; xdotool type --delay 15 "Paid"; key Return
  tw_check "fill: something to keep" seen "pdf fill note text page=1 text=Paid"
  term
  tw_check "fill: ended in good order" in_order
  pdf "$F/form.pdf"; soon 5 seen "unsaved found pdf-fill"; sleep 0.6; tw_shot fill-1 "$W"
  click "$(last 'pdf header fill=\K[0-9]+,[0-9]+')" 1
  tw_check "fill: two fields and the text are back" soon 8 seen "pdf fill restored fields=2 items=1"
  sleep 0.6; tw_shot fill-2 "$W"
  key ctrl+s; soon 12 seen "pdf fill saved"; sleep 0.5
  tw_check "fill: … and saved" bash -c "qpdf --json '$F/form.pdf' | grep -q 'Grace Hopper' && qpdf --json '$F/form.pdf' | grep -q 'Paid'"
  tw_check "fill: … and nothing is kept" soon 3 none
  term
}

case_main() {
  convert -size 600x400 gradient:red-blue "$F/one.jpg"; local C="$XDG_CONFIG_HOME/panerorc"
  sed -i '/^Left Tab Bar\|^Left Side/d' "$C"; local before; before=$(md5sum <"$C")
  photo "$F/one.jpg"; key ctrl+Return
  tw_check "main: Show in Panero opens the main window" [ -n "$(tw_main_window 15)" ]
  sleep 2; term
  tw_check "main: ended in good order" in_order
  tw_check "main: … and the window's settings are saved" bash -c "[ \"\$(md5sum <'$C')\" != '$before' ] && grep -q '^Left ' '$C'"
}

case_tools() {
  cp "$FIX/player/long.mp4" "$F/film.mp4"; printf 'one\ntwo\n' >"$F/note.txt"
  tw_start --tool player "$F/film.mp4"; soon 10 seen "player loaded"; sleep 1; term
  tw_check "tools: the Player ends in good order" in_order
  tw_start --tool text "$F/note.txt"; focus '^note'; sleep 0.8; xdotool mousemove 500 400; xdotool type "mine "; sleep 0.8; term
  tw_check "tools: Panero Text, too, with a changed text" in_order
}

case_awake() {
  local L="$TW_HOME/portal.log"; asked() { grep -q "^$1" "$L"; }
  python3 -I "$TW_ROOT/dev/scripts/lib/fake-portal-inhibit.py" "$L" & TW_PIDS+=($!); soon 5 asked ready
  cp "$FIX/player/long.mp4" "$F/film.mp4"; convert -size 600x400 gradient:red-blue "$F/one.jpg"
  tw_start --tool player "$F/film.mp4"; focus '^film'
  tw_check "awake: the display stays on while a film plays" soon 10 asked "inhibit 8"
  key space
  tw_check "awake: … not while it is paused" soon 5 asked "close 8"
  key space; soon 5 test "$(grep -c 'inhibit 8' "$L")" = 2; term; : >"$L"
  photo "$F/one.jpg"; turn
  tw_check "awake: unsaved work is named before a log-out" soon 5 asked 'inhibit 1 “one.jpg” has unsaved changes'
  key ctrl+z
  tw_check "awake: … not any more once it is undone" soon 5 asked "close 1"
  term; : >"$L"
  photo "$F/one.jpg"; key Left; sleep 1; key space
  tw_check "awake: a video in Photos, too" soon 8 asked "inhibit 8"
  term
}

case_logout() {
  gcc -o "$TW_HOME/sm" "$TW_ROOT/dev/scripts/lib/fake-session-manager.c" -lSM -lICE || return
  local L="$TW_HOME/sm.log" sm; said() { grep -q "^$1" "$L"; }
  convert -size 600x400 gradient:red-blue "$F/leave.jpg"
  "$TW_HOME/sm" "$L" & sm=$!; TW_PIDS+=($sm); soon 5 test -s "$L"
  export SESSION_MANAGER; SESSION_MANAGER=$(head -1 "$L")
  photo "$F/leave.jpg"; soon 5 said registered; turn; sleep 1
  kill -USR1 $sm
  tw_check "logout: the session asks, Panero wants to ask" soon 5 said interact
  sleep 0.8; tw_shot logout-1
  focus 'unsaved changes\|^Panero'; key Escape
  tw_check "logout: Cancel Log Out stops it" soon 5 said cancel
  tw_check "logout: … and the edit goes on" bash -c "sleep 1; kill -0 $TW_PID && grep -aq 'session end stopped' '$TW_LOG'"
  focus '^leave'; kill -USR1 $sm; sleep 1.5; key alt+l
  tw_check "logout: Log Out lets it go on" soon 5 said died
  tw_check "logout: … Panero ends" tw_wait_exit "$TW_PID" 8
  tw_check "logout: … and keeps the edit" kept
  : >"$TW_HOME/none"; local n; n=$(grep -c interact "$L")
  tw_start "$F"; W=$(tw_main_window 15); sleep 2; kill -USR1 $sm
  tw_check "logout: the main window without unsaved work ends without a question" tw_wait_exit "$TW_PID" 10
  tw_check "logout: … really none" [ "$(grep -c interact "$L")" = "$n" ]
  tw_check "logout: … in good order" bash -c "wait $TW_PID 2>/dev/null; [ \$(grep -c died '$L') = 2 ]"
  unset SESSION_MANAGER
}

case_rate() {
  local slow lib win; slow=$(mktemp -d /tmp/panero-slow-end.XXXXXX); mkdir -p "$slow/panero-slow"; convert -size 640x480 gradient:red-blue "$slow/panero-slow/one.jpg"
  stars() { python3 -I -c 'import re, sys; m = re.search(rb"xmp:Rating[^0-9]*([0-9])", open(sys.argv[1], "rb").read()); print(m.group(1).decode() if m else 0)' "$slow/panero-slow/one.jpg"; }
  rated() { [ "$(stars)" = "$1" ]; }
  lib=$(tw_shim slowstat); export PANERO_SLOWSTAT_MS=400 PANERO_SLOWSTAT_WHEN="$slow/now"
  LD_PRELOAD="$lib" tw_start --left="$slow/panero-slow" --right="$F"
  win=$(tw_main_window 20); sleep 1.5; eval "$(xdotool getwindowgeometry --shell "$win")"
  xdotool windowfocus "$win" mousemove $((X + WIDTH / 2 - 60)) $((Y + HEIGHT * 2 / 3)) click 1; sleep 0.4
  key Home; key Down; key F3; focus '^one\.jpg'; soon 8 seen "image viewer decoded"; sleep 0.8
  key ctrl+alt+4
  tw_check "rate: 4 stars are in the photo" soon 6 rated 4
  sleep 0.6; xdotool windowfocus "$win"; sleep 0.4; key ctrl+z
  tw_check "rate: Undo in the main window takes them off" soon 6 rated 0
  sleep 0.8; focus '^one\.jpg'; touch "$slow/now"; xdotool key --clearmodifiers ctrl+alt+5; sleep 0.2
  xdotool windowfocus "$win"; key F10
  tw_check "rate: Quit waits for the rating that is being written, then Panero ends" tw_wait_exit "$TW_PID" 25
  tw_check "rate: … and it is written" rated 5
  tw_check "rate: … nothing else stays" [ "$(ls -A "$slow/panero-slow")" = one.jpg ]
  kill "$TW_PID" 2>/dev/null; rm -rf "$slow"; unset PANERO_SLOWSTAT_MS PANERO_SLOWSTAT_WHEN
}

case_quit() {
  local real; real=$(command -v qpdf) || { echo "SKIP  quit: no qpdf"; return; }
  mkdir -p "$TW_HOME/bin"; printf '#!/bin/sh\ncase "$*" in *--empty*|*--pages*) sleep 6;; esac\nexec "%s" "$@"\n' "$real" >"$TW_HOME/bin/qpdf"; chmod +x "$TW_HOME/bin/qpdf"
  cp "$FIX/pdf/one-page.pdf" "$F/a.pdf"; cp "$FIX/pdf/twelve-pages.pdf" "$F/b.pdf"
  PATH="$TW_HOME/bin:$PATH" tw_start --left="$F" --right="$TW_HOME"
  local win; win=$(tw_main_window 20); sleep 1.5; eval "$(xdotool getwindowgeometry --shell "$win")"
  xdotool windowfocus "$win" mousemove $((X + WIDTH / 2 - 60)) $((Y + HEIGHT * 2 / 3)) click 1; sleep 0.4
  key ctrl+a; key shift+F10; soon 5 seen "menu file:"
  local downs; downs=$(last "menu file:.*" | sed 's/.*ui: menu file: //; s/ui: menu file: //' | tr '|' '\n' | grep -v -e '^---$' -e '^Marked:' | grep -nx 'Combine into One PDF…' | cut -d: -f1)
  for _ in $(seq 1 "${downs:-1}"); do xdotool key --clearmodifiers Down; done; key Return
  focus '^Combine 2 PDFs'; key Return; soon 5 seen "pdf new files start"; sleep 0.5
  xdotool windowfocus "$win"; key F10; sleep 0.5; tw_shot quit-question
  tw_check "quit: Panero asks while PDFs are combined" focus 'not finished. Quit Panero'
  key Escape; sleep 0.3
  tw_check "quit: Cancel keeps Panero" kill -0 "$TW_PID"
  xdotool windowfocus "$win"; key F10; focus 'not finished. Quit Panero' && key alt+q
  tw_check "quit: Stop and Quit ends it" tw_wait_exit "$TW_PID" 8
  tw_check "quit: … and no unfinished file stays" bash -c "sleep 0.5; ! ls -A '$F' | grep -q '^\.panero-'"
}

for c in $CASES; do "case_$c"; done
tw_finish
