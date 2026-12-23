#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Print… and Photo Sheet… of the image viewer (D-053, dev/PRINT-PLAN.md) in a
# private Xvfb session with a temporary HOME: Ctrl+P in the viewer (Fill the
# paper, 10 × 15 measured in the PDF at 300 dpi, the print following the
# photo shown, each photo on its own paper), the crop step (C, drag, Enter,
# Esc), JPEG files for a lab, Photo Sheet… from the file menu (sheets as JPEG
# files for a kiosk, without an edge; sizes, moving, Arrange Again, removing,
# the wheel through the sheets) and the remembered settings; the grab band at
# the window's edge. D-054: the Print button's menu, Panero's Save popup
# (name, numbers, replacing), Custom's grayed fields and Enter, the sizes in
# the crop step, and closing with an unsaved sheet. DOC-4: Create PDF… from
# the file menu (Save as PDF, Original or Smaller). No printer is used
# (PANERO_PRINT_NO_PRINTERS).
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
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
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 \
       PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 \
       PANERO_PRINT_NO_PRINTERS=1 PANERO_RESIZE_BAND=1 PANERO_PRINT_TEST_FOLDER="$DATA/out"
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
paperchip() { lastline "print geometry" | grep -o " papers=[^ ]*" | cut -d= -f2- | tr '|' '\n' | grep "^$1=" | cut -d= -f2; }
view_centre() { lastline "print crop geometry" | grep -o 'view=[^ ]*' | cut -d= -f2 | awk -F, '{ printf "%d,%d\n", $1 + $3 / 2, $2 + $4 / 2 }'; }
click_at() { xdotool mousemove "${1%,*}" "${1#*,}" click 1; sleep 0.5; }
photo_centre() { # n -> x,y centre of the n-th photo shown on the sheets
  lastline "print geometry" | grep -o "photos=.*" | cut -d= -f2 | tr '|' '\n' | grep . | sed -n "${1}p" \
    | awk -F'[:,]' '{ printf "%d,%d\n", $2 + $4 / 2, $3 + $5 / 2 }'
}
status() { lastline "print status"; }
save_with() { # name: Ctrl+P, then the Save popup: the name typed (empty: as suggested), Enter
  local before; before=$(count "print save dialog")
  k ctrl+p
  wait_more "ui: print save dialog" "$before" || return 1
  sleep 0.5
  shot "save-popup-${1:-suggested}"
  if [ -n "$1" ]; then xdotool key ctrl+a; xdotool type --delay 30 "$1"; sleep 0.3; fi
  k Return
}
stop() {
  [ -n "$APID" ] || return 0
  local p; p=$(cat "$PIDFILE" 2>/dev/null)
  [ -n "$p" ] && kill $p 2>/dev/null
  sleep 2
  [ -n "$p" ] && kill -9 $p 2>/dev/null
  kill $APID 2>/dev/null; sleep 0.5; kill -9 $APID 2>/dev/null; wait $APID 2>/dev/null
  APID=
}
test_on_exit 'stop; kill "$XPID" 2>/dev/null; test_remove "$RUNTIME"'

: > "$RUNLOG"
PIDFILE="$RUNTIME/panero.pid"
dbus-run-session -- bash -c '"$1/usr/bin/panero" --left="$2" --right="$3" & p=$!; echo $p > "$4"; sleep 6; "$1/usr/bin/panero" --image-viewer "$2/red.jpg"; wait $p' \
  bash "$STAGE" "$L" "$DATA/R" "$PIDFILE" >>"$RUNLOG" 2>&1 & APID=$!

