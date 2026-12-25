#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Saving in Photos when something is in the way (review 3-6, 3-7, 5-11, 5-17, 5-18, 3-10):
#   copy     Save a Copy under the photo's own name, and a sheet printed to JPEG over the
#            photo it shows: the photo is only replaced by a finished file.
#   changed  the photo is deleted or changed by another program while it is edited.
#   undo     Undo in the main window while another photo is edited.
#   raw      a RAW photo's saved edit is there when Edit starts from the panel.
#
#   dev/scripts/gui-photo-save-test.sh [copy|changed|undo|raw]   (default: all)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
CASES=${1:-copy changed undo raw}
tw_setup "psave-${1:-all}"
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_PRINT_NO_PRINTERS=1
F="$TW_HOME/photos"; rm -rf "$F"; mkdir -p "$F"; T="$XDG_DATA_HOME/Trash/files"
export PANERO_PRINT_TEST_FOLDER="$F"

key() { xdotool key --clearmodifiers "$@"; sleep 0.4; }
soon() { local n=$(( $1 * 5 )); shift; while (( n-- > 0 )); do "$@" 2>/dev/null && return 0; sleep 0.2; done; return 1; }
seen() { grep -aq "ui: $1" "$TW_LOG"; }
times() { grep -ac "ui: $1" "$TW_LOG"; }
more() { [ "$(times "$1")" -gt "$2" ]; }
size() { identify -format '%wx%h' "$1" 2>/dev/null; }
same() { [ "$(size "$1")" = "$2" ]; }
# focuses the window with this title pattern
focus() { W=$(tw_wait_window "$1" 10); [ -n "$W" ] || return 1; xdotool windowraise "$W"; sleep 0.3; xdotool windowfocus "$W"; sleep 0.4; }
photo() { tw_start --image-viewer "$1"; focus "^$(basename "$1")" && soon 8 seen "image viewer decoded"; sleep 0.5; }
turn() { key e; soon 5 seen "image edit started"; key ctrl+r; sleep 0.6; }
stop() { kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 8 || kill -9 "$TW_PID" 2>/dev/null; }

case_copy() {
  convert -size 640x480 gradient:red-blue "$F/beach.jpg"
  photo "$F/beach.jpg"; turn; key ctrl+s
  focus '^Save Edited Photo'; key Return; focus '^Save a Copy'; key ctrl+a; xdotool type "beach"; sleep 0.4; key Return
  focus '^Replace' && key alt+r; soon 8 seen "image edit saved"
  tw_shot copy-1
  tw_check "copy: the photo's own name, Replace: the turned photo has the name" same "$F/beach.jpg" 480x640
  tw_check "copy: the photo it replaced is in the Trash" same "$T/beach.jpg" 640x480
  tw_check "copy: Photos shows it, without an edit on top" soon 5 bash -c "[ \$(grep -ac 'ui: image viewer decoded jpg' '$TW_LOG') -gt 1 ] && grep -a 'image viewer decoded' '$TW_LOG' | tail -1 | grep -q 480x640"
  tw_check "copy: nothing hidden is left behind" bash -c "[ -z \"\$(ls -A '$F' | grep '^\.')\" ]"
  tw_check "copy: others may read it, as any new file" bash -c "touch '$TW_HOME/plain'; [ \$(stat -c %a '$F/beach.jpg') = \$(stat -c %a '$TW_HOME/plain') ]"
  # printed to a JPEG file of the same name: the photo is read until the end
  focus '^beach'; key ctrl+p; soon 8 seen "print status items=1"; sleep 0.8
  local at; at=$(grep -a 'ui: print geometry' "$TW_LOG" | tail -1 | grep -o ' target=[^ ]*' | cut -d= -f2)
  xdotool mousemove "${at%,*}" "${at#*,}" click 1; sleep 0.5; key End; key Up; key Return; soon 5 seen "print target images"
  key ctrl+p; focus '^Save as JPEG'; key ctrl+a; xdotool type "beach"; sleep 0.4; key Return
  focus '^Replace' && key alt+r; soon 15 seen "print saved images"
  tw_shot copy-2
  tw_check "copy: a print saved over its own photo" bash -c "[ -s '$F/beach.jpg' ] && grep -aq 'ui: print saved images $F/beach.jpg' '$TW_LOG'"
  tw_check "copy: the photo it was made from is in the Trash too" bash -c "[ \$(ls '$T' | wc -l) = 2 ]"
  # the Trash takes nothing: said as an error, not as a result (6-16)
  chmod 500 "$T" "$T/../info"; local sum; sum=$(sha256sum < "$F/beach.jpg")
  focus '^beach'; key ctrl+p; focus '^Save as JPEG'; key ctrl+a; xdotool type "beach"; sleep 0.4; key Return
  focus '^Replace' && key alt+r
  tw_check "copy: the Trash is not writable: an error" soon 15 seen "print output failed: The file of the same name could not be moved to the Trash"
  sleep 0.4; tw_shot copy-3; chmod 700 "$T" "$T/../info"
  tw_check "copy: … and the file stays as it was" [ "$sum" = "$(sha256sum < "$F/beach.jpg")" ]
  stop
}

