#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Panero PDF (Phase 26, TOOLS-SPEC §2.1) in a private Xvfb session with a
# temporary HOME. The tool alone (`panero --tool pdf`): the first page within
# the budget (300 ms), the outline, Ctrl+G, links (inside the file, and a web
# link that asks first), a double-click and Ctrl+C, search (hits from the page
# being read, Enter and Shift+Enter), the view turned, the presentation, the
# remembered page, a protected file (wrong password, then the right one), a
# damaged file, and 300 pages. Pages mode: turn, take out, move (keys and
# dragging), the mode's Undo and Redo, Save (qpdf, the original to the
# Trash), Panero's Undo bringing it back, the question when leaving, Insert…
# through Panero's file chooser (PDFs and a photo as a page; also Open… on
# the start page, Clear the List),
# Extract… and Split… through the kit's Save popup (and its replace question),
# Panero's Undo moving the new files to the Trash. Print mode (the PDF itself to the printer): the
# pages, a range, copies, both sides, actual size, the lp call, lp's error,
# a protected file printed from an opened copy. From the file manager: F3, the
# file menu's PDF section (Open in PDF, Print…, Combine into One PDF… for two
# marked PDFs, and a protected one refused) and Quick View's footer. The
# test PDFs come from make-test-pdfs.py; the protected copy needs qpdf (the
# system's, or build/sdk-qpdf). Nothing is printed: lp is a stub that writes
# down its arguments, and the printers are test printers.
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DATA="$(mktemp -d /tmp/panero-pdf-test.XXXXXX)"
export PANERO_DEV_HOME="$DATA/home"
DEVHOME="$PANERO_DEV_HOME"
SHOTS="$ROOT/build/pdf-shots"
rm -rf "$SHOTS"; mkdir -p "$SHOTS"
PASS=0; FAIL=0
check() { # name, command...
  local name="$1"; shift
  if "$@"; then echo "PASS  $name"; PASS=$((PASS+1))
  else echo "FAIL  $name"; FAIL=$((FAIL+1)); import -window root "$SHOTS/fail-${name//[^A-Za-z0-9]/_}.png" 2>/dev/null; fi
}
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }

"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
kwriteconfig5 --file "$DEVHOME/config/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false
F="$DATA/files"; R="$DATA/R"
mkdir -p "$F" "$R"
python3 -I "$ROOT/dev/scripts/make-test-pdfs.py" "$F"
QPDF=$(command -v qpdf || echo "$ROOT/build/sdk-qpdf/usr/bin/qpdf")
"$QPDF" --encrypt secret secret 256 -- "$F/text.pdf" "$F/protected.pdf" || echo "note: no qpdf, the protected file is skipped"

# No real browser or other program is ever started: the openers a link could reach
# are stubs that write down what they were asked to open.
STUBS="$DATA/stubs"; OPENED="$DATA/opened.txt"; mkdir -p "$STUBS"; : > "$OPENED"
for opener in xdg-open gio kde-open kde-open5 kfmclient gnome-open gvfs-open x-www-browser sensible-browser www-browser firefox; do
  printf '#!/bin/sh\necho "$*" >> "%s"\n' "$OPENED" > "$STUBS/$opener"; chmod +x "$STUBS/$opener"
done
# Nor is anything printed: lp and lpr are stubs too (lp-fail makes lp refuse).
LPCALLS="$DATA/lp-calls.txt"; : > "$LPCALLS"
cat > "$STUBS/lp" <<STUB
#!/bin/sh
printf '%s\n' "\$*" >> "$LPCALLS"
for last; do :; done
cp "\$last" "$DATA/lp-last.pdf" 2>/dev/null
if [ -e "$DATA/lp-fail" ]; then echo "lp: Error - The printer or class does not exist." >&2; exit 1; fi
echo "request id is Office_Laser-42 (1 file(s))"
STUB
printf '#!/bin/sh\nexit 1\n' > "$STUBS/lpr"; chmod +x "$STUBS/lp" "$STUBS/lpr"
[ -x "$ROOT/build/sdk-qpdf/usr/bin/qpdf" ] && ! command -v qpdf >/dev/null && ln -s "$ROOT/build/sdk-qpdf/usr/bin/qpdf" "$STUBS/qpdf"
export PANERO_PRINT_TEST_PRINTERS="Office_Laser|duplex|A4,Letter,A3,Legal,A6;Photo||A4,A5"
mkdir -p "$DATA/tmp"; export TMPDIR="$DATA/tmp"
export PATH="$STUBS:$PATH" BROWSER="$STUBS/xdg-open" DEFAULT_BROWSER="$STUBS/xdg-open"
unset XDG_CURRENT_DESKTOP DESKTOP_SESSION KDE_FULL_SESSION GNOME_DESKTOP_SESSION_ID

STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
RUNTIME="$DATA/run"; mkdir -p "$RUNTIME"; chmod 700 "$RUNTIME"
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$RUNTIME" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 \
       PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
unset WAYLAND_DISPLAY SESSION_MANAGER
Xvfb -displayfd 3 -screen 0 1400x960x24 -nolisten tcp 3>"$RUNTIME/display" >/dev/null 2>&1 & XPID=$!
for _ in $(seq 1 20); do [ -s "$RUNTIME/display" ] && break; sleep 0.2; done
[ -s "$RUNTIME/display" ] || { echo "FAIL  Xvfb could not start" >&2; kill "$XPID"; rm -rf "$DATA"; exit 1; }
export DISPLAY=":$(cat "$RUNTIME/display")"
RUNLOG="$DATA/run.log"; : > "$RUNLOG"
BUS="$RUNTIME/bus"
dbus-daemon --session --address="unix:path=$BUS" --nofork --nopidfile --syslog-only & BUSPID=$!
for _ in $(seq 1 20); do [ -S "$BUS" ] && break; sleep 0.1; done
export DBUS_SESSION_BUS_ADDRESS="unix:path=$BUS"
APID=
k() { xdotool key --clearmodifiers "$@"; sleep 0.4; }
lastline() { grep "ui: $1" "$RUNLOG" | tail -1; }
count() { grep -c "ui: $1" "$RUNLOG"; }
wait_more() { # pattern before-count [tries]
  for _ in $(seq 1 "${3:-40}"); do [ "$(grep -c "$1" "$RUNLOG")" -gt "$2" ] && return 0; sleep 0.25; done; return 1
}
window() { # name pattern
  for _ in $(seq 1 40); do
    local w; w=$(xdotool search --onlyvisible --name "$1" 2>/dev/null | tail -1)
    [ -n "$w" ] && { echo "$w"; return 0; }
    sleep 0.25
  done; return 1
}
geo() { lastline "pdf geometry" | grep -o " $1=[^ ]*" | cut -d= -f2; }
click_page() { # fx fy: a point on the current page, as fractions of its size
  local x y; x=$(awk -v a="$(geo x)" -v w="$(geo w)" -v f="$1" 'BEGIN { printf "%d", a + w * f }')
  y=$(awk -v a="$(geo y)" -v h="$(geo h)" -v f="$2" 'BEGIN { printf "%d", a + h * f }')
  xdotool mousemove "$x" "$y" "${@:3}"; sleep 0.4
}
tool() { # file: starts the tool alone
  "$STAGE/usr/bin/panero" --tool pdf "$@" >>"$RUNLOG" 2>&1 & APID=$!
}
ended() { for _ in $(seq 1 40); do kill -0 "$APID" 2>/dev/null || { wait "$APID" 2>/dev/null; APID=; return 0; }; sleep 0.25; done; return 1; }
stop() {
  [ -n "$APID" ] || return 0
  kill "$APID" 2>/dev/null; sleep 1; kill -9 "$APID" 2>/dev/null; wait "$APID" 2>/dev/null
  APID=
}
test_on_exit 'stop; cp "$RUNLOG" "$ROOT/build/pdf-test.log" 2>/dev/null; kill "$BUSPID" "$XPID" 2>/dev/null; test_remove "$DATA"'

