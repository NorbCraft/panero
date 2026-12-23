#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# GUI check of the D-024 panel changes under Xvfb with an isolated profile
# (temporary HOME/XDG dirs below build/, never the real ~/.config/panerorc):
#  1. right-click menu on a file and on empty space: no Preview, no Delete, no
#     Link Handling, no KDE Activities outside Plasma; Copy/Move to Other Panel,
#     Rename, Compress/Extract Here, Properties; Run only for programs; the
#     empty-space menu has New Folder, New File, Paste, Hidden Files, Sort By
#  2. function-key bar: icon + word + key, no Quit (two panels), the one-panel
#     bar (Copy/Cut/Paste, Quick View)
#  3. one-panel mode: Ctrl+Alt+O hides the second panel, Quick View shows beside
#     the files, F5 asks for a folder and copies there, the mode is remembered
#  4. the Sort button in the thumbnail view sorts by size, descending
#  5. Delete moves an image to the isolated Trash in both file views without a
#     question (D-045 B15); Shift+Delete asks "Delete Permanently" and Esc keeps it;
#     non-empty folders: one more question with Skip and Delete All (D-048 D3)
# Uses PANERO_UI_TRACE (the app prints what it shows) and screenshots
# (build/panel-shots, light and dark). Uses the staged build (build/stage).
#
#   dev/scripts/gui-panel-test.sh            (after dev/scripts/run-dev.sh has staged a build)
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
export PANERO_DEV_HOME="$ROOT/build/dev-panel"
DEVHOME="$PANERO_DEV_HOME"
DATA="$ROOT/build/dev-panel-data"
SHOTS="$ROOT/build/panel-shots"
LOG="$ROOT/build/panel-test.log"
rm -rf "$SHOTS"; mkdir -p "$SHOTS"
: > "$LOG"
PASS=0; FAIL=0
check() { # name, command...
  local name="$1"; shift
  if "$@"; then echo "PASS  $name" | tee -a "$LOG"; PASS=$((PASS+1))
  else echo "FAIL  $name" | tee -a "$LOG"; FAIL=$((FAIL+1)); import -window root "$SHOTS/fail-${name//[^A-Za-z0-9]/_}.png" 2>/dev/null; fi
}
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }

make_data() {
  rm -rf "$DATA"; mkdir -p "$DATA/L/sub folder" "$DATA/R"
  local L="$DATA/L"
  printf 'hello\n' > "$L/a.txt"                                  # 6 B
  convert -size 400x300 gradient:'#2563eb'-'#f59e0b' "$L/photo.jpg"
  (cd "$L" && printf 'zip me\n' > inner.txt && zip -q archive.zip inner.txt && rm inner.txt)
  printf '#!/bin/sh\necho hello from panero\n' > "$L/script.sh"; chmod +x "$L/script.sh"
  head -c 2000 /dev/urandom > "$L/notes.bin"; chmod +x "$L/notes.bin"   # executable bit, not a program
  for i in 1 2; do echo "right $i" > "$DATA/R/right file $i.txt"; done
}

STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
RUNTIME="$(mktemp -d /tmp/panero-panel-run.XXXXXX)"   # short: socket paths below build/ get too long
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$RUNTIME" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 \
       PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1
chmod 700 "$XDG_RUNTIME_DIR"; unset WAYLAND_DISPLAY
Xvfb -displayfd 3 -screen 0 1400x900x24 -nolisten tcp 3>"$RUNTIME/display" >/dev/null 2>&1 & XPID=$!
for _ in $(seq 1 20); do [ -s "$RUNTIME/display" ] && break; sleep 0.2; done
if [ ! -s "$RUNTIME/display" ]; then
  echo "FAIL  Xvfb could not start" >&2
  kill "$XPID" 2>/dev/null; rm -rf "$RUNTIME"; exit 1
