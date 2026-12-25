#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Files that are small on the disk and heavy to show, in Quick View (review 7-2, 7-3):
#   tar     a .tar.gz of a few MB with 3 GB in it: listed without unpacking it anywhere, and
#           left alone as soon as the cursor goes on
#   lines   a text that is one very long line: Panero goes on answering
#
#   dev/scripts/gui-quickview-heavy-test.sh [tar|lines]   (default: both)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
CASES=${1:-tar lines}
tw_setup "qvheavy-${1:-all}"
export PANERO_UI_TRACE=1 PANERO_QUICKVIEW_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
F="$TW_HOME/files"; rm -rf "$F"; mkdir -p "$F" "$TW_HOME/tmp"

soon() { local n=$(( $1 * 5 )); shift; while (( n-- > 0 )); do "$@" 2>/dev/null && return 0; sleep 0.2; done; return 1; }
page() { grep -a 'quickview: page=' "$TW_LOG" | tail -1; }
on() { page | grep -q "page=$1.* item=$2"; }
# the time until Panero answers on D-Bus, in ms
answer() { local a b; a=$(date +%s%N); timeout 60 gdbus call --timeout 60 --session --dest io.github.norbcraft.panero --object-path /Tools --method io.github.norbcraft.panero.Tools.loaded >/dev/null 2>&1; b=$(date +%s%N); echo $(( (b - a) / 1000000 )); }
start() { tw_start "$F"; W=$(tw_main_window 15); sleep 1.5; xdotool windowfocus "$W"; sleep 0.3; xdotool key ctrl+q; sleep 1; }
stop() { kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 8 || kill -9 "$TW_PID" 2>/dev/null; }

case_tar() {
  python3 -I - "$F/b-backup.tar.gz" <<'PY'
import gzip, sys, tarfile
class Zeros:
    left = 3 << 30
    def read(self, n):
        n = min(n, self.left); self.left -= n
        return bytes(n)
with gzip.GzipFile(sys.argv[1], 'wb', compresslevel=1) as z, tarfile.open(fileobj=z, mode='w') as t:
    for name, size in (('home/zeros.bin', 3 << 30), ('home/last.txt', 0)):
        i = tarfile.TarInfo(name); i.size = size
        t.addfile(i, Zeros() if size else None)
PY
  echo text >"$F/c.txt"; export TMPDIR="$TW_HOME/tmp"; start
  local most=0 s cpu a b i
  xdotool key Down
  for i in $(seq 1 100); do
    s=$(stat -L -c %s /proc/"$TW_PID"/fd/* 2>/dev/null | sort -n | tail -1); [ "${s:-0}" -gt "$most" ] && most=$s
    on archive b-backup && break; sleep 0.1
  done
  tw_check "tar: the archive is listed" on archive b-backup
  echo "  the largest file Panero had open: $((most / 1000000)) MB"
  tw_check "tar: … nothing was unpacked into a file" [ "$most" -lt 100000000 ]
  tw_shot tar-1 "$W"
  # on the way over it, the reading ends
  xdotool key Down; soon 5 on text c.txt; xdotool key Up; sleep 0.8; xdotool key Down; sleep 0.8
  tw_check "tar: the cursor went on: the next file is shown" on text c.txt
  cpu() { awk '{print $14 + $15}' /proc/"$TW_PID"/stat; }
  a=$(cpu); sleep 1.5; b=$(cpu); echo "  CPU used after the cursor went on: $((b - a)) ticks in 1.5 s"
  tw_check "tar: … and Panero does not go on reading" [ $((b - a)) -lt 40 ]
  stop
}

case_lines() {
  python3 -I - "$F" <<'PY'
import sys
d = sys.argv[1] + '/'
open(d + 'b-code.js', 'w').write(''.join('function f%d(a,b){return a+b*%d;}' % (i, i) for i in range(20000))[:380 * 1024])
open(d + 'b2-lines.js', 'w').write(''.join('function f%d(a, b) {\n    return a + b * %d; // sum\n}\n' % (i, i) for i in range(20000))[:380 * 1024])
open(d + 'c-data.xml', 'w').write('<a>' + "<b c='1'>t</b>" * 25000 + '</a>')
open(d + 'd-base64.txt', 'w').write('QUJD' * 125000)
open(d + 'e-large.txt', 'w').write('QUJD' * 520000)
open(d + 'f-words.txt', 'w').write('Every word of this paragraph is on one line. ' * 2000)
PY
  start
  local f slowest ms i
  for f in b-code.js b2-lines.js c-data.xml d-base64.txt e-large.txt f-words.txt; do
    xdotool key Down; slowest=0
    for i in $(seq 1 25); do ms=$(answer); [ "$ms" -gt "$slowest" ] && slowest=$ms; on '\(text\|info\)' "$f" && [ "$i" -gt 6 ] && break; sleep 0.05; done
    echo "  $f: the slowest answer took $slowest ms"
    tw_check "lines: $f is shown" on text "$f"
    tw_check "lines: … and does not stop Panero" [ "$slowest" -lt 700 ]
    sleep 0.3; tw_shot "lines-$f" "$W"
  done
  # what is copied is the file's text, not the pieces it is shown in
  xdotool key Up; xdotool key Up; soon 5 on text d-base64.txt; xdotool key Tab; sleep 0.4; xdotool key ctrl+a ctrl+c; sleep 0.5
  timeout 5 python3 -I - >"$TW_HOME/copied" <<'PY'
import gi
gi.require_version('Gtk', '3.0'); gi.require_version('Gdk', '3.0')
from gi.repository import Gdk, Gtk
Gtk.init([]); print(Gtk.Clipboard.get(Gdk.SELECTION_CLIPBOARD).wait_for_text(), end='')
PY
  tw_check "lines: copied as it is in the file" cmp "$TW_HOME/copied" "$F/d-base64.txt"
  stop
}

for c in $CASES; do "case_$c"; done
tw_finish