# --- the tool alone: open, budget, outline --------------------------------------
before=$(count "pdf first page shown")
tool "$F/text.pdf"
win=$(window '^text\.pdf')
check "panero --tool pdf opens text.pdf in Panero PDF" test -n "$win"
check "the first page is shown" wait_more "ui: pdf first page shown" "$before"
ms=$(lastline "pdf first page shown" | grep -o 'in [0-9]*' | cut -d' ' -f2)
check "the first page within 300 ms (${ms:-?} ms)" test "${ms:-9999}" -le 300
check "20 pages and an outline of 4 chapters" bash -c "grep -q 'ui: pdf opened text.pdf status=0 pages=20 outline=4' '$RUNLOG'"
check "the window is a Panero PDF window (its own WM_CLASS)" bash -c "xprop -id '$win' WM_CLASS | grep -q 'io.github.norbcraft.panero.pdf'"
xdotool windowfocus "$win"; sleep 0.5
shot "01-open"

# --- Ctrl+G and the page number ---------------------------------------------------
before=$(count "pdf page 12")
k ctrl+g; xdotool type --delay 40 12; k Return
check "Ctrl+G, 12, Enter goes to page 12" wait_more "ui: pdf page 12" "$before"
shot "02-page-12"
k Home
check "Home goes to the first page" bash -c "for _ in \$(seq 1 20); do grep 'ui: pdf page' '$RUNLOG' | tail -1 | grep -qx '.*ui: pdf page 1' && exit 0; sleep 0.2; done; exit 1"
sleep 0.5

# --- links ------------------------------------------------------------------------
before=$(count "pdf link to page 5")
click_page 0.218 0.19 click 1
check "a link inside the file goes to page 5" wait_more "ui: pdf link to page 5" "$before"
k Home; sleep 0.6
before=$(count "pdf link https")
click_page 0.235 0.218 click 1
check "a web link asks first" bash -c "for _ in \$(seq 1 20); do xdotool search --onlyvisible --name '^Open this link in your browser' >/dev/null 2>&1 && exit 0; sleep 0.25; done; exit 1"
shot "03-link-question"
"$ROOT/dev/scripts/xfocus-top.sh" 'Open this link'; sleep 0.3
k Escape
check "Esc cancels: nothing is opened" bash -c "sleep 0.5; ! xdotool search --onlyvisible --name '^Open this link in your browser' >/dev/null 2>&1 && [ ! -s '$OPENED' ]"
xdotool windowfocus "$win"; sleep 0.3
click_page 0.235 0.218 click 1
for _ in $(seq 1 20); do xdotool search --onlyvisible --name '^Open this link in your browser' >/dev/null 2>&1 && break; sleep 0.25; done
"$ROOT/dev/scripts/xfocus-top.sh" 'Open this link'; sleep 0.3
k Return
check "Open Link hands the address to the system's opener" bash -c "for _ in \$(seq 1 20); do grep -q 'https://example.org/' '$OPENED' && exit 0; sleep 0.25; done; exit 1"
xdotool windowfocus "$win"; sleep 0.3

# --- a double-click selects a word, Ctrl+C copies ------------------------------
before=$(count "pdf copied")
click_page 0.195 0.157 click --repeat 2 --delay 80 1
k ctrl+c
check "a double-click on “quick” and Ctrl+C copy the word" bash -c "for _ in \$(seq 1 20); do grep 'ui: pdf copied' '$RUNLOG' | tail -1 | grep -q 'copied 5 characters: quick' && exit 0; sleep 0.2; done; exit 1"
shot "04-word-selected"
# drag over the first line
before=$(count "pdf copied")
click_page 0.12 0.157
xdotool mousedown 1; sleep 0.2
click_page 0.5 0.157; sleep 0.2
click_page 0.75 0.157
xdotool mouseup 1; sleep 0.3
k ctrl+c
check "dragging over the first line copies it" bash -c "grep 'ui: pdf copied' '$RUNLOG' | tail -1 | grep -q 'The quick brown fox jumps over the lazy dog'"
k Escape

# --- Select Text and Hand (owner, 0.8.0~dev.1: "a pan or arrow, or select text") -------
moved_y() { lastline "pdf moved the pages" | grep -o ',[0-9]*$' | tr -d ,; }
before=$(count "pdf pointer hand")
k h
check "H takes the Hand" wait_more "ui: pdf pointer hand" "$before"
before=$(count "pdf link to page 5")
click_page 0.218 0.19 click 1
check "a click with the Hand still follows a link" wait_more "ui: pdf link to page 5" "$before"
k Home; sleep 0.6
before=$(count "pdf moved the pages")
click_page 0.5 0.6; xdotool mousedown 1; sleep 0.2
click_page 0.5 0.4; sleep 0.2; click_page 0.5 0.2; sleep 0.2
xdotool mouseup 1; sleep 0.4
check "dragging with the Hand moves the pages" bash -c "[ \$(grep -c 'ui: pdf moved the pages' '$RUNLOG') -gt $before ] && [ '$(moved_y)' -gt 100 ]"
shot "04b-hand"
before=$(count "pdf pointer select")
k v
check "V takes Select Text again" wait_more "ui: pdf pointer select" "$before"
before=$(count "pdf moved the pages")
click_page 0.5 0.3; xdotool mousedown 2; sleep 0.2
click_page 0.5 0.5; sleep 0.2; click_page 0.5 0.7; sleep 0.2
xdotool mouseup 2; sleep 0.4
check "the middle button moves the pages with Select Text too" wait_more "ui: pdf moved the pages" "$before"
k Home; sleep 0.6
before=$(count "pdf selected the text of page")
k ctrl+a
check "Ctrl+A selects the text of the page shown" wait_more "ui: pdf selected the text of page 1" "$before"
before=$(count "pdf context menu")
click_page 0.5 0.5 click 3
check "a right-click offers Copy for the selection" bash -c "for _ in \$(seq 1 20); do grep 'ui: pdf context menu' '$RUNLOG' | tail -1 | grep -q 'copy=1' && exit 0; sleep 0.2; done; exit 1"
shot "04c-context-menu"
k Escape; k Escape

