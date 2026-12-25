#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: the panel's metadata columns (FM-5) in a private Xvfb session with
# a throwaway HOME (build/metadata-columns-home):
# - Dimensions, Duration, Pages, Artist, Album and Camera of a picture, a photo
#   with its camera, music with tags, a video and a PDF; nothing for a text file;
# - nothing is read on a cloud drive (a mount);
# - in a folder of 300 pictures only the rows on screen (and a page around them)
#   are read, the end of the list after End;
# - a click on a column's title sorts by it (files without the value last, in
#   both directions); then every row is read;
# - the column menu groups the details.
#   dev/scripts/gui-metadata-columns-test.sh   (pictures: build/metadata-columns-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup metadata-columns
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false
# one of them: the reader fills in every fact, and more columns would not fit this
# panel's width (its title must be on screen to be clicked)
for key in Duration; do
  kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group KrInterDetailedView --key "Show $key" true
done

M="$TW_HOME/Media"
CLOUD="$XDG_CACHE_HOME/panero/mounts/TestDrive"
rm -rf "$TW_HOME/Media" "$XDG_CACHE_HOME/panero/mounts"
mkdir -p "$M/Many" "$CLOUD"
convert -size 320x240 xc:skyblue "$M/pic.png"
convert -size 400x300 gradient:'#2563eb'-'#f59e0b' -quality 90 "$M/photo.jpg"
convert -size 64x48 xc:orange "$M/small.png"
printf 'just text\n' > "$M/notes.txt"
ffmpeg -v error -f lavfi -i sine=frequency=440:duration=3 -metadata artist="Test Artist" -metadata album="Test Album" -c:a flac "$M/song.flac"
ffmpeg -v error -f lavfi -i testsrc=size=320x240:rate=10:duration=2 -c:v mpeg4 "$M/clip.mkv"
# the photo's camera (EXIF Make and Model) and a PDF of three pages, written here
python3 -I - "$M/photo.jpg" "$M/doc.pdf" <<'PY'
import struct, sys
jpg_path, pdf_path = sys.argv[1], sys.argv[2]
def exif(make, model):
    tags = ((0x010F, make.encode() + b'\0'), (0x0110, model.encode() + b'\0'))
    data_offset = 8 + 2 + len(tags) * 12 + 4
    entries, extra = b'', b''
    for tag, value in tags:
        entries += struct.pack('<HHII', tag, 2, len(value), data_offset + len(extra))
        extra += value
    payload = b'Exif\0\0' + b'II*\0' + struct.pack('<I', 8) + struct.pack('<H', len(tags)) + entries + struct.pack('<I', 0) + extra
    return b'\xff\xe1' + struct.pack('>H', len(payload) + 2) + payload
jpg = open(jpg_path, 'rb').read()
assert jpg[:2] == b'\xff\xd8'
open(jpg_path, 'wb').write(jpg[:2] + exif('Canon', 'Canon EOS R6') + jpg[2:])
objects = ['<< /Type /Catalog /Pages 2 0 R >>', '<< /Type /Pages /Kids [3 0 R 4 0 R 5 0 R] /Count 3 >>'] + \
          ['<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] >>'] * 3
out, offsets = b'%PDF-1.4\n', []
for number, body in enumerate(objects, 1):
    offsets.append(len(out))
    out += ('%d 0 obj\n%s\nendobj\n' % (number, body)).encode()
xref = len(out)
out += ('xref\n0 %d\n0000000000 65535 f \n' % (len(objects) + 1)).encode()
for offset in offsets:
    out += ('%010d 00000 n \n' % offset).encode()
out += ('trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n' % (len(objects) + 1, xref)).encode()
open(pdf_path, 'wb').write(out)
PY
for i in $(seq -w 1 300); do cp "$M/small.png" "$M/Many/img-$i.png"; done
rm "$M/small.png"
cp "$M/pic.png" "$CLOUD/cloudpic.png"