# --- Print… from the image viewer: Ctrl+P, the photo shown ---------------------
viewer=$(window '^red\.jpg')
check "viewer opened" test -n "$viewer"
xdotool windowfocus "$viewer"; sleep 0.5
shot viewer-header
wait_for "ui: viewer header print=" 20
click_at "$(lastline "viewer header" | grep -o 'print=[^ ]*' | cut -d= -f2)"
check "a click on Print opens its menu (D-054)" bash -c "sleep 0.5; grep -q 'ui: viewer print menu' '$RUNLOG' && ! grep -q 'ui: viewer print 1' '$RUNLOG'"
shot print-menu
k Escape
k ctrl+p
check "Ctrl+P starts Print with the photo shown" wait_for "ui: viewer print 1 kind=print"
check "Print on, one photo" wait_for "ui: print mode on kind=print photos=1"
wait_for "print status items=1 .*low=" 40
check "one photo, one sheet, printable" bash -c "grep 'ui: print status' '$RUNLOG' | tail -1 | grep -q 'items=1 sheets=1 printable=1 low=0'"
check "the paper turns with the landscape photo" bash -c "grep 'ui: print paper ' '$RUNLOG' | tail -1 | grep -q 'landscape=1'"
check "no separate print window" bash -c "! xdotool search --onlyvisible --name '^Print Photos' >/dev/null 2>&1"
shot print-fill
before=$(count "print saved pdf")
save_with print
check "the Save popup suggests the photo's name and the paper" bash -c "grep 'ui: print save dialog' '$RUNLOG' | tail -1 | grep -q 'name=red A4 files=1'"
check "Save PDF… saves under the typed name" wait_more "ui: print saved pdf $DATA/out/print.pdf" "$before"
pdf="$DATA/out/print.pdf"
check "PDF is one landscape A4 page" bash -c "pdfinfo '$pdf' | grep -q 'Pages: *1' && pdfinfo '$pdf' | grep -Eq 'Page size: *84[12](\.[0-9]+)? x 595(\.[0-9]+)? pts'"
measure() { # pdf -> "w h" of the red area at 300 dpi
  rm -f "$DATA/out"/page*.png
  pdftoppm -r 300 -png "$1" "$DATA/out/page" >/dev/null 2>&1
  local page; page=$(ls "$DATA/out"/page*.png 2>/dev/null | head -1)
  [ -n "$page" ] && convert "$page" -fuzz 25% -fill white +opaque '#ff0000' -bordercolor white -border 1 -trim -format '%w %h' info: 2>/dev/null
}
near() { # "w h" w h tolerance
  local w h; read -r w h <<<"$1"
  [ -n "${w:-}" ] && [ $((w > $2 ? w - $2 : $2 - w)) -le $4 ] && [ $((h > $3 ? h - $3 : $3 - h)) -le $4 ]
}
box=$(measure "$pdf")
echo "      Fill the paper at 300 dpi: $box px (A4 landscape = 3508 × 2480)" | tee -a "$LOG"
check "Fill the paper covers the whole A4 page" near "$box" 3508 2480 4
click_at "$(chip 10x15)"
check "10 × 15 chosen" wait_for "ui: print size 10x15"
before=$(count "print saved pdf")
save_with print
k alt+r
check "an existing file is replaced only after asking" wait_more "ui: print saved pdf $DATA/out/print.pdf" "$before"
box=$(measure "$pdf")
echo "      red photo at 300 dpi: $box px (10 × 15 = 15.24 × 10.16 cm = 1800 × 1200)" | tee -a "$LOG"
check "PDF photo measures 15.24 × 10.16 cm (±0.3 mm)" near "$box" 1800 1200 4
check "the original is unchanged" bash -c "[ \"\$(sha256sum '$L/red.jpg')\" = '$red_sum' ]"

# Custom: the fields are shown grayed; a click chooses Custom, Enter applies.
custom=$(geo custom)
check "Custom's fields are shown while 10 × 15 is chosen" test "${custom:--}" != "-"
click_at "$custom"
check "a click on the grayed fields chooses Custom" wait_for "ui: print size custom"
xdotool key ctrl+a; xdotool type 12; k Return
check "Enter applies the typed width" wait_for "ui: print custom 120.0x"
click_at "$(chip 10x15)"
wait_for "ui: print size 10x15"

# The print follows the photo shown until photos are added by hand.
k Right
check "the print follows the next photo" bash -c "sleep 1; grep 'ui: print photo' '$RUNLOG' | tail -1 | grep -q 'small.png in-print=1'"
k Left
k Insert
check "Insert takes red out: the print no longer follows" wait_for "ui: print removed photos=0"
k Right
check "small.png is now not in the print" bash -c "sleep 0.5; grep 'ui: print photo' '$RUNLOG' | tail -1 | grep -q 'small.png in-print=0'"
k Insert
k Left
k Insert
check "Insert adds photos: two photos" wait_for "ui: print photos=2"
for _ in $(seq 1 40); do status | grep -q "items=2" && break; sleep 0.25; done
check "each photo on its own paper" bash -c "grep 'ui: print status' '$RUNLOG' | tail -1 | grep -q 'items=2 sheets=2'"
k Right
check "Right now shows small.png without changing the print" bash -c "sleep 0.5; grep 'ui: print photo' '$RUNLOG' | tail -1 | grep -q 'small.png in-print=1' && grep 'ui: print status' '$RUNLOG' | tail -1 | grep -q 'items=2'"
k Left