# --- search -----------------------------------------------------------------------
before=$(count "pdf search")
k ctrl+f; xdotool type --delay 30 lighthouse
check "search finds 4 hits on 3 pages" bash -c "for _ in \$(seq 1 40); do grep -q 'ui: pdf search \"lighthouse\" 4 hits on 3 pages' '$RUNLOG' && exit 0; sleep 0.25; done; exit 1"
sleep 0.5; shot "05-search"
k Return
check "Enter: the next hit on page 7" bash -c "grep 'ui: pdf hit' '$RUNLOG' | tail -1 | grep -q 'page 7 index 1'"
k Return; k Return
check "Enter twice more: page 15" bash -c "grep 'ui: pdf hit' '$RUNLOG' | tail -1 | grep -q 'page 15 index 1'"
k shift+Return
check "Shift+Enter goes back to page 7" bash -c "grep 'ui: pdf hit' '$RUNLOG' | tail -1 | grep -q 'page 7 index 2'"
k Escape

# --- the view turned, presentation ------------------------------------------------
xdotool windowfocus "$win"; sleep 0.2
before=$(count "turn=1")
k ctrl+r
check "Ctrl+R turns the view (the file stays as it is)" wait_more "turn=1" "$before"
sum_before=$(sha256sum < "$F/text.pdf")
shot "06-turned"
k ctrl+l
k ctrl+g; xdotool type --delay 40 12; k Return; sleep 0.5
before=$(count "pdf presentation page")
k F5
check "F5 starts the presentation on page 12" bash -c "for _ in \$(seq 1 20); do grep 'ui: pdf presentation page' '$RUNLOG' | tail -1 | grep -q 'page 12' && exit 0; sleep 0.25; done; exit 1"
pres=$(window '^Presentation')
[ -n "$pres" ] && xdotool windowfocus "$pres"
sleep 0.8; shot "07-presentation"
k Right
check "→ shows page 13" bash -c "grep 'ui: pdf presentation page' '$RUNLOG' | tail -1 | grep -q 'page 13'"
before=$(count "pdf page 13")
k Escape
check "Esc ends it on page 13" wait_more "ui: pdf page 13" "$before"
check "the file is unchanged" test "$sum_before" = "$(sha256sum < "$F/text.pdf")"

# --- closing remembers the page ---------------------------------------------------
xdotool windowfocus "$win"; sleep 0.3
k Escape
check "Esc closes the window and the tool's process ends" ended
before=$(count "pdf opened text.pdf")
tool "$F/text.pdf"
win=$(window '^text\.pdf')
wait_more "ui: pdf opened text.pdf" "$before"
check "opened again, it starts on page 13" bash -c "for _ in \$(seq 1 20); do grep 'ui: pdf page' '$RUNLOG' | tail -1 | grep -qx '.*ui: pdf page 13' && exit 0; sleep 0.2; done; exit 1"
[ -n "$win" ] && { xdotool windowfocus "$win"; sleep 0.3; k Escape; }
ended