tw_start --left="$M" --right="$CLOUD"
LOG="$TW_LOG"
win=$(tw_main_window 20)
tw_check "Panero starts" test -n "$win"
sleep 3
eval "$(xdotool getwindowgeometry --shell "$win" | sed 's/^/W_/')"
k() { xdotool key --clearmodifiers --delay 80 "$@"; sleep 0.5; }
count() { grep -c -- "$1" "$LOG"; }
wait_more() { # pattern before-count [tries]
  for _ in $(seq 1 "${3:-40}"); do [ "$(grep -c -- "$1" "$LOG")" -gt "$2" ] && return 0; sleep 0.25; done; return 1
}
wait_for() { wait_more "$1" 0 "${2:-40}"; }
left_panel() { xdotool windowfocus --sync "$win" 2>/dev/null; xdotool mousemove $((W_X + 300)) $((W_Y + W_HEIGHT * 2 / 3)) click 1; sleep 0.5; }
place() { # column title: x,y in the left panel's header (the view with the smallest x)
  grep 'ui: column places' "$LOG" | tail -6 | awk -v want="$1" '{
      for (i = 1; i <= NF; i++) if (index($i, want "=") == 1) { split(substr($i, length(want) + 2), p, ","); print p[1] "," p[2] } }' \
    | sort -t, -k1,1n | head -1
}
click_at() { xdotool mousemove --sync "${1%,*}" "${1#*,}"; sleep 0.3; xdotool click "${2:-1}"; sleep 0.8; }

# --- the values -------------------------------------------------------------------
tw_check "a picture's dimensions" wait_for 'pic.png{320x240}'
tw_check "a photo's dimensions and camera" wait_for 'photo.jpg{400x300,camera=Canon EOS R6}'
tw_check "music: duration, artist and album" wait_for 'song.flac{duration=3,artist=Test Artist,album=Test Album}'
tw_check "a video's dimensions and duration" wait_for 'clip.mkv{320x240,duration=2}'
tw_check "a PDF's pages" wait_for 'doc.pdf{pages=3}'
tw_check "… nothing for a text file" bash -c "! grep -q 'notes.txt{' '$LOG'"
sleep 2
tw_check "… nothing is read on a cloud drive" bash -c "! grep -q 'cloudpic.png' '$LOG' && ! grep -q 'ui: file facts read=[0-9]* rows=1 ' '$LOG'"
left_panel
tw_shot 01-columns

# --- sorting by a column's title ------------------------------------------------------
xy=$(place Duration)
tw_check "the column titles are traced" test -n "$xy"
before=$(count 'ui: file facts sorted column=Duration up')
click_at "$xy"
tw_check "Duration sorts the shortest first, files without one after them" \
  wait_more 'ui: file facts sorted column=Duration up: clip.mkv|song.flac|doc.pdf|notes.txt|photo.jpg|pic.png' "$before"
click_at "$(place Duration)"
tw_check "… the longest first the other way, still followed by the others A to Z" \
  wait_for 'ui: file facts sorted column=Duration down: song.flac|clip.mkv|doc.pdf|notes.txt|photo.jpg|pic.png'
tw_shot 02-sorted
click_at "$(place Name)"

# --- only the rows on screen ---------------------------------------------------------
left_panel; k Home
before=$(count 'rows=301 ')
xdotool type --delay 60 "Many"; sleep 0.6; k Return
tw_check "a folder of 300 pictures is read" wait_more 'rows=301 ' "$before" 60
sleep 2
first=$(grep 'rows=301 ' "$LOG" | head -1)
read_first=$(grep 'rows=301 ' "$LOG" | sed 's/^.*read=\([0-9]*\) rows=301 .*$/\1/' | paste -sd+ | bc)
echo "      read before scrolling: $read_first"
tw_check "… only the rows on screen and a page around them" bash -c "[ '$read_first' -lt 150 ] && ! grep 'rows=301 ' '$LOG' | grep -q 'img-300.png'"
before=$(count 'img-300.png{64x48}')
k End
tw_check "End reads the end of the list" wait_more 'img-300.png{64x48}' "$before"
tw_check "… and not the middle" bash -c "! grep -q 'img-150.png{' '$LOG'"
tw_shot 03-many
before=$(count 'ui: file facts sorted column=Duration up')
click_at "$(place Duration)"
tw_check "sorting by a metadata column reads every row" wait_for 'img-150.png{64x48}' 80
tw_check "… files without the value sort by name" wait_more 'ui: file facts sorted column=Duration up: img-001.png|img-002.png|img-003.png' "$before"
click_at "$(place Name)"

# --- the column menu --------------------------------------------------------------------
click_at "$(place Name)" 3
sleep 0.5
tw_shot 04-column-menu
k Escape

cp "$LOG" "$TW_ROOT/build/metadata-columns-test.log" 2>/dev/null
tw_finish