fi
export DISPLAY=":$(cat "$RUNTIME/display")"
APID=
RUNLOG="$DEVHOME/panel-run.log"
k() { xdotool key "$@"; sleep 0.5; }
lastline() { grep "ui: $1" "$RUNLOG" | tail -1; }
start() { # desktop name
  : > "$RUNLOG"
  XDG_CURRENT_DESKTOP="$1" dbus-run-session -- "$STAGE/usr/bin/panero" --left="$DATA/L" --right="$DATA/R" >>"$RUNLOG" 2>&1 & APID=$!
  sleep 8
  eval $("$ROOT/dev/scripts/xwin.sh")
  xdotool mousemove $((X+500)) $((Y+174)) click 1; sleep 0.5   # focus the left panel
  k Home
}
stop() { # Panero itself (dbus-run-session alone would leave it running on the display), then the bus
  [ -n "$APID" ] || return 0
  local p; p=$(pgrep -P "$APID" -x panero)
  [ -n "$p" ] && kill $p 2>/dev/null
  sleep 2
  [ -n "$p" ] && kill -9 $p 2>/dev/null
  kill $APID 2>/dev/null; sleep 0.5; kill -9 $APID 2>/dev/null; wait $APID 2>/dev/null
  APID=
}
test_on_exit 'stop; kill "$XPID" 2>/dev/null; test_remove "$RUNTIME"'
menu() { # keys to reach the row, then the menu; prints nothing, leaves the menu open
  local before; before=$(grep -c 'ui: menu' "$RUNLOG")
  k "$@"; k shift+F10; sleep 0.7
  for _ in $(seq 1 20); do [ "$(grep -c 'ui: menu' "$RUNLOG")" -gt "$before" ] && break; sleep 0.2; done
}
entries() { lastline "menu $1" | sed 's/^.*ui: menu [a-z]*: //' | tr '|' '\n'; }
has() { entries "$1" | grep -qx -- "$2"; }
hasnt() { ! lastline "menu $1" | tr '|' '\n' | grep -q -- "$2"; }
trash_with_enter() {
  # Panero (D-045 B15): moving to the Trash asks nothing; Ctrl+Z brings the file back
  local view="$1" name="zz trash $1.jpg" warning=""
  cp "$DATA/L/photo.jpg" "$DATA/L/$name" || return 1
  k ctrl+r
  k End
  xdotool key Delete
  local trashed="$XDG_DATA_HOME/Trash/files/$name"
  for _ in $(seq 1 20); do
    warning=$(xdotool search --onlyvisible --name '^(Warning|Move to Trash)' 2>/dev/null | head -1)
    [ -n "$warning" ] && return 1
    if [ ! -e "$DATA/L/$name" ] && cmp -s "$DATA/L/photo.jpg" "$trashed"; then
      shot "trash-after-$view"
      return 0
    fi
    sleep 0.2
  done
  return 1
}
permanent_delete_asks() {
  # Shift+Delete names the permanent deletion; Esc (Cancel is the default) keeps the file
  local name="zz keep.jpg" dialog=""
  cp "$DATA/L/photo.jpg" "$DATA/L/$name" || return 1
  k ctrl+r
  k End
  xdotool key shift+Delete
  for _ in $(seq 1 20); do
    dialog=$(xdotool search --onlyvisible --name '^Delete Permanently' 2>/dev/null | head -1)
    [ -n "$dialog" ] && break
    sleep 0.2
  done
  [ -n "$dialog" ] || return 1
  "$ROOT/dev/scripts/xfocus-top.sh" "Delete Permanently"
  shot "delete-permanently"
  k Escape
  sleep 0.5
  "$ROOT/dev/scripts/xfocus-top.sh"
  test -e "$DATA/L/$name" && rm -f "$DATA/L/$name" && k ctrl+r
}

