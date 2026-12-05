#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Print mode of the image viewer (D-052, dev/PRINT-PLAN.md §8) in a private
# Xvfb session with a temporary HOME: Ctrl+P in the viewer and Print… in the
# file menu, the Crop tab (zoom and drag behind the frame), photos added and
# removed in the strip, the exact size in the PDF (measured at 300 dpi), the
# Sheet tab (move, Arrange Again, gap), the A4 page, files for a photo lab and
# the remembered settings. No printer is used (PANERO_PRINT_NO_PRINTERS).
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
export PANERO_DEV_HOME="$ROOT/build/dev-print"
DEVHOME="$PANERO_DEV_HOME"
DATA="$ROOT/build/dev-print-data"
SHOTS="$ROOT/build/print-shots"
LOG="$ROOT/build/print-test.log"
rm -rf "$SHOTS" "$DEVHOME" "$DATA"; mkdir -p "$SHOTS"
: > "$LOG"
PASS=0; FAIL=0
check() { # name, command...
  local name="$1"; shift
  if "$@"; then echo "PASS  $name" | tee -a "$LOG"; PASS=$((PASS+1))
  else echo "FAIL  $name" | tee -a "$LOG"; FAIL=$((FAIL+1)); import -window root "$SHOTS/fail-${name//[^A-Za-z0-9]/_}.png" 2>/dev/null; fi
}
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }

"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
kwriteconfig5 --file "$DEVHOME/config/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false
mkdir -p "$DATA/L" "$DATA/R" "$DATA/out"
L="$DATA/L"
convert -size 3000x2000 xc:'#ff0000' -quality 95 "$L/red.jpg"            # 10 × 15 cm at 508 ppi
convert -size 2000x3000 gradient:'#2563eb'-'#f59e0b' -quality 90 "$L/tall.jpg"
convert -size 400x300 gradient:'#16a34a'-'#facc15' "$L/small.png"       # 68 ppi at 10 × 15 cm
convert -size 2400x2400 plasma:fractal -quality 90 "$L/square.jpg"
printf 'not a photo\n' > "$L/note.txt"
red_sum=$(sha256sum "$L/red.jpg")

STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
RUNTIME="$(mktemp -d /tmp/panero-print-run.XXXXXX)"
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$RUNTIME" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local \
       PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 \
       PANERO_PRINT_NO_PRINTERS=1 PANERO_PRINT_TEST_FILE="$DATA/out/print.pdf" PANERO_PRINT_TEST_FOLDER="$DATA/out"
chmod 700 "$XDG_RUNTIME_DIR"; unset WAYLAND_DISPLAY SESSION_MANAGER
Xvfb -displayfd 3 -screen 0 1600x1000x24 -nolisten tcp 3>"$RUNTIME/display" >/dev/null 2>&1 & XPID=$!
for _ in $(seq 1 20); do [ -s "$RUNTIME/display" ] && break; sleep 0.2; done
[ -s "$RUNTIME/display" ] || { echo "FAIL  Xvfb could not start" >&2; kill "$XPID"; rm -rf "$RUNTIME"; exit 1; }
export DISPLAY=":$(cat "$RUNTIME/display")"
RUNLOG="$DEVHOME/print-run.log"
APID=
k() { xdotool key --clearmodifiers "$@"; sleep 0.5; }
lastline() { grep "ui: $1" "$RUNLOG" | tail -1; }
count() { grep -c "ui: $1" "$RUNLOG"; }
wait_for() { # pattern [tries]: waits until the log has it
  for _ in $(seq 1 "${2:-40}"); do grep -q "$1" "$RUNLOG" && return 0; sleep 0.25; done; return 1
}
wait_more() { # pattern before-count: waits for one more line
  for _ in $(seq 1 40); do [ "$(grep -c "$1" "$RUNLOG")" -gt "$2" ] && return 0; sleep 0.25; done; return 1
}
window() { # name pattern
  for _ in $(seq 1 40); do
    local w; w=$(xdotool search --onlyvisible --name "$1" 2>/dev/null | tail -1)
    [ -n "$w" ] && { echo "$w"; return 0; }
    sleep 0.25
  done; return 1
}
geo() { lastline "print geometry" | grep -o " $1=[^ ]*" | cut -d= -f2; }
chip() { lastline "print geometry" | grep -o " sizes=[^ ]*" | cut -d= -f2- | tr '|' '\n' | grep "^$1=" | cut -d= -f2; }
frame_centre() { geo frame | awk -F, '{ printf "%d,%d\n", $1 + $3 / 2, $2 + $4 / 2 }'; }
click_at() { xdotool mousemove "${1%,*}" "${1#*,}" click 1; sleep 0.5; }
photo_centre() { # item id -> x,y centre of its first frame on the sheet
  lastline "print geometry" | grep -o "photos=.*" | cut -d= -f2 | tr '|' '\n' | grep "^$1:" | head -1 \
    | awk -F'[:,]' '{ printf "%d,%d\n", $2 + $4 / 2, $3 + $5 / 2 }'
}
status() { lastline "print status"; }
stop() {
  [ -n "$APID" ] || return 0
  local p; p=$(cat "$PIDFILE" 2>/dev/null)
  [ -n "$p" ] && kill $p 2>/dev/null
  sleep 2
  [ -n "$p" ] && kill -9 $p 2>/dev/null
  kill $APID 2>/dev/null; sleep 0.5; kill -9 $APID 2>/dev/null; wait $APID 2>/dev/null
  APID=
}
trap 'stop; kill "$XPID" 2>/dev/null; rm -rf "$RUNTIME"' EXIT