# --- Print mode --------------------------------------------------------------------
pstate() { lastline "pdf print state"; }
pgeo() { lastline "pdf print geometry" | grep -o " $1=[^ ]*" | cut -d= -f2; }
seg() { # control option options: clicks an option of a segmented control
  local c x y w; c=$(pgeo "$1"); x=${c%%,*}; c=${c#*,}; y=${c%%,*}; w=${c#*,}
  xdotool mousemove "$(awk -v x="$x" -v w="$w" -v i="$2" -v n="$3" 'BEGIN { printf "%d", x - w/2 + w*(i+0.5)/n }')" "$y" click 1; sleep 0.5
}
tool "$F/text.pdf"
win=$(window '^text\.pdf'); [ -n "$win" ] && xdotool windowfocus "$win"; sleep 0.8
before=$(count "pdf print on")
k ctrl+p
check "Ctrl+P opens Print mode with all 20 pages" wait_more "ui: pdf print on pages=20 current=13 protected=0" "$before"
check "the printers are read on a worker (2 test printers)" bash -c "for _ in \$(seq 1 20); do grep -q 'ui: pdf print printers 2' '$RUNLOG' && exit 0; sleep 0.25; done; exit 1"
wait_more "ui: pdf print geometry" 0
check "all pages: 20 sheets on Office_Laser, A4, fit to the paper" bash -c "grep 'ui: pdf print state' '$RUNLOG' | tail -1 | grep -q 'pages=20 list=1-20 sheets=20 printer=Office_Laser paper=A4 sides=0 fit=1 ok=1'"
shot "13-print"
before=$(count "pdf print geometry")
seg pages 2 3
wait_more "ui: pdf print geometry" "$before"
xdotool type --delay 40 "3-5, 9"; sleep 0.5
check "a range 3-5, 9: 4 pages" bash -c "grep 'ui: pdf print state' '$RUNLOG' | tail -1 | grep -q 'pages=4 list=3-5,9 sheets=4 .* ok=1'"
sleep 0.6; shot "14-print-range"
k ctrl+a; xdotool type --delay 40 "25"; sleep 0.5
check "page 25 of 20: Print is off and the panel says why" bash -c "grep 'ui: pdf print state' '$RUNLOG' | tail -1 | grep -q 'pages=0 .* ok=0'"
shot "15-print-range-error"
k ctrl+a; xdotool type --delay 40 "18-"; sleep 0.5
xdotool mousemove $(pgeo copies | tr , ' ') click 1; sleep 0.3
k ctrl+a; xdotool type --delay 40 2; sleep 0.4
check "18- with 2 copies: 3 pages on 6 sheets" bash -c "grep 'ui: pdf print state' '$RUNLOG' | tail -1 | grep -q 'pages=3 list=18-20 sheets=6 '"
before=$(count "pdf print geometry")
seg sides 1 2
wait_more "ui: pdf print geometry" "$before"
check "both sides: 4 sheets" bash -c "grep 'ui: pdf print state' '$RUNLOG' | tail -1 | grep -q 'sheets=4 printer=Office_Laser paper=A4 sides=1'"
seg size 1 2
check "actual size" bash -c "grep 'ui: pdf print state' '$RUNLOG' | tail -1 | grep -q 'fit=0 ok=1'"
before=$(count "pdf print sent")
k ctrl+p
check "Ctrl+P sends the PDF itself with lp" wait_more "ui: pdf print sent id=Office_Laser-42" "$before"
check "lp gets the printer, the pages, copies, sides, paper and size" bash -c "tail -1 '$LPCALLS' | grep -qx -- '-d Office_Laser -t text.pdf -n 2 -o collate=true -P 18-20 -o sides=two-sided-long-edge -o media=A4 -o print-scaling=none -- $F/text.pdf'"
sleep 0.4; shot "16-print-sent"
touch "$DATA/lp-fail"
before=$(count "pdf print error")
k ctrl+p
check "lp's refusal is shown in the panel" bash -c "for _ in \$(seq 1 20); do grep 'ui: pdf print error' '$RUNLOG' | tail -1 | grep -q 'The printer or class does not exist' && exit 0; sleep 0.25; done; exit 1"
sleep 0.4; shot "17-print-error"
rm -f "$DATA/lp-fail"
before=$(count "pdf print off")
xdotool windowfocus "$win"; sleep 0.2
k Escape
check "Esc leaves Print mode (the window stays)" wait_more "ui: pdf print off" "$before"
check "the file is unchanged by printing" test "$sum_before" = "$(sha256sum < "$F/text.pdf")"
k Escape
ended
before=$(count "pdf print on")
"$STAGE/usr/bin/panero" --tool pdf --position print "$F/text.pdf" >>"$RUNLOG" 2>&1 & APID=$!
check "--position print (the file manager's Print…) opens in Print mode" wait_more "ui: pdf print on pages=20" "$before"
check "the window remembers the printer settings (both sides, actual size), not the copies" bash -c "for _ in \$(seq 1 20); do grep 'ui: pdf print state' '$RUNLOG' | tail -1 | grep -q 'pages=20 list=1-20 sheets=10 printer=Office_Laser paper=A4 sides=1 fit=0' && exit 0; sleep 0.25; done; exit 1"
win=$(window '^text\.pdf'); [ -n "$win" ] && { xdotool windowfocus "$win"; sleep 0.3; k Escape; k Escape; }
ended

# --- Pages mode -------------------------------------------------------------------------
cp "$F/text.pdf" "$F/pages.pdf"
pages_state() { lastline "pdf pages state" | sed 's/.*pdf pages state //'; }
cell() { # n: clicks the n-th page of the grid (from 0)
  local g fx fy cw ch cols; g=$(lastline "pdf pages geometry")
  fx=$(echo "$g" | grep -o 'first=[^ ]*' | cut -d= -f2 | cut -d, -f1); fy=$(echo "$g" | grep -o 'first=[^ ]*' | cut -d, -f2)
  cw=$(echo "$g" | grep -o 'cell=[^ ]*' | cut -d= -f2 | cut -d, -f1); ch=$(echo "$g" | grep -o 'cell=[^ ]*' | cut -d, -f2)
  cols=$(echo "$g" | grep -o 'columns=[0-9]*' | cut -d= -f2)
  xdotool mousemove $((fx + ($1 % cols) * cw)) $((fy + ($1 / cols) * ch)) "${@:2}"; sleep 0.4
}
tool "$F/pages.pdf"
win=$(window '^pages\.pdf'); [ -n "$win" ] && xdotool windowfocus "$win"
wait_more "ui: pdf header pages=" 0
before=$(count "pdf pages on")
xdotool mousemove $(grep 'ui: pdf header pages=' "$RUNLOG" | tail -1 | sed 's/.*pages=//' | tr , ' ') click 1; sleep 0.5
check "Pages opens the grid of 20 pages" wait_more "ui: pdf pages on pages=20" "$before"
wait_more "ui: pdf pages geometry" 0; sleep 0.8
shot "18-pages"
cell 0 click 1
k ctrl+r
check "Ctrl+R turns the selected page (not yet written)" bash -c "grep 'ui: pdf pages state' '$RUNLOG' | tail -1 | grep -q -- '--rotate=+90:1 out .*changed=1'"
cell 2 click 1
k Delete
check "Delete takes page 3 out" bash -c "grep 'ui: pdf pages state' '$RUNLOG' | tail -1 | grep -q -- '--pages . 1-2,4-20 --'"
k alt+End
check "Alt+End moves the selected page (4) to the end" bash -c "grep 'ui: pdf pages state' '$RUNLOG' | tail -1 | grep -q -- '--pages . 1-2,5-20,4 --'"
k ctrl+z
check "the mode's Ctrl+Z undoes the move" bash -c "grep 'ui: pdf pages state' '$RUNLOG' | tail -1 | grep -q -- '--pages . 1-2,4-20 --.*redo=1'"
k ctrl+shift+z
check "Ctrl+Shift+Z does it again" bash -c "grep 'ui: pdf pages state' '$RUNLOG' | tail -1 | grep -q -- '--pages . 1-2,5-20,4 --'"
# dragging the first page onto the right half of the third (Home: back to the top, where the grid was measured)
k Home
cell 0 mousedown 1
for f in 0.2 0.5 0.9 1.3 1.7 2.1 2.45; do
  g=$(lastline "pdf pages geometry"); fx=$(echo "$g" | grep -o 'first=[^ ]*' | cut -d= -f2 | cut -d, -f1); fy=$(echo "$g" | grep -o 'first=[^ ]*' | cut -d, -f2)
  cw=$(echo "$g" | grep -o 'cell=[^ ]*' | cut -d= -f2 | cut -d, -f1)
  xdotool mousemove "$(awk -v x="$fx" -v w="$cw" -v f="$f" 'BEGIN { printf "%d", x + w * f }')" "$fy"; sleep 0.15
done
sleep 0.3; shot "19-pages-drag"; xdotool mouseup 1; sleep 0.8
check "dragging the first page onto the right half of the third puts it after that one" bash -c "grep 'ui: pdf pages state' '$RUNLOG' | tail -1 | grep -q -- '--pages . 2,5,1,6-20,4 --'"
grep 'ui: pdf pages state' "$RUNLOG" | tail -1 | sed 's/^/      /'
shot "20-pages-changed"
before=$(count "pdf pages saved")
k ctrl+s
check "Ctrl+S saves: qpdf writes, Panero checks, the original goes to the Trash" bash -c "for _ in \$(seq 1 40); do [ \$(grep -c 'ui: pdf pages saved' '$RUNLOG') -gt $before ] && exit 0; sleep 0.25; done; exit 1"
npages() { "$(command -v qpdf)" --show-npages "$1" 2>/dev/null; }
check "the file has 19 pages now" test "$(npages "$F/pages.pdf")" = 19
check "the original (20 pages) is in the Trash" bash -c "f=\$(ls -t '$DEVHOME/data/Trash/files/' 2>/dev/null | grep '^pages' | head -1); [ -n \"\$f\" ] && [ \"\$('$(command -v qpdf)' --show-npages '$DEVHOME/data/Trash/files/'\"\$f\")\" = 20 ]"
check "the trash copy's place is known (for Undo)" bash -c "grep 'ui: pdf pages original in the trash' '$RUNLOG' | tail -1 | grep -q 'trash:/'"
check "no staged file is left next to it" bash -c "! ls -a '$F' | grep -q '^\.panero-pdf-'"
check "the window shows the saved file (19 pages)" bash -c "for _ in \$(seq 1 20); do grep -q 'ui: pdf opened pages.pdf status=0 pages=19' '$RUNLOG' && exit 0; sleep 0.25; done; exit 1"
sleep 0.5; shot "21-pages-saved"
xdotool windowfocus "$win"; sleep 0.3
before=$(count "pdf pages undo restored")
k ctrl+z
check "Panero's Undo (Ctrl+Z) brings the original back" bash -c "for _ in \$(seq 1 40); do [ \$(grep -c 'ui: pdf pages undo restored pages.pdf' '$RUNLOG') -gt $before ] && exit 0; sleep 0.25; done; exit 1"
check "the file has its 20 pages again" test "$(npages "$F/pages.pdf")" = 20
check "the window reads it again (20 pages)" bash -c "for _ in \$(seq 1 20); do grep 'ui: pdf opened pages.pdf' '$RUNLOG' | tail -1 | grep -q 'pages=20' && exit 0; sleep 0.25; done; exit 1"
# leaving with changes asks
xdotool mousemove $(grep 'ui: pdf header pages=' "$RUNLOG" | tail -1 | sed 's/.*pages=//' | tr , ' ') click 1; sleep 0.8
wait_more "ui: pdf pages geometry" 0; sleep 0.5
cell 1 click 1; k Delete
off_before=$(count "pdf pages off")
k Escape
check "Esc with changes asks first" bash -c "for _ in \$(seq 1 20); do xdotool search --onlyvisible --name '^Leave Pages without saving' >/dev/null 2>&1 && exit 0; sleep 0.25; done; exit 1"
shot "22-pages-leave"
"$ROOT/dev/scripts/xfocus-top.sh" 'Leave Pages'; sleep 0.3
k Escape
check "Esc on the question keeps the changes" bash -c "sleep 0.5; [ \$(grep -c 'ui: pdf pages off' '$RUNLOG') -eq $off_before ] && grep 'ui: pdf pages state' '$RUNLOG' | tail -1 | grep -q 'changed=1'"
xdotool windowfocus "$win"; sleep 0.3
k ctrl+z; sleep 0.3
before=$(count "pdf pages off")
k Escape
check "without changes Esc leaves at once" wait_more "ui: pdf pages off" "$before"
check "the file is as it was before Pages" test "$(npages "$F/pages.pdf")" = 20
k Escape
ended

# --- Panero's file chooser: Open… on the start page, Insert… in Pages ------------------
echo "not a PDF" > "$F/notes.txt"; mkdir -p "$F/sub"
tool
win=$(window '^Panero PDF$'); [ -n "$win" ] && xdotool windowfocus "$win"
check "started without a file, the tool shows its start page" test -n "$win"
wait_more "ui: pdf start open=" 0
start=$(lastline "pdf start open=")
before=$(count "chooser open")
xdotool mousemove $(echo "$start" | grep -o 'open=[^ ]*' | cut -d= -f2 | tr , ' ') click 1; sleep 0.6
check "Open… opens Panero's file chooser in the window (not the system's dialog)" bash -c "for _ in \$(seq 1 20); do [ \$(grep -c 'ui: chooser open title=Open a PDF' '$RUNLOG') -gt $before ] && exit 0; sleep 0.25; done; exit 1"
before=$(count "chooser listed")
k ctrl+l; xdotool type --delay 20 "$F"; k Return
check "a typed folder (Ctrl+L, Enter) is shown" wait_more "ui: chooser folder $F\$" 0
check "the list shows the folders and the PDFs only (no notes.txt)" bash -c "for _ in \$(seq 1 20); do l=\$(grep 'ui: chooser listed' '$RUNLOG' | tail -1); echo \"\$l\" | grep -q 'sub' && echo \"\$l\" | grep -q 'text.pdf' && ! echo \"\$l\" | grep -q 'notes.txt' && exit 0; sleep 0.25; done; exit 1"
grep 'ui: chooser listed' "$RUNLOG" | tail -1 | sed 's/^/      /'
sleep 0.3; shot "23-chooser"
k Escape
check "Esc in the chooser chooses nothing and keeps the window" bash -c "sleep 0.5; grep -q 'ui: chooser canceled' '$RUNLOG' && kill -0 $APID"
before=$(count "pdf opened text.pdf")
k ctrl+o; sleep 0.5
k ctrl+l; xdotool type --delay 20 "$F/text.pdf"; k Return
check "Ctrl+O, a typed file path and Enter open the file" wait_more "ui: pdf opened text.pdf" "$before"
k Escape
ended || stop
cp "$F/text.pdf" "$F/insert.pdf"
tool "$F/insert.pdf"
win=$(window '^insert\.pdf'); [ -n "$win" ] && xdotool windowfocus "$win"
before=$(count "pdf header pages=")
wait_more "ui: pdf header pages=" 0; sleep 0.3
xdotool mousemove $(grep 'ui: pdf header pages=' "$RUNLOG" | tail -1 | sed 's/.*pages=//' | tr , ' ') click 1; sleep 0.5
wait_more "ui: pdf pages geometry" 0; sleep 0.8
k Home; cell 0 click 1
before=$(count "chooser open title=Insert Pages From")
k ctrl+i
check "Insert… (Ctrl+I) opens the chooser in the PDF's folder" bash -c "for _ in \$(seq 1 20); do [ \$(grep -c 'ui: chooser open title=Insert Pages From folder=$F\$' '$RUNLOG') -gt $before ] && exit 0; sleep 0.25; done; exit 1"
check "the chooser's keys are its own: Delete does not take a page out" bash -c "k() { xdotool key --clearmodifiers \"\$@\"; sleep 0.4; }; k Delete; ! grep 'ui: pdf pages state' '$RUNLOG' | tail -1 | grep -q 'changed=1'"
before=$(count "pdf pages inserted")
k ctrl+l; xdotool type --delay 20 "text.pdf"; k Return
check "the chosen PDF's 20 pages go after the selected page" bash -c "for _ in \$(seq 1 20); do grep 'ui: pdf pages state' '$RUNLOG' | tail -1 | grep -q -- '--pages . 1 $F/text.pdf 1-20 . 2-20 --.*selected=20 changed=1' && exit 0; sleep 0.25; done; exit 1"
check "the Pages bar is back after the chooser" bash -c "grep 'ui: chooser restored' '$RUNLOG' | tail -1 | grep -q 'pdfPagesBar'"
sleep 0.5; shot "24-pages-inserted"
k ctrl+z
check "the mode's Undo takes the inserted pages out again" bash -c "grep 'ui: pdf pages state' '$RUNLOG' | tail -1 | grep -q 'changed=0'"
# Insert… takes photos too: a page the size of the one before it, turned like the photo
mkdir -p "$DATA/photos"; convert -size 600x400 xc:'#dc2626' "$DATA/photos/photo.jpg"
k Home; cell 0 click 1
before=$(count "chooser open title=Insert Pages From")
k ctrl+i
for _ in $(seq 1 20); do [ "$(count "chooser open title=Insert Pages From")" -gt "$before" ] && break; sleep 0.25; done
k ctrl+l; xdotool type --delay 20 "$DATA/photos/photo.jpg"; k Return
check "a photo goes in as one A4 page, landscape like the photo" wait_more "ui: pdf pages photo page photo.jpg 842x595" 0
check "it goes after the selected page, as a page of its own" bash -c "for _ in \$(seq 1 20); do grep 'ui: pdf pages state' '$RUNLOG' | tail -1 | grep -Eq -- '--pages \. 1 [^ ]*/panero-pdf-photos-[^/ ]*/photo-[^ ]*\.pdf 1 \. 2-20 --.*changed=1' && exit 0; sleep 0.25; done; exit 1"
sleep 0.5; shot "24b-photo-inserted"
k ctrl+z
check "Undo takes the photo's page out again" bash -c "sleep 0.3; grep 'ui: pdf pages state' '$RUNLOG' | tail -1 | grep -q 'changed=0'"
# Extract…: pages 3-5 into a new PDF through the kit's Save popup; the file stays as it is
popup_focus() { "$ROOT/dev/scripts/xfocus-top.sh" "${1:-}"; sleep 0.3; }
k Home; cell 2 click 1; xdotool keydown shift; cell 4 click 1; xdotool keyup shift; sleep 0.3
check "pages 3-5 are selected" bash -c "lastline() { grep \"ui: \$1\" '$RUNLOG' | tail -1; }; lastline 'pdf pages selected' | grep -q 'selected 3-5\$'"
before=$(count "save popup open title=Extract 3 Pages")
k ctrl+e
check "Extract… (Ctrl+E) asks with the Save popup: the name and the PDF's folder" bash -c "for _ in \$(seq 1 20); do [ \$(grep -c 'ui: save popup open title=Extract 3 Pages name=insert pages 3-5 folder=$F\$' '$RUNLOG') -gt $before ] && exit 0; sleep 0.25; done; exit 1"
sleep 0.4; shot "25-extract-save"
popup_focus 'Extract 3 Pages'
before=$(count "pdf pages created $F/insert pages 3-5.pdf")
k Return
check "Enter extracts: qpdf writes, Panero checks, the new file is in place" wait_more "ui: pdf pages created $F/insert pages 3-5.pdf" "$before"
check "the new PDF has the 3 pages" test "$(npages "$F/insert pages 3-5.pdf")" = 3
check "this PDF is as it was (20 pages)" test "$(npages "$F/insert.pdf")" = 20
check "no staged file is left in the folder" bash -c "! ls -a '$F' | grep -q '^\.panero-pdf-'"
sleep 0.5; shot "26-extracted"
# the same again: the name is taken, Panero asks; Esc keeps the old file
xdotool windowfocus "$win"; sleep 0.3
before=$(count "save popup replace asked")
k ctrl+e; sleep 0.6; popup_focus 'Extract 3 Pages'; k Return
check "a file of the same name: Panero asks before replacing" wait_more "ui: save popup replace asked insert pages 3-5.pdf" "$before"
sleep 0.3; shot "27-extract-replace"
before=$(count "save popup open title=Extract 3 Pages")
popup_focus; k Escape
check "Esc on the question goes back to the Save popup" wait_more "ui: save popup open title=Extract 3 Pages" "$before"
popup_focus 'Extract 3 Pages'; k Escape
check "Esc there writes nothing" bash -c "sleep 0.4; grep 'ui: save popup' '$RUNLOG' | tail -1 | grep -q 'canceled' && [ \$(ls '$F' | grep -c '^insert pages 3-5') -eq 1 ]"
# again, and Replace: the old file goes to the Trash, the new one takes its place
xdotool windowfocus "$win"; sleep 0.3
before=$(count "save popup replace asked")
k ctrl+e; sleep 0.6; popup_focus 'Extract 3 Pages'; k Return
wait_more "ui: save popup replace asked" "$before"
before=$(count "pdf new files replacing $F/insert pages 3-5.pdf")
popup_focus; k Tab; k space
check "Replace: the old file goes to the Trash first" wait_more "ui: pdf new files replacing $F/insert pages 3-5.pdf" "$before"
check "the new file is in its place (3 pages)" bash -c "sleep 0.5; [ \"\$('$(command -v qpdf || echo "$ROOT/build/sdk-qpdf/usr/bin/qpdf")' --show-npages '$F/insert pages 3-5.pdf')\" = 3 ] && ls '$DEVHOME/data/Trash/files/' | grep -q '^insert pages 3-5'"
# Split…: before the selected pages 6 and 11
xdotool windowfocus "$win"; sleep 0.3
k Home; cell 5 click 1; xdotool keydown ctrl; cell 10 click 1; xdotool keyup ctrl; sleep 0.3
bar=$(lastline "pdf pages bar")
before=$(count "pdf pages split parts")
xdotool mousemove $(echo "$bar" | grep -o 'split=[^ ]*' | cut -d= -f2 | tr , ' ') click 1; sleep 0.6
check "Split… shows the parts: before each selected page" bash -c "for _ in \$(seq 1 20); do grep 'ui: pdf pages split parts' '$RUNLOG' | tail -1 | grep -q 'parts 3 1-5;6-10;11-20' && exit 0; sleep 0.25; done; exit 1"
sleep 0.3; shot "28-split"
sg() { lastline "pdf pages split geometry" | grep -o " $1=[^ ]*" | cut -d= -f2 | tr , ' '; }
wait_more "ui: pdf pages split geometry" 0
before=$(count "pdf pages split geometry")
xdotool mousemove $(sg every) click 1
wait_more "ui: pdf pages split geometry" "$before"
xdotool mousemove $(sg number) click 1; sleep 0.2
k ctrl+a; xdotool type --delay 30 "6"; sleep 0.5
check "or every few pages (6: 4 parts)" bash -c "grep 'ui: pdf pages split parts' '$RUNLOG' | tail -1 | grep -q 'parts 4 1-6;7-12;13-18;19-20'"
before=$(count "pdf pages split geometry")
xdotool mousemove $(sg selected) click 1
wait_more "ui: pdf pages split geometry" "$before"
before=$(count "save popup open title=Split into 3 PDFs")
xdotool mousemove $(sg next) click 1; sleep 0.4
check "Split… goes on to the Save popup for 3 PDFs" wait_more "ui: save popup open title=Split into 3 PDFs name=insert" "$before"
popup_focus 'Split into 3 PDFs'
before=$(count "pdf pages created $F/insert 1.pdf")
k Return
check "the 3 PDFs are written with numbers after the name" wait_more "ui: pdf pages created $F/insert 1.pdf|$F/insert 2.pdf|$F/insert 3.pdf" "$before"
check "they have 5, 5 and 10 pages" test "$(npages "$F/insert 1.pdf") $(npages "$F/insert 2.pdf") $(npages "$F/insert 3.pdf")" = "5 5 10"
sleep 0.5; shot "29-split-done"
# leaving Pages, Panero's Undo moves the new files to the Trash
xdotool windowfocus "$win"; sleep 0.3
before=$(count "pdf pages off")
k Escape
wait_more "ui: pdf pages off" "$before"
before=$(count "new files undone")
k ctrl+z
check "Panero's Undo (Ctrl+Z) moves the 3 new PDFs to the Trash" bash -c "for _ in \$(seq 1 40); do [ \$(grep -c 'ui: new files undone 3' '$RUNLOG') -gt $before ] && [ ! -e '$F/insert 1.pdf' ] && exit 0; sleep 0.25; done; exit 1"
check "they are in the Trash" bash -c "ls '$DEVHOME/data/Trash/files/' | grep -q '^insert 1'"
k Escape
ended || stop
# the folder used last, and the start page's Clear the List
before=$(count 'pdf start open=')
tool
win=$(window '^Panero PDF$'); [ -n "$win" ] && xdotool windowfocus "$win"
wait_more "ui: pdf start open=" "$before"
# the photo inserted last came from $DATA/photos
before=$(count "chooser open title=Open a PDF folder=$DATA/photos\$")
k ctrl+o
check "the chooser starts in the folder used last" bash -c "for _ in \$(seq 1 20); do [ \$(grep -c 'ui: chooser open title=Open a PDF folder=$DATA/photos\$' '$RUNLOG') -gt $before ] && exit 0; sleep 0.25; done; exit 1"
k Escape
xdotool mousemove $(lastline "pdf start open=" | grep -o 'clear=[^ ]*' | cut -d= -f2 | tr , ' ') click 1; sleep 0.5
check "Clear the List forgets the recent files and the folders used last" bash -c "grep -q 'ui: pdf recent cleared' '$RUNLOG' && ! grep -q '^Recent Files=' '$DEVHOME/config/panerorc' 2>/dev/null && ! grep -q '^Chooser Folders=' '$DEVHOME/config/panerorc' 2>/dev/null"
k Escape
ended || stop

# --- protected and damaged files --------------------------------------------------
if [ -f "$F/protected.pdf" ]; then
  tool "$F/protected.pdf"
  ask=$(window '.*protected\.pdf.* is protected')
  check "a protected file asks for its password" test -n "$ask"
  shot "08-password"
  "$ROOT/dev/scripts/xfocus-top.sh" 'is protected'; sleep 0.3
  xdotool type --delay 30 nope; k Return
  wrong=$(window '^Wrong password for')
  check "a wrong password asks again" test -n "$wrong"
  "$ROOT/dev/scripts/xfocus-top.sh" 'Wrong password'; sleep 0.3
  xdotool type --delay 30 secret; k Return
  check "the right password opens it" bash -c "for _ in \$(seq 1 20); do grep -q 'ui: pdf opened protected.pdf status=0' '$RUNLOG' && exit 0; sleep 0.25; done; exit 1"
  check "the password is not saved" bash -c "! grep -rq secret '$DEVHOME/config'"
  win=$(window '^protected\.pdf'); [ -n "$win" ] && { xdotool windowfocus "$win"; sleep 0.5; }
  before=$(count "pdf print sent")
  k ctrl+p; wait_more "ui: pdf print on pages=20 .*protected=1" 0; sleep 0.5
  rm -f "$DATA/lp-last.pdf"
  k ctrl+p
  check "a protected PDF is printed from an opened copy" bash -c "for _ in \$(seq 1 20); do grep -q 'ui: pdf print sent' '$RUNLOG' && [ \$(grep -c 'ui: pdf print sent' '$RUNLOG') -gt $before ] && exit 0; sleep 0.25; done; exit 1"
  check "lp got a copy without a password, in a private folder" bash -c "\"\$(command -v qpdf)\" --show-encryption '$DATA/lp-last.pdf' | grep -q 'not encrypted' && tail -1 '$LPCALLS' | grep -q -- '-- $DATA/tmp/panero-print-'"
  check "the copy is deleted once lp has it" bash -c "sleep 0.5; [ -z \"\$(ls '$DATA/tmp' | grep panero-print)\" ]"
  check "the password is in no command line and no trace" bash -c "! grep -q secret '$LPCALLS' && ! grep 'ui: pdf' '$RUNLOG' | grep -q secret"
  k Escape; k Escape
  ended
fi
tool "$F/damaged.pdf"
win=$(window '^damaged\.pdf')
check "a damaged file says so in the window" bash -c "for _ in \$(seq 1 20); do grep -q 'ui: pdf opened damaged.pdf status=3' '$RUNLOG' && exit 0; sleep 0.25; done; exit 1"
sleep 0.5; shot "09-damaged"
[ -n "$win" ] && { xdotool windowfocus "$win"; sleep 0.3; k Escape; }
ended

# --- 300 pages ----------------------------------------------------------------------
before=$(count "pdf first page shown")
tool "$F/long.pdf"
win=$(window '^long\.pdf')
wait_more "ui: pdf first page shown" "$before"
ms=$(lastline "pdf first page shown" | grep -o 'in [0-9]*' | cut -d' ' -f2)
check "300 pages: the first page within 300 ms (${ms:-?} ms)" test "${ms:-9999}" -le 300
[ -n "$win" ] && xdotool windowfocus "$win"; sleep 0.3
k End
check "End goes to page 300" bash -c "for _ in \$(seq 1 20); do grep 'ui: pdf page' '$RUNLOG' | tail -1 | grep -qx '.*ui: pdf page 300' && exit 0; sleep 0.2; done; exit 1"
sleep 0.8; shot "10-long-end"
k Escape
ended

# --- from the file manager: F3, the file menu, Quick View ---------------------------
PIDFILE="$RUNTIME/panero.pid"
"$STAGE/usr/bin/panero" --left="$F" --right="$R" >>"$RUNLOG" 2>&1 & APID=$!
main=
for _ in $(seq 1 60); do main=$(xdotool search --onlyvisible --class panero 2>/dev/null | head -1); [ -n "$main" ] && break; sleep 0.25; done
sleep 2
xdotool windowfocus "$main" 2>/dev/null; sleep 0.3
eval "$("$ROOT/dev/scripts/xwin.sh")"
xdotool mousemove $((X+300)) $((Y+174)) click 1; sleep 0.5
# the files: damaged.pdf, long.pdf, protected.pdf, text.pdf
k Home; k End
before=$(count "tool pdf open 1 file")
k F3
check "F3 on a PDF opens it in Panero PDF" wait_more "ui: tool pdf open 1 file(s): ok" "$before"
win=$(window '^text\.pdf')
[ -n "$win" ] && { xdotool windowfocus "$win"; sleep 0.3; k Escape; }
xdotool windowfocus "$main"; sleep 0.3
before=$(count "menu file")
k shift+F10
for _ in $(seq 1 40); do [ "$(count "menu file")" -gt "$before" ] && break; sleep 0.25; done
check "the file menu of a PDF has Open in PDF and Print…" bash -c "grep 'ui: menu file' '$RUNLOG' | tail -1 | tr '|' '\n' | grep -qx 'Open in PDF' && grep 'ui: menu file' '$RUNLOG' | tail -1 | tr '|' '\n' | grep -qx 'Print…'"
shot "11-menu"
k Escape
k ctrl+q
check "Quick View's footer has Open in PDF" bash -c "for _ in \$(seq 1 40); do grep 'ui: quick view actions' '$RUNLOG' | tail -1 | grep -q 'actions open-pdf,print-pdf' && exit 0; sleep 0.25; done; exit 1"
sleep 1; shot "12-quickview"
k ctrl+q
# Combine into One PDF…: pages.pdf and text.pdf marked (Insert marks and moves down)
xdotool windowfocus "$main"; sleep 0.3
k End; k Insert; k Up; k Up; k Insert
before=$(count "menu file")
k shift+F10
for _ in $(seq 1 40); do [ "$(count "menu file")" -gt "$before" ] && break; sleep 0.25; done
menu=$(lastline "menu file" | sed 's/.*ui: menu file: //')
check "two marked PDFs: the file menu has Combine into One PDF…" bash -c "echo '$menu' | tr '|' '\n' | grep -qx 'Combine into One PDF…'"
shot "30-combine-menu"
# the arrow keys skip the separators and the disabled "Marked: N items" heading
downs=$(echo "$menu" | tr '|' '\n' | grep -v -e '^---$' -e '^Marked:' | grep -n -x 'Combine into One PDF…' | cut -d: -f1)
before=$(count "save popup open title=Combine 2 PDFs")
for _ in $(seq 1 "${downs:-1}"); do xdotool key --clearmodifiers Down; done; k Return
check "it asks with the Save popup in Panero's window (pages, then text)" bash -c "for _ in \$(seq 1 40); do [ \$(grep -c 'ui: save popup open title=Combine 2 PDFs name=pages combined folder=$F\$' '$RUNLOG') -gt $before ] && exit 0; sleep 0.25; done; exit 1"
sleep 0.3; shot "31-combine-save"
check "... and says that only the first PDF's bookmarks go along" grep -q 'ui: pdf combine what 40 pages, with the bookmarks and attached files of the first PDF only' "$RUNLOG"
popup_focus 'Combine 2 PDFs'
before=$(count "pdf combine written $F/pages combined.pdf")
k Return
check "Combine writes one PDF with the pages of both (40)" bash -c "for _ in \$(seq 1 40); do [ \$(grep -c 'ui: pdf combine written $F/pages combined.pdf' '$RUNLOG') -gt $before ] && [ \"\$('$(command -v qpdf || echo "$ROOT/build/sdk-qpdf/usr/bin/qpdf")' --show-npages '$F/pages combined.pdf' 2>/dev/null)\" = 40 ] && exit 0; sleep 0.25; done; exit 1"
# a protected PDF among them: named, nothing written
xdotool windowfocus "$main"; sleep 0.3
k Insert   # protected.pdf, where the cursor is, joins the two marked ones
before=$(count "menu file")
k shift+F10
for _ in $(seq 1 40); do [ "$(count "menu file")" -gt "$before" ] && break; sleep 0.25; done
menu=$(lastline "menu file" | sed 's/.*ui: menu file: //')
downs=$(echo "$menu" | tr '|' '\n' | grep -v -e '^---$' -e '^Marked:' | grep -n -x 'Combine into One PDF…' | cut -d: -f1)
before=$(count "pdf combine refused")
for _ in $(seq 1 "${downs:-1}"); do xdotool key --clearmodifiers Down; done; k Return
check "a protected PDF among them is named and nothing is written" bash -c "for _ in \$(seq 1 40); do grep 'ui: pdf combine refused' '$RUNLOG' | tail -1 | grep -q 'protected.pdf: protected with a password' && exit 0; sleep 0.25; done; exit 1"
sleep 0.3; shot "32-combine-refused"
popup_focus; k Escape
stop

echo "pdf: $PASS passed, $FAIL failed (screenshots: $SHOTS)"
[ "$FAIL" -eq 0 ]