run_theme() { # light|dark, full checks?
  local theme="$1" full="$2" n
  [ "$theme" = dark ] && n=2 || n=1
  "$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
  printf '\n[Panero Appearance]\nTheme=%s\n' "$n" >> "$DEVHOME/config/panerorc"
  make_data
  start GNOME

  # ---- function-key bar, two panels
  check "[$theme] two-panel F-key bar" bash -c "grep 'ui: fnkeys' '$RUNLOG' | tail -1 | grep -q 'two-panel: Rename F2|View F3|Edit F4|Copy F5|Move F6|New Folder F7|Trash F8|Terminal F9$'"
  check "[$theme] no Quit on the F-key bar" bash -c "! grep 'ui: fnkeys' '$RUNLOG' | tail -1 | grep -q Quit"
  shot "$theme-01-two-panels"

  # ---- right-click menu on a.txt (rows: .. | sub folder | a.txt | archive.zip | notes.bin | photo.jpg | script.sh)
  menu Home Down Down
  shot "$theme-02-menu-file"; k Escape
  if [ "$full" = yes ]; then
    lastline "menu file" >> "$LOG"
    check "file menu: Open (not Run) for a text file" has file "Open"
    check "file menu: no Preview" hasnt file "Preview"
    check "file menu: no Delete entry" bash -c "! grep 'ui: menu file' '$RUNLOG' | tail -1 | tr '|' '\n' | grep -Eq '^(ui: menu file: )?Delete'"
    check "file menu: no Link Handling" hasnt file "Link Handling"
    check "file menu: no Activities outside Plasma" hasnt file "Activities"
    check "file menu: no Create New" hasnt file "Create New"
    check "file menu: Copy to Other Panel" has file "Copy to Other Panel"
    check "file menu: Move to Other Panel" has file "Move to Other Panel"
    check "file menu: Rename" has file "Rename"
    check "file menu: Compress…" has file "Compress…"
    check "file menu: Move to Trash" has file "Move to Trash"
    check "file menu: Copy Path" has file "Copy Path"
    check "file menu: Open Terminal Here" has file "Open Terminal Here"
    check "file menu: Properties…" has file "Properties…"
    check "file menu: no Extract Here for a text file" hasnt file "Extract Here"
    menu Home Down Down Down; k Escape
    check "archive menu: Extract Here" has file "Extract Here"
    menu Home Down Down Down Down; k Escape
    check "executable bit, no program: Open" has file "Open"
    check "executable bit, no program: no Run" hasnt file "Run"
    menu End; k Escape
    check "shell script: Run" has file "Run"
    menu Home Down; k Escape
    check "folder menu: Open in New Tab" has file "Open in New Tab"
  fi

  # ---- empty space (the ".." row)
  menu Home
  shot "$theme-03-menu-background"; k Escape
  if [ "$full" = yes ]; then
    lastline "menu background" >> "$LOG"
    check "background menu: New Folder…" has background "New Folder…"
    check "background menu: New Text File…" has background "New Text File…"
    check "background menu: Paste" has background "Paste"
    check "background menu: Show Hidden Files" bash -c "grep 'ui: menu background' '$RUNLOG' | tail -1 | grep -Eq 'Show Hidden Files \((on|off)\)'"
    check "background menu: Sort By submenu" bash -c "grep 'ui: menu background' '$RUNLOG' | tail -1 | grep -q 'Sort By >\[Name (on),Extension (off),Size (off),Modified (off),Date Taken (off),Rating (off),Type (off),---,Ascending (on),Descending (off),---,Folders First (on)\]'"
  fi
  # the Sort By submenu open (screenshot): Up from the bottom reaches it reliably
  menu Home; k Up Up; k Right; sleep 0.5; shot "$theme-04-menu-sort-by"; k Escape; k Escape

  # ---- Sort button in the thumbnail view
  if [ "$full" = yes ]; then
    xdotool mousemove $((X+500)) $((Y+174)) click 1; sleep 0.5
    check "Details: Delete moves the image to Trash without a question" trash_with_enter Details
    check "Details: Shift+Delete asks Delete Permanently, Esc keeps the file" permanent_delete_asks
  fi
  k alt+shift+t; sleep 2
  if [ "$full" = yes ]; then
    check "Thumbnails: Delete moves the image to Trash without a question" trash_with_enter Thumbnails
  fi
  local pos; pos=$(lastline "sort-button left" | awk '{print $4, $5}')
  echo "sort button: $pos" >> "$LOG"
  if [ -n "$pos" ]; then
    xdotool mousemove $pos click 1; sleep 0.8
    shot "$theme-05-sort-button-menu"
    k Down Down Down Return; sleep 0.8   # Name, Extension, Size
    if [ "$full" = yes ]; then
      check "thumbnails: Sort button sorts by size" bash -c "grep 'ui: sort=' '$RUNLOG' | tail -1 | grep -q 'sort=Size, ascending first=..|sub folder|a.txt|script.sh|archive.zip|notes.bin'"
    fi
    xdotool mousemove $pos click 1; sleep 0.8
    k Down Down Down Down Down Down Down Down Down Return; sleep 0.8   # six columns, Ascending, Descending
    if [ "$full" = yes ]; then
      check "thumbnails: descending" bash -c "grep 'ui: sort=' '$RUNLOG' | tail -1 | grep -q 'sort=Size, descending first=..|sub folder|photo.jpg|notes.bin'"
    fi
    shot "$theme-06-thumbnails-by-size"
    # The following keyboard scenarios use the original name order.
    xdotool mousemove $pos click 1; sleep 0.5
    k Down Return
    xdotool mousemove $pos click 1; sleep 0.5
    k Down Down Down Down Down Down Down Return
  else
    check "[$theme] sort button position traced" false
  fi
  k alt+shift+d; sleep 1.5   # back to Details
  xdotool mousemove $((X+500)) $((Y+174)) click 1; sleep 0.5

  if [ "$full" = yes ]; then
    # ---- Shift+Del: delete permanently, after asking (the menu has no Delete entry)
    printf 'bye\n' > "$DATA/L/zz delete me.txt"; k ctrl+r; sleep 1
    k End; xdotool key shift+Delete; sleep 1.5; "$ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3
    shot "$theme-12-shift-del-asks"
    k alt+d; sleep 1.5; "$ROOT/dev/scripts/xfocus-top.sh"
    check "Shift+Del deletes after asking" test ! -e "$DATA/L/zz delete me.txt"
    check "Shift+Del does not use the Trash" bash -c "! ls '$DEVHOME/data/Trash/files' 2>/dev/null | grep -q 'zz delete me'"
    xdotool mousemove $((X+500)) $((Y+174)) click 1; sleep 0.5

    # ---- non-empty folders: one more question in the same look (D-048 D3); Skip keeps the folder
    mkdir -p "$DATA/L/aaa full/inner"; printf 'x\n' > "$DATA/L/aaa full/inner/x.txt"; printf 'y\n' > "$DATA/L/zzz plain.txt"
    k ctrl+r; sleep 1
    k Home; k Down; k Insert; k End; k Insert   # marks "aaa full" and "zzz plain.txt"
    xdotool key shift+Delete; sleep 1.5; "$ROOT/dev/scripts/xfocus-top.sh" "Delete Permanently"; sleep 0.3
    k alt+d; sleep 1.5
    check "non-empty folder: a second question" bash -c "[ -n \"\$(xdotool search --onlyvisible --name '^Delete Permanently' 2>/dev/null)\" ]"
    check "the questions' titles are not cut off (dev.4)" bash -c "grep -q 'ui: popup tone=.* heading fits' '$RUNLOG' && ! grep -q 'ui: popup tone=.* heading cut' '$RUNLOG'"
    "$ROOT/dev/scripts/xfocus-top.sh" "Delete Permanently"; sleep 0.3
    shot "$theme-12b-non-empty-folder"
    k alt+s; sleep 1.5; "$ROOT/dev/scripts/xfocus-top.sh"
    check "non-empty folder: Skip deletes the rest and keeps the folder" test -d "$DATA/L/aaa full/inner" -a ! -e "$DATA/L/zzz plain.txt"
    xdotool mousemove $((X+500)) $((Y+174)) click 1; sleep 0.5
    k Home; k Down
    xdotool key shift+Delete; sleep 1.5; "$ROOT/dev/scripts/xfocus-top.sh" "Delete Permanently"; sleep 0.3
    k alt+d; sleep 1.5; "$ROOT/dev/scripts/xfocus-top.sh" "Delete Permanently"; sleep 0.3
    k alt+d; sleep 1.5; "$ROOT/dev/scripts/xfocus-top.sh"
    check "non-empty folder: Delete All deletes it" test ! -e "$DATA/L/aaa full"
    xdotool mousemove $((X+500)) $((Y+174)) click 1; sleep 0.5
  fi

  # ---- one-panel mode
  k ctrl+alt+o; sleep 1
  check "[$theme] one panel: right panel hidden" bash -c "grep 'ui: panels' '$RUNLOG' | tail -1 | grep -q 'left=1 right=0'"
  check "[$theme] one-panel F-key bar" bash -c "grep 'ui: fnkeys' '$RUNLOG' | tail -1 | grep -q 'one-panel: Rename F2|Edit F4|Copy Ctrl+C|Cut Ctrl+X|Paste Ctrl+V|New Folder F7|Trash F8|Terminal F9|Quick View Ctrl+Q$'"
  shot "$theme-07-one-panel"
  if [ "$full" = yes ]; then
    menu Home Down Down; k Escape
    check "one panel: menu offers Copy to Folder…" has file "Copy to Folder…"
    k Tab; sleep 0.5
    check "one panel: Tab does not show the hidden panel" bash -c "grep 'ui: panels' '$RUNLOG' | tail -1 | grep -q 'left=1 right=0'"
  fi
  # Quick View beside the files
  k Home Down Down; k ctrl+q; sleep 2
  check "[$theme] one panel + Quick View: side by side" bash -c "grep 'ui: panels' '$RUNLOG' | tail -1 | grep -q 'left=1 right=1'"
  shot "$theme-08-one-panel-quick-view"
  k ctrl+q; sleep 1
  check "[$theme] Quick View off: one panel again" bash -c "grep 'ui: panels' '$RUNLOG' | tail -1 | grep -q 'left=1 right=0'"
  # F5 asks for a folder (Panero's pop-up)
  k Home Down Down; xdotool key F5; sleep 2; "$ROOT/dev/scripts/xfocus-top.sh"; sleep 0.5
  check "[$theme] one panel: F5 asks for a folder" bash -c "grep -q 'heading=\"Copy “a.txt”\"' '$RUNLOG'"
  shot "$theme-09-destination-dialog"
  k ctrl+a; xdotool type --delay 30 "$DATA/R/"; sleep 1; k Return; sleep 2.5
  "$ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3
  check "[$theme] one panel: F5 copied to the chosen folder" cmp -s "$DATA/L/a.txt" "$DATA/R/a.txt"
  stop

  # ---- remembered across restarts
  check "[$theme] one-panel mode saved" grep -q '^One Panel=true' "$DEVHOME/config/panerorc"
  start GNOME
  # (the side that was active is shown: the left one, or the right one when the kill came before saving)
  check "[$theme] restart: still one panel" bash -c "grep 'ui: panels' '$RUNLOG' | tail -1 | grep -Eq 'left=1 right=0|left=0 right=1'"
  check "[$theme] restart: one-panel F-key bar" bash -c "grep 'ui: fnkeys' '$RUNLOG' | tail -1 | grep -q 'one-panel:'"
  # second F5: the last folder is suggested and listed under Recent
  k Home Down Down Down; xdotool key F5; sleep 2; "$ROOT/dev/scripts/xfocus-top.sh"; sleep 0.5
  check "[$theme] second F5: the last folder is suggested" bash -c "grep 'ui: copy popup suggested' '$RUNLOG' | tail -1 | grep -qF 'suggested=$DATA/R '"
  shot "$theme-10-destination-recent"
  k Escape; sleep 1; "$ROOT/dev/scripts/xfocus-top.sh"
  check "[$theme] destination cancelled: nothing copied" test ! -e "$DATA/R/archive.zip"
  xdotool mousemove $((X+500)) $((Y+174)) click 1; sleep 0.5
  k ctrl+alt+o; sleep 1
  check "[$theme] two panels again" bash -c "grep 'ui: panels' '$RUNLOG' | tail -1 | grep -q 'left=1 right=1'"
  stop
  check "[$theme] two-panel mode saved" grep -q '^One Panel=false' "$DEVHOME/config/panerorc"

  if [ "$full" = yes ] && ls /usr/lib/*/qt5/plugins/kf5/kfileitemaction/kactivitymanagerd_fileitem_linking_plugin.so >/dev/null 2>&1; then
    # ---- in a Plasma session the Activities entries stay
    start KDE
    menu Home Down Down; k Escape
    lastline "menu file" >> "$LOG"
    check "Plasma session: Activities shown" bash -c "grep 'ui: menu file' '$RUNLOG' | tail -1 | grep -q 'Activities'"
    stop
  fi
}

run_theme light yes
run_theme dark no

# ---- column widths follow the window in both panels (dev.5 owner note: the left panel's
# columns stayed fixed). A tab saved by Krusader's rule (automatic widths off after a
# column was dragged) starts filled again; a dragged column edge moves the width between
# the two columns beside it, and the Name column still follows the window afterwards.
make_data
"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
kwriteconfig5 --file "$DEVHOME/config/panerorc" --group Startup --group "Left Tab Bar" --group Tabs --group Tab0 --group View --key AutoResizeColumns false
columns() { # left|right: the newest "ui: columns" line of that panel (its view, found by
  # the first lines' positions: the left panel's header is further left)
  local first; first=$(grep -o 'ui: columns view=[0-9a-f]* x=[0-9-]*' "$RUNLOG" | sed 's/ui: columns view=//; s/ x=/ /' | sort -u -k2,2n)
  local view; if [ "$1" = left ]; then view=$(echo "$first" | head -1 | cut -d' ' -f1); else view=$(echo "$first" | tail -1 | cut -d' ' -f1); fi
  [ -n "$view" ] && grep "ui: columns view=$view " "$RUNLOG" | tail -1
}
field() { echo "$1" | grep -o " $2=[0-9-]*" | cut -d= -f2; }
filled() { local c; c=$(columns "$1"); [ -n "$c" ] && [ "$(field "$c" sum)" = "$(field "$c" width)" ]; }
num() { [[ "$1" =~ ^[0-9]+$ ]]; }
start GNOME
WIN=$(for w in $(xdotool search --onlyvisible --pid "$(pgrep -P "$APID" -x panero)" 2>/dev/null); do
        eval "$(xdotool getwindowgeometry --shell "$w")"; echo "$((WIDTH * HEIGHT)) $w"; done | sort -n | tail -1 | cut -d' ' -f2)
echo "columns: main window $WIN" >> "$LOG"
xdotool windowsize "$WIN" 1300 800; sleep 2
eval $("$ROOT/dev/scripts/xwin.sh")
check "columns: both panels fill their width" bash -c "$(declare -f columns field filled); RUNLOG='$RUNLOG'; filled left && filled right"
C=$(columns left); NAME0=$(field "$C" name); EXT0=$(field "$C" ext)
EDGE_X=$(( $(field "$C" x) + NAME0 - 1 )); EDGE_Y=$(( $(field "$C" y) + 8 ))
xdotool mousemove "$EDGE_X" "$EDGE_Y"; sleep 0.3; xdotool mousedown 1; sleep 0.2
for step in 1 2 3 4; do xdotool mousemove $((EDGE_X + step * 10)) "$EDGE_Y"; sleep 0.1; done
xdotool mouseup 1; sleep 1
C=$(columns left)
echo "columns after the drag: $C (before: name=$NAME0 ext=$EXT0)" >> "$LOG"
check "columns: a dragged edge moves width from the next column" \
  bash -c "$(declare -f num); num '$NAME0' && num '$(field "$C" name)' && [ $(field "$C" name)0 -gt ${NAME0}0 ] && [ $(field "$C" ext)0 -lt ${EXT0}0 ] && [ '$(field "$C" sum)' = '$(field "$C" width)' ]"
NAME1=$(field "$C" name); RNAME1=$(field "$(columns right)" name)
xdotool windowsize "$WIN" 1150 800; sleep 2
shot "columns-narrow-window"
C=$(columns left); R=$(columns right)
echo "columns after the narrower window: left $C, right $R" >> "$LOG"
check "columns: after a drag the left panel still follows the window" \
  bash -c "$(declare -f num); num '$NAME1' && num '$(field "$C" name)' && [ $(field "$C" name)0 -lt ${NAME1}0 ] && [ '$(field "$C" sum)' = '$(field "$C" width)' ]"
check "columns: the right panel follows the window too" \
  bash -c "$(declare -f num); num '$RNAME1' && num '$(field "$R" name)' && [ $(field "$R" name)0 -lt ${RNAME1}0 ] && [ '$(field "$R" sum)' = '$(field "$R" width)' ]"
# a name longer than the panel: the Name column can be widened until the whole name shows and
# no further (owner: p30-dev1, p31-dev1); a folder with short names has the usual widths again
LONG="A very long name that does not fit into one panel, $(printf 'with more words %.0s' 1 2 3 4 5)end.txt"
printf 'x\n' > "$DATA/L/$LONG"; sleep 1.5
drag_name() { # by pixels
  local c x y
  c=$(columns left); x=$(( $(field "$c" x) + $(field "$c" name) - 1 )); y=$(( $(field "$c" y) + 8 ))
  xdotool mousemove "$x" "$y"; sleep 0.3; xdotool mousedown 1; sleep 0.2
  for step in $(seq 1 30); do xdotool mousemove $((x + step * $1 / 30)) "$y"; sleep 0.05; done
  xdotool mouseup 1; sleep 1
}
C0=$(columns left); drag_name 300; C1=$(columns left)
echo "columns with a long name: $C0 -> $C1" >> "$LOG"
check "columns: Name grows past the panel for a long name" \
  bash -c "[ '$(field "$C1" name)' -gt $(($(field "$C0" name) + 150)) ] && [ '$(field "$C1" sum)' -gt '$(field "$C1" width)' ]"
xdotool mousemove $(( $(field "$C1" x) + 40 )) $(( $(field "$C1" y) + 60 )); sleep 0.2; shot "columns-long-name"
"$ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3
rm -f "$DATA/L/$LONG"; sleep 2
C2=$(columns left); echo "columns without the long name: $C2" >> "$LOG"
check "columns: without the long name the list fits the panel again" \
  bash -c "[ '$(field "$C2" name)' -lt '$(field "$C1" name)' ] && [ '$(field "$C2" sum)' = '$(field "$C2" width)' ]"
stop
check "columns: saved under the new key" grep -q '^Fit Columns=true' "$DEVHOME/config/panerorc"

# ---- first-start assistant: the "One or two panels" page (new profile, light)
"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
rm -f "$DEVHOME/config/panerorc"
: > "$RUNLOG"
XDG_CURRENT_DESKTOP=GNOME dbus-run-session -- "$STAGE/usr/bin/panero" --left="$DATA/L" --right="$DATA/R" >>"$RUNLOG" 2>&1 & APID=$!
sleep 6; "$ROOT/dev/scripts/xfocus-top.sh"; sleep 0.5
# D-045: the welcome page; the first card (two panels) has the focus, Space chooses it
shot "light-11-first-start-panels"
k space; for _ in 1 2 3 4 5; do k Return; done; k Return; sleep 5   # Next through the steps, Start Panero with two panels
check "first start: the Two panels card gives two panels" bash -c "grep 'ui: panels' '$RUNLOG' | tail -1 | grep -q 'left=1 right=1'"
stop

echo "RESULT: $PASS passed, $FAIL failed (log $LOG, screenshots $SHOTS)" | tee -a "$LOG"
[ "$FAIL" -eq 0 ]