: > "$RUNLOG"
PIDFILE="$RUNTIME/panero.pid"
dbus-run-session -- bash -c '"$1/usr/bin/panero" --left="$2" --right="$3" & p=$!; echo $p > "$4"; sleep 6; "$1/usr/bin/panero" --image-viewer "$2/red.jpg"; wait $p' \
  bash "$STAGE" "$L" "$DATA/R" "$PIDFILE" >>"$RUNLOG" 2>&1 & APID=$!

# --- From the image viewer: Ctrl+P is Print mode with the photo shown -------
viewer=$(window '^red\.jpg')
check "viewer opened" test -n "$viewer"
xdotool windowfocus "$viewer"; sleep 0.5
k ctrl+p
check "Ctrl+P starts Print mode with the photo shown" wait_for "ui: viewer print 1"
check "Print mode on, one photo" wait_for "ui: print mode on photos=1"
wait_for "print status items=1 .*low=" 40
check "one photo, one sheet, printable" bash -c "grep 'ui: print status' '$RUNLOG' | tail -1 | grep -q 'items=1 sheets=1 printable=1 low=0'"
check "no separate print window" bash -c "! xdotool search --onlyvisible --name '^Print Photos' >/dev/null 2>&1"
check "the Crop tab shows the print frame" bash -c "[ -n \"\$(grep 'ui: print geometry' '$RUNLOG' | tail -1 | grep -o ' frame=[0-9]*,[0-9]*,[0-9]*,[0-9]*')\" ]"
shot crop-tab
# Zoom in at the frame and drag the photo behind it.
c=$(frame_centre)
xdotool mousemove "${c%,*}" "${c#*,}"; sleep 0.2
xdotool click 4 click 4 click 4; sleep 0.5
check "the wheel zooms the photo in the frame" wait_for "ui: print crop zoomed"
before=$(count "print crop moved")
xdotool mousedown 1; sleep 0.2
xdotool mousemove $(( ${c%,*} + 40 )) $(( ${c#*,} + 30 )); sleep 0.2
xdotool mousemove $(( ${c%,*} + 80 )) $(( ${c#*,} + 60 )); sleep 0.2
xdotool mouseup 1; sleep 0.4
check "dragging moves the photo behind the frame" wait_more "ui: print crop moved" "$before"
crop=$(lastline "print crop moved" | grep -o 'crop=[^ ]*')
echo "      $crop" | tee -a "$LOG"
check "the crop moved towards the top left" bash -c "[ -n '$crop' ] && [ '$crop' != 'crop=0.000,0.000,1.000x1.000' ] && LC_ALL=C awk -F'[=,x]' '{ exit (\$2 < 0.3 && \$3 < 0.3) ? 0 : 1 }' <<<'$crop'"
shot crop-zoomed
xdotool mousemove "${c%,*}" "${c#*,}" click --repeat 2 --delay 80 1; sleep 0.5
check "double-click resets the crop" wait_for "ui: print crop reset"
before=$(count "print saved pdf")
k ctrl+p
check "Ctrl+P saves the PDF" wait_more "ui: print saved pdf" "$before"
pdf="$DATA/out/print.pdf"
check "PDF is one A4 page" bash -c "pdfinfo '$pdf' | grep -q 'Pages: *1' && pdfinfo '$pdf' | grep -Eq 'Page size: *595(\.[0-9]+)? x 84[12](\.[0-9]+)? pts \(A4\)'"
pdftoppm -r 300 -png "$pdf" "$DATA/out/page" >/dev/null 2>&1
page=$(ls "$DATA/out"/page*.png 2>/dev/null | head -1)
box=
[ -n "$page" ] && box=$(convert "$page" -fuzz 25% -fill white +opaque '#ff0000' -trim -format '%w %h' info: 2>/dev/null)
echo "      red photo at 300 dpi: $box px (10 × 15 = 15.24 × 10.16 cm = 1800 × 1200)" | tee -a "$LOG"
within() { local w h; read -r w h <<<"$box"; [ -n "${w:-}" ] && [ $((w > 1800 ? w - 1800 : 1800 - w)) -le 4 ] && [ $((h > 1200 ? h - 1200 : 1200 - h)) -le 4 ]; }
check "PDF photo measures 15.24 × 10.16 cm (±0.3 mm)" within
cp "$page" "$SHOTS/pdf-page.png" 2>/dev/null
check "the original is unchanged" bash -c "[ \"\$(sha256sum '$L/red.jpg')\" = '$red_sum' ]"
# The next photo is not in the print; Insert (or + in the strip) adds it.
k Right
check "the next photo is shown, not in the print" wait_for "ui: print photo .* in-print=0"
shot not-in-print
k Insert
check "Insert adds it to the print" wait_for "ui: print included 1 photos=2"
k Insert
check "Insert again takes it out" wait_for "ui: print removed photos=1"
k Escape
check "Esc leaves Print mode, the viewer stays" bash -c "grep -q 'ui: print mode off' '$RUNLOG' && xdotool search --onlyvisible --name '^(red|small|square|tall)' >/dev/null"
k Escape

# --- From the file menu: five files, four photos ----------------------------
eval "$("$ROOT/dev/scripts/xwin.sh")"
xdotool mousemove $((X+300)) $((Y+174)) click 1; sleep 0.5
k Home
before=$(count "menu file")
k shift+F10
wait_more "ui: menu file" "$before"
check "file menu of a text file has no Print" bash -c "! grep 'ui: menu file' '$RUNLOG' | tail -1 | tr '|' '\n' | grep -qx 'Print…'"
k Escape
k Home; k Down; k Insert; k Insert; k Insert; k Insert; k Insert
before=$(count "menu file")
k shift+F10
wait_more "ui: menu file" "$before"
entries=$(lastline "menu file" | sed 's/^.*ui: menu file: //' | tr '|' '\n' | grep -v -e '^---$' -e '^Marked:')
index=$(grep -nx 'Print…' <<<"$entries" | cut -d: -f1)
check "file menu of marked photos has Print…" test -n "$index"
before=$(count "viewer print 4")
for _ in $(seq 1 "${index:-1}"); do xdotool key Down; sleep 0.1; done
k Return
check "Print… opens the viewer in Print mode with the four photos" wait_more "ui: viewer print 4" "$before"
for _ in $(seq 1 40); do status | grep -q "items=4 .*low=1" && break; sleep 0.25; done
check "four photos, the small one with low resolution" bash -c "grep 'ui: print status' '$RUNLOG' | tail -1 | grep -q 'items=4 sheets=[0-9]* printable=1 low=1'"
sheets=$(status | grep -o 'sheets=[0-9]*' | cut -d= -f2)
echo "      four 10 × 15 photos on A4 (PDF, no gap): $sheets sheets" | tee -a "$LOG"
viewer=$(xdotool search --onlyvisible --name '^(red|small|square|tall)' 2>/dev/null | tail -1)
shot panel-print

# --- Sheet tab: move, Arrange Again, double-click to crop -------------------
click_at "$(geo sheet-tab)"
check "Sheet tab" wait_for "ui: print tab sheet"
sleep 0.5
shot sheet-tab
first=$(photo_centre 1); second=$(photo_centre 2)
if [ -n "$first" ] && [ -n "$second" ]; then
  xdotool mousemove "${first%,*}" "${first#*,}" mousedown 1; sleep 0.2
  xdotool mousemove $(( ${first%,*} + 20 )) $(( ${first#*,} + 20 )); sleep 0.2
  xdotool mousemove "${second%,*}" "${second#*,}"; sleep 0.2
  xdotool mouseup 1; sleep 0.6
fi
check "dragging moves a photo" wait_for "ui: print moved"
check "a photo on another is a problem" bash -c "grep 'ui: print status' '$RUNLOG' | tail -1 | grep -q 'printable=0 .*overlap'"
shot overlap
click_at "$(geo arrange)"
check "Arrange Again fixes it" bash -c "grep 'ui: print arranged' '$RUNLOG' >/dev/null && grep 'ui: print status' '$RUNLOG' | tail -1 | grep -q 'printable=1'"
second=$(photo_centre 2)
before=$(count "print tab crop")
xdotool mousemove "${second%,*}" "${second#*,}" click --repeat 2 --delay 80 1; sleep 0.6
check "double-click on the sheet opens that photo in the Crop tab" wait_more "ui: print tab crop" "$before"
# The gap between the photos can be changed (owner note on R6).
click_at "$(geo sheet-tab)"
click_at "$(geo gap)"
k ctrl+a; xdotool type 2; k Tab
check "gap 2 mm" wait_for "ui: print gap 2"

# --- The A4 page on small.png: no own margin, so it fits a PDF's A4 -------------
click_at "$(geo crop-tab)"
for _ in 1 2 3 4; do
  lastline "print photo" | grep -q "small.png" && break
  k Right
done
check "small.png shown" bash -c "grep 'ui: print photo' '$RUNLOG' | tail -1 | grep -q 'small.png in-print=1'"
sleep 0.5
click_at "$(chip a4)"
check "A4 page chosen" wait_for "ui: print size a4"
check "the A4 page fits A4 (no margin of Panero's own)" bash -c "grep 'ui: print status' '$RUNLOG' | tail -1 | grep -q 'printable=1'"
shot a4-page

# --- Files for a photo lab: one JPEG per photo at its exact size --------------
click_at "$(geo sheet-tab)"
click_at "$(geo target)"
k Down; k Return
check "photo lab chosen" wait_for "ui: print target images"
before=$(count "print saved images")
k ctrl+p
check "Ctrl+P exports the images" wait_more "ui: print saved images" "$before"
check "red at 10 × 15: 1800 × 1200 px, 300 ppi" bash -c "[ \"\$(identify -format '%w %h %x' -units PixelsPerInch '$DATA/out/red_10x15.jpg')\" = '1800 1200 300' ]"
check "tall at 10 × 15: 1200 × 1800 px, 300 ppi" bash -c "[ \"\$(identify -format '%w %h %x' -units PixelsPerInch '$DATA/out/tall_10x15.jpg')\" = '1200 1800 300' ]"
check "small at A4 keeps its own pixels (no enlarging)" bash -c "[ \"\$(identify -format '%w %h' '$DATA/out/small_21x29.7cm.jpg')\" = '400 283' ]"
check "square at 10 × 15 is cropped to 10 × 15" bash -c "set -- \$(identify -format '%w %h' '$DATA/out/square_10x15.jpg'); [ \$((\$1 * 100 / \$2)) -eq 66 ] || [ \$((\$2 * 100 / \$1)) -eq 66 ]"
ls "$DATA/out" >> "$LOG"
shot images

# Remembered settings.
k Escape
check "Esc leaves Print mode" wait_more "ui: print mode off" 1
check "settings remembered" bash -c "grep -A12 '^\[Panero Print\]' '$DEVHOME/config/panerorc' | grep -q '^Target=images' && grep -A12 '^\[Panero Print\]' '$DEVHOME/config/panerorc' | grep -q '^Gap=2'"
k Escape

stop
echo "print: $PASS passed, $FAIL failed" | tee -a "$LOG"
[ "$FAIL" -eq 0 ]