case_changed() {
  convert -size 640x480 gradient:green-blue "$F/gone.jpg"; convert -size 640x480 gradient:red-blue "$F/other.jpg"
  # deleted by another program
  photo "$F/gone.jpg"; turn; mv "$F/gone.jpg" "$TW_HOME/gone.jpg"; key ctrl+s
  focus '^Save Edited Photo'; key alt+r
  tw_check "changed: the photo is gone: Panero says so" soon 6 bash -c "xdotool search --onlyvisible --name 'no longer there' >/dev/null || grep -aq 'ui: edit original gone' '$TW_LOG'"
  sleep 0.5; tw_shot changed-1; key Escape
  mv "$TW_HOME/gone.jpg" "$F/gone.jpg"; focus '^gone'; key ctrl+s
  focus '^Save Edited Photo'; key alt+r; soon 8 seen "image edit saved"
  tw_check "changed: put back, the edit can still be saved" same "$F/gone.jpg" 480x640
  stop
  # turned by another program: the same turn again is seen before it is saved
  photo "$F/other.jpg"; turn; convert -size 480x640 gradient:blue-green "$F/other.jpg"; key ctrl+s
  focus '^Save Edited Photo'; key alt+r
  tw_check "changed: the photo changed: a question first" soon 6 seen "edit original changed"
  sleep 0.6; tw_shot changed-2; key Return
  tw_check "changed: the new photo is shown with the edit on it" soon 6 seen "edit kept on the new photo"
  tw_check "changed: nothing was saved yet" same "$F/other.jpg" 480x640
  sleep 0.6; focus '^other'; tw_shot changed-3; key ctrl+s; focus '^Save Edited Photo'; key alt+r; soon 8 seen "image edit saved"
  tw_check "changed: … then it is" same "$F/other.jpg" 640x480
  stop
  # read-only: only a copy (3-10)
  convert -size 640x480 gradient:red-blue "$F/locked.jpg"; chmod 444 "$F/locked.jpg"
  photo "$F/locked.jpg"; turn; key ctrl+s; focus '^Save Edited Photo'; tw_shot changed-4 "$W"; key alt+r; sleep 1.5
  tw_check "changed: a read-only photo is not replaced" same "$F/locked.jpg" 640x480
  stop
}

case_undo() {
  local n; for n in a b c; do convert -size 640x480 xc:$([ $n = a ] && echo red || { [ $n = b ] && echo green || echo blue; }) "$F/$n.jpg"; done
  tw_start --left="$F" --right="$TW_HOME"; local main; main=$(tw_main_window); xdotool windowfocus "$main"; sleep 1.5
  local X Y; eval "$("$TW_ROOT/dev/scripts/xwin.sh")"; xdotool mousemove "$((X + 490))" "$((Y + 175))" click 1; key Home; key Down; key Down; key F3
  focus '^b\.jpg'; sleep 0.8; key Delete
  tw_check "undo: Delete puts the photo into the Trash" soon 5 test ! -e "$F/b.jpg"; sleep 1.2
  focus '^[ac]\.jpg'; local edited; edited=$(xdotool getwindowname "$W" | cut -c1-5)
  key e; soon 5 seen "image edit started"; key ctrl+r; sleep 0.8
  xdotool windowfocus "$main"; sleep 0.4; key ctrl+z
  tw_check "undo: … Undo in the main window brings it back" soon 8 test -f "$F/b.jpg"
  sleep 1; tw_shot undo-1
  tw_check "undo: Photos stays on the photo being edited" bash -c "[ -n \"\$(xdotool search --onlyvisible --name '^${edited%.jpg}\.jpg')\" ]"
  focus "^${edited%.jpg}\.jpg" && { key ctrl+s; focus '^Save Edited Photo'; key alt+r; soon 8 seen "image edit saved"; }
  tw_check "undo: the edit goes into its own photo" same "$F/$edited" 480x640
  tw_check "undo: … the one that came back is as it was" same "$F/b.jpg" 640x480
  stop
}

case_raw() {
  python3 -I "$TW_ROOT/dev/scripts/lib/make-dng.py" "$F/raw.dng"; cp "$F/raw.dng" "$F/raw2.dng"
  photo "$F/raw.dng"; sleep 1; turn; key ctrl+s; focus '^Save Edited Photo' && key alt+s; soon 8 seen "image edit saved"
  tw_check "raw: the edit is saved beside the photo" bash -c "grep -q panero '$F/raw.dng.xmp'"
  local first; first=$(grep -o '\[6,[^]]*' "$F/raw.dng.xmp" | head -1)
  stop
  # Edit from the panel: the photo comes with its saved edit
  tw_start --left="$F" --right="$TW_HOME"; local main log=$TW_LOG; main=$(tw_main_window); xdotool windowfocus "$main"; sleep 1.5
  local X Y; eval "$("$TW_ROOT/dev/scripts/xwin.sh")"; xdotool mousemove "$((X + 490))" "$((Y + 175))" click 1; key Home; key Down; key F4
  tw_check "raw: Edit starts from the panel" soon 10 seen "image edit started"
  focus '^raw\.dng'; key ctrl+r; sleep 0.8; tw_shot raw-1; key ctrl+s; focus '^Save Edited Photo' && key alt+s; soon 8 seen "image edit saved"
  local second; second=$(grep -o '\[6,[^]]*' "$F/raw.dng.xmp" | head -1)
  # (the turn is the 12th number: saved 1, one more is 2)
  tw_check "raw: the second turn is added to the first ($(cut -d, -f12 <<<"$first") → $(cut -d, -f12 <<<"$second"))" \
    test "$(cut -d, -f12 <<<"$first")/$(cut -d, -f12 <<<"$second")" = 1/2
  stop
}

for c in $CASES; do rm -rf "$F"; mkdir -p "$F"; "case_$c"; done
tw_finish