# --- The crop step: C, drag, Enter; Esc cancels ---------------------------------
k c
check "C opens the crop step for red" wait_for "ui: print crop open red.jpg"
wait_for "ui: print crop geometry" 20
# The frame's top-left handle: the 3:2 photo fitted in the view, 40 px around it.
corner=$(lastline "print crop geometry" | grep -o 'view=[^ ]*' | cut -d= -f2 \
  | awk -F, '{ w = $3 - 80; h = $4 - 80; if (w / h > 1.5) w = h * 1.5; else h = w / 1.5;
               printf "%d,%d\n", $1 + $3 / 2 - w / 2 + 2, $2 + $4 / 2 - h / 2 + 2 }')
shot crop-step
before=$(count "print crop moved")
if [ -n "$corner" ]; then
  xdotool mousemove "${corner%,*}" "${corner#*,}" mousedown 1; sleep 0.2
  xdotool mousemove $(( ${corner%,*} + 30 )) $(( ${corner#*,} + 20 )); sleep 0.2
  xdotool mousemove $(( ${corner%,*} + 90 )) $(( ${corner#*,} + 60 )); sleep 0.2
  xdotool mouseup 1; sleep 0.4
fi
check "dragging a handle changes the frame" wait_more "ui: print crop moved" "$before"
shot crop-dragged
k Return
check "Enter keeps the crop" wait_for "ui: print crop done red.jpg"
check "back on the sheets" bash -c "sleep 0.5; grep 'ui: print geometry' '$RUNLOG' | tail -1 | grep -q 'cropview=-'"
shot crop-done
before=$(count "print crop open")
k c
wait_more "ui: print crop open" "$before"
before=$(count "print crop geometry")
wait_more "ui: print crop geometry" "$before"
crop_chip=$(lastline "print crop geometry" | grep -o ' sizes=[^ ]*' | cut -d= -f2- | tr '|' '\n' | grep '^13x18=' | cut -d= -f2)
check "the crop step shows the size chips" test -n "$crop_chip" -a "$crop_chip" != "-"
click_at "$crop_chip"
check "a size chosen in the crop step" bash -c "sleep 0.5; grep -q 'ui: print size 13x18' '$RUNLOG' && grep 'ui: print geometry' '$RUNLOG' | tail -1 | grep -qv 'cropview=-'"
shot crop-sizes
k Escape
check "Esc cancels the crop step, the size too, and stays in Print" bash -c "sleep 0.5; grep -q 'ui: print crop cancelled size=10x15' '$RUNLOG' && ! grep -q 'ui: print mode off' '$RUNLOG'"

# JPEG files for a photo lab: one per photo at its exact size.
click_at "$(geo target)"
k End; k Up; k Return
check "JPEG files for a lab chosen" wait_for "ui: print target images"
check "the paper section says there is no paper (D-058 J1)" bash -c "sleep 0.3; grep 'ui: print paper note' '$RUNLOG' | tail -1 | grep -q 'No paper: each photo is saved as its own file'"
before=$(count "print saved images")
save_with lab
check "two photos: the suggested name is Photos 10x15" bash -c "grep 'ui: print save dialog' '$RUNLOG' | tail -1 | grep -q 'name=Photos 10x15 files=2'"
check "Save JPEG… saves the JPEG files" wait_more "ui: print saved images" "$before"
check "several files are numbered after the name" bash -c "[ -f '$DATA/out/lab 1.jpg' ] && [ -f '$DATA/out/lab 2.jpg' ]"
sizes=$(identify -format '%w %h %x\n' -units PixelsPerInch "$DATA/out/lab 1.jpg" "$DATA/out/lab 2.jpg" 2>/dev/null)
check "red at 10 × 15: 1800 × 1200 px, 300 ppi" bash -c "grep -qx '1800 1200 300' <<<'$sizes'"
check "small keeps its own pixels (no enlarging)" bash -c "awk '\$1 <= 400 && \$2 <= 300 { ok = 1 } END { exit !ok }' <<<'$sizes'"
shot print-images
# Show in Panero: the saved files in a panel, never the system's file manager
check "the notice offers Show in Panero" wait_for "ui: print notice show-in-panero="
click_at "$(lastline "print notice show-in-panero" | sed 's/^.*show-in-panero=//')"
check "Show in Panero: the folder in a panel, the files selected" \
  bash -c "for _ in \$(seq 1 20); do grep 'ui: reveal' '$RUNLOG' | tail -1 | grep -q 'folder=$DATA/out current=lab 1.jpg selected=2' && exit 0; sleep 0.25; done; exit 1"
# the viewer in front again (no window manager here)
v=$(xdotool search --onlyvisible --name '^(red|small|square|tall)' 2>/dev/null | tail -1); [ -n "$v" ] && xdotool windowraise "$v" windowfocus "$v"; sleep 0.5

# Print… can also save its sheets as JPEG: the photo on the paper (D-058 J1).
click_at "$(geo target)"
k End; k Return
check "Sheets as JPEG Files in Print" wait_for "ui: print target sheets"
before=$(count "print saved images")
save_with "print sheets"
check "the suggested name says the paper: Photos 10x15 on A4" bash -c "grep 'ui: print save dialog' '$RUNLOG' | tail -1 | grep -q 'name=Photos 10x15 on A4 files=2'"
check "Print saves one A4 sheet per photo" wait_more "ui: print saved images" "$before"
sizes=$(identify -format '%w %h\n' "$DATA/out/print sheets 1.jpg" 2>/dev/null)
check "each sheet is an A4 at 300 ppi" bash -c "grep -Eqx '(2480 3508|3508 2480)' <<<'$sizes'"
click_at "$(geo target)"
k End; k Up; k Return
check "back to JPEG files for a lab" wait_for "ui: print target images"
shot print-sheets-jpeg

# The way to Photo Sheet, with the two photos.
click_at "$(geo link)"
check "Photo Sheet… from Print keeps the photos" wait_for "ui: print mode on kind=sheet photos=2"
k Escape
check "Esc leaves, the viewer stays" bash -c "sleep 0.5; grep -q 'ui: print mode off' '$RUNLOG' && xdotool search --onlyvisible --name '^(red|small|square|tall)' >/dev/null"

# The grab band at the window's left edge (handed to the window manager).
read -r WX WY WW WH < <(xdotool getwindowgeometry --shell "$viewer" | awk -F= '/^X=/{x=$2}/^Y=/{y=$2}/^WIDTH=/{w=$2}/^HEIGHT=/{h=$2} END{print x, y, w, h}')
xdotool mousemove $((WX + 3)) $((WY + WH / 2)) click 1; sleep 0.4
check "a press at the left edge asks to resize the window" wait_for "ui: resize band edges=2 "
xdotool mousemove $((WX + WW - 4)) $((WY + WH - 4)) click 1; sleep 0.4
check "the bottom right corner resizes both ways" wait_for "ui: resize band edges=12 "
# Photo Sheet with two photos, not saved: closing asks; Close Without Saving.
k Escape
check "closing after Photo Sheet with photos asks" wait_for "ui: print leave asked"
k alt+w
check "Close Without Saving closes the viewer" bash -c "sleep 0.5; grep -q 'ui: print leave without saving' '$RUNLOG' && ! xdotool search --onlyvisible --name '^(red|small|square|tall)' >/dev/null"

# --- Photo Sheet… from the file menu: four photos -------------------------------
eval "$("$ROOT/dev/scripts/xwin.sh")"
# "Show in Panero" opened the folder of the JPEG files in a tab of its own (D-069): the
# photos' tab is still there, close the new one
check "Show in Panero kept the photos' tab" grep -q 'ui: reveal tab=new' "$RUNLOG"
xdotool mousemove $((X+500)) $((Y+500)) click 1; sleep 0.5
k ctrl+w; sleep 0.5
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
check "file menu of marked photos has Print…" bash -c "grep -qx 'Print…' <<<'$entries'"
index=$(grep -nx 'Photo Sheet…' <<<"$entries" | cut -d: -f1)
check "file menu of marked photos has Photo Sheet…" test -n "$index"
before=$(count "viewer print 4 kind=sheet")
for _ in $(seq 1 "${index:-1}"); do xdotool key Down; sleep 0.1; done
k Return
check "Photo Sheet… opens the viewer with the four photos" wait_more "ui: viewer print 4 kind=sheet" "$before"
for _ in $(seq 1 40); do status | grep -q "items=4 .*low=1" && break; sleep 0.25; done
check "four 10 × 15 photos, four 10 × 15 sheets, the small one low" bash -c "grep 'ui: print status' '$RUNLOG' | tail -1 | grep -q 'items=4 sheets=4 printable=1 low=1'"
check "sheets as JPEG files by default" bash -c "grep 'ui: print target' '$RUNLOG' | tail -1 | grep -q 'target sheets'"
viewer=$(xdotool search --onlyvisible --name '^(red|small|square|tall)' 2>/dev/null | tail -1)
# Tall enough for the whole panel (a test screen of 1600 × 1000).
xdotool windowmove "$viewer" 0 0 windowsize "$viewer" 1500 980; sleep 1
k Right; k Left
shot sheet-kiosk
before=$(count "print saved images")
save_with ""
check "the sheet's suggested name: Photo sheet 10x15 and the date" bash -c "grep 'ui: print save dialog' '$RUNLOG' | tail -1 | grep -q 'name=Photo sheet 10x15 $(date +%F) files=4'"
check "Ctrl+P saves the sheets as JPEG" wait_more "ui: print saved images" "$before"
files=$(lastline "print saved images" | sed 's/^.*saved images //' | tr '|' '\n')
check "four sheet files" bash -c "[ \$(grep -c . <<<'$files') -eq 4 ]"
check "named Photo sheet 10x15 DATE 1.jpg … 4.jpg" bash -c "grep -q 'Photo sheet 10x15 $(date +%F) 4.jpg' <<<'$files'"
first=$(head -1 <<<"$files")
check "a 10 × 15 sheet is 1800 × 1200 px at 300 ppi" bash -c "[ \"\$(identify -format '%w %h %x' -units PixelsPerInch '$first')\" = '1800 1200 300' ]"
check "no white edge on the sheet" bash -c "[ \"\$(convert '$first' -crop 4x4+0+0 -format '%[fx:mean>0.97?1:0]' info:)\" = 0 ]"
cp "$first" "$SHOTS/kiosk-sheet.jpg" 2>/dev/null

# The wheel goes through the sheets.
p=$(photo_centre 1)
before=$(count "print sheet shown")
[ -n "$p" ] && { xdotool mousemove "${p%,*}" "${p#*,}"; for _ in 1 2 3 4 5 6; do xdotool click 5; sleep 0.1; done; }
check "the wheel scrolls to the next sheet" wait_more "ui: print sheet shown" "$before"
before=$(count "print sheet shown")
click_at "$(geo next)"
check "the sheet bar's arrow shows the next sheet" wait_more "ui: print sheet shown" "$before"
before=$(count "print sheet zoom")
k plus
check "+ zooms the sheets, not the viewer's photo" wait_more "ui: print sheet zoom" "$before"
k 0

# A4: two 10 × 15 per sheet; move one onto the other, Arrange Again.
click_at "$(paperchip 3)"
check "A4 sheet" wait_for "ui: print paper chosen A4"
for _ in $(seq 1 40); do status | grep -q "items=4 sheets=2" && break; sleep 0.25; done
check "four 10 × 15 on two A4 sheets" bash -c "grep 'ui: print status' '$RUNLOG' | tail -1 | grep -q 'items=4 sheets=2 printable=1'"
click_at "$(geo previous)"
sleep 0.5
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
check "Arrange Again fixes it" bash -c "sleep 0.5; grep 'ui: print arranged' '$RUNLOG' >/dev/null && grep 'ui: print status' '$RUNLOG' | tail -1 | grep -q 'printable=1'"

# The selected photo: passport size, arranged again; then removed.
second=$(photo_centre 2)
click_at "$second"
check "a photo chosen on the sheet is shown" bash -c "sleep 0.5; grep 'ui: print photo' '$RUNLOG' | tail -1 | grep -q 'in-print=1'"
click_at "$(chip passport)"
check "passport size for the selected photo" wait_for "ui: print size passport"
check "arranged again after the size change" bash -c "grep 'ui: print status' '$RUNLOG' | tail -1 | grep -q 'printable=1'"
click_at "$(geo remove)"
check "Remove takes it off the sheet" wait_for "ui: print removed photos=3"
k Insert
check "added again (crop and size kept)" bash -c "sleep 0.5; grep 'ui: print photos=4' '$RUNLOG' >/dev/null"
click_at "$(geo gap)"
k ctrl+a; xdotool type 2; k Tab
check "gap 2 mm" wait_for "ui: print gap 2"
shot sheet-a4

# Remembered settings.
k Escape
check "Esc leaves Photo Sheet" bash -c "sleep 0.5; [ \$(grep -c 'ui: print mode off' '$RUNLOG') -ge 2 ]"
cfg() { grep -A20 '^\[Panero Print\]' "$DEVHOME/config/panerorc" | grep -q "^$1\$"; }
remembered() { cfg 'Target=images' && cfg 'Size=10x15' && cfg 'Sheet Target=sheets' && cfg 'Sheet Paper=A4' && cfg 'Gap=2'; }
check "settings remembered" remembered

# Closing the window with an unsaved sheet asks (D-054 C1).
k Escape
check "closing with an unsaved sheet asks" wait_for "ui: print leave asked"
check "the sheet is shown again for the question" wait_for "ui: print mode resumed photos=4"
shot close-question
k Escape
check "Cancel keeps the viewer open" bash -c "sleep 0.5; grep -q 'ui: print leave cancelled' '$RUNLOG' && xdotool search --onlyvisible --name '^(red|small|square|tall)' >/dev/null"
# Xvfb has no window manager to give the focus back after the question.
xdotool windowfocus "$viewer"; sleep 0.5
k Escape
before=$(count "print leave asked")
k Escape
wait_more "ui: print leave asked" "$before"
before=$(count "print saved images")
k Return
check "Save… opens the Save popup" bash -c "sleep 1; grep 'ui: print leave save' '$RUNLOG' >/dev/null"
k Return
check "the sheets are saved" wait_more "ui: print saved images" "$before"
check "then the viewer closes" bash -c "for _ in \$(seq 1 20); do xdotool search --onlyvisible --name '^(red|small|square|tall)' >/dev/null || exit 0; sleep 0.25; done; exit 1"

# --- Create PDF… (DOC-4) from the file menu: Print with "Save as PDF" and a quality --
main=$(xdotool search --onlyvisible --class panero 2>/dev/null | head -1)
[ -n "$main" ] && xdotool windowfocus "$main"; sleep 0.5
before=$(count "menu file")
k shift+F10
wait_more "ui: menu file" "$before"
entries=$(lastline "menu file" | sed 's/^.*ui: menu file: //' | tr '|' '\n' | grep -v -e '^---$' -e '^Marked:')
index=$(grep -nx 'Create PDF…' <<<"$entries" | cut -d: -f1)
check "file menu of marked photos has Create PDF…" test -n "$index"
before=$(count "viewer print 4 kind=pdf")
for _ in $(seq 1 "${index:-1}"); do xdotool key Down; sleep 0.1; done
k Return
check "Create PDF… opens Photos with the four photos" wait_more "ui: viewer print 4 kind=pdf" "$before"
check "Print starts as Create PDF" wait_for "ui: print mode on kind=pdf photos=4"
check "the target is Save as PDF, whatever Print used last" bash -c "sleep 0.5; grep 'ui: print target' '$RUNLOG' | tail -1 | grep -q 'target pdf$'"
check "the title is Create PDF" bash -c "grep 'ui: print title' '$RUNLOG' | tail -1 | grep -q 'title Create PDF\$'"
viewer=$(xdotool search --onlyvisible --name '^(red|small|square|tall)' 2>/dev/null | tail -1)
[ -n "$viewer" ] && xdotool windowmove "$viewer" 0 0 windowsize "$viewer" 1500 980; sleep 1
k Right; k Left
wait_for "ui: print pdf quality geometry" 20
quality() { lastline "print pdf quality geometry" | sed 's/^.*geometry //; s/&//g' | tr '|' '\n' | grep "^$1=" | cut -d= -f2; }
check "the Quality choice is shown: Original and Smaller" bash -c "[ -n '$(quality Original)' ] && [ -n '$(quality Smaller)' ]"
shot create-pdf
save_with "photos original"
check "Original: the photos at 300 ppi" wait_for "ui: print save pdf ppi=300"
check "the PDF is saved" wait_for "ui: print saved pdf $DATA/out/photos original.pdf"
check "the notice says only that it is saved" bash -c "sleep 0.5; grep 'ui: print result' '$RUNLOG' | tail -1 | grep -q 'result Saved photos original.pdf.\$'"
click_at "$(quality Smaller)"
check "Smaller chosen" wait_for "ui: print pdf quality smaller"
save_with "photos smaller"
check "Smaller: the photos at 150 ppi" wait_for "ui: print save pdf ppi=150"
check "the smaller PDF is saved" wait_for "ui: print saved pdf $DATA/out/photos smaller.pdf"
big=$(stat -c %s "$DATA/out/photos original.pdf" 2>/dev/null || echo 0)
small=$(stat -c %s "$DATA/out/photos smaller.pdf" 2>/dev/null || echo 0)
echo "      Create PDF: original $big bytes, smaller $small bytes" | tee -a "$LOG"
check "Smaller makes a smaller file" test "$small" -gt 0 -a "$small" -lt "$big"
check "the same pages either way" bash -c "[ \"\$(pdfinfo '$DATA/out/photos original.pdf' | grep Pages)\" = \"\$(pdfinfo '$DATA/out/photos smaller.pdf' | grep Pages)\" ]"
check "Create PDF offers Margins: None and Small" bash -c "[ -n '$(quality 'Margins None')' ] && [ -n '$(quality 'Margins Small')' ]"
click_at "$(quality 'Margins Small')"
check "Small margins chosen" wait_for "ui: print pdf margins small"
save_with "photos margins"
check "the PDF with margins is saved" wait_for "ui: print saved pdf $DATA/out/photos margins.pdf"
check "its pages have a white edge on all four sides" bash -c "python3 - '$DATA/out/photos margins.pdf' <<'PY'
import subprocess, sys
out = subprocess.run(['pdftoppm', '-r', '30', '-f', '1', '-l', '1', '-gray', sys.argv[1]], capture_output=True).stdout
# PGM: header then pixels; the first row must be white with margins.
parts = out.split(b'\\n', 3)
w, h = map(int, parts[1].split()); data = parts[3]
edges = data[:w] + data[-w:] + bytes(data[r * w] for r in range(h)) + bytes(data[r * w + w - 1] for r in range(h))
sys.exit(0 if min(edges) > 240 else 1)
PY"
click_at "$(quality 'Margins None')"
check "None chosen again" wait_for "ui: print pdf margins none"
# Xvfb has no window manager to give the focus back after the Save popup.
xdotool windowfocus "$viewer"; sleep 0.5
k Escape
check "Create PDF leaves Print's own target as it was" bash -c "sleep 0.5; grep -A20 '^\[Panero Print\]' '$DEVHOME/config/panerorc' | grep -qx 'Target=images'"
check "the quality is remembered" bash -c "grep -A20 '^\[Panero Print\]' '$DEVHOME/config/panerorc' | grep -qx 'PDF Quality=1'"
before=$(count "print mode on kind=print")
k ctrl+p
check "Print… afterwards starts with its own target again" \
  bash -c "for _ in \$(seq 1 40); do [ \$(grep -c 'ui: print mode on kind=print' '$RUNLOG') -gt $before ] && grep 'ui: print target' '$RUNLOG' | tail -1 | grep -q 'target images\$' && exit 0; sleep 0.25; done; exit 1"
check "and its title is Print" bash -c "grep 'ui: print title' '$RUNLOG' | tail -1 | grep -q 'title Print\$'"
k Escape

stop
echo "print: $PASS passed, $FAIL failed" | tee -a "$LOG"
[ "$FAIL" -eq 0 ]
