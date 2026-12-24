#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test of the 0.1.1 look items (D-024) under Xvfb with an isolated
# profile (temporary HOME/XDG, never the real ~/.config/panerorc):
#  1. Look: Inter and Papirus by default (when the staged build ships them,
#     CMake -DPANERO_FONTS_DIR / -DPANERO_ICON_THEMES_DIR), light and dark.
#  2. Tabs at the top, always shown; a double click on the free space opens a
#     tab, "+" opens one, a middle click closes one.
#  3. The other panel's folder: Ctrl+= takes it, Ctrl+Shift+= sends this one
#     (also on a US layout, where it is Ctrl++ too), Ctrl+Right/Left (Total
#     Commander), the path bar button (click / right-click).
#  4. Drive buttons: icon size 16/22/32 and text icon/short/beside/under.
#  5. Hidden files faded in the Details, Brief and Thumbnails views.
# Screenshots: build/look-shots (light and dark). Uses the staged build:
#
#   DESTDIR=build/stage ninja -C build install && dev/scripts/gui-look-test.sh
#   PHASES="2 3" dev/scripts/gui-look-test.sh   (only some parts)
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DEVHOME="$ROOT/build/dev-look"
DATA="$ROOT/build/dev-look-data"
SHOTS="$ROOT/build/look-shots"
STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
LOG="$ROOT/build/look-test.log"
RUNLOG="$DEVHOME/run.log"
PASS=0; FAIL=0; SKIP=0
check() { local name="$1"; shift
  if "$@"; then echo "PASS  $name" | tee -a "$LOG"; PASS=$((PASS+1)); else echo "FAIL  $name" | tee -a "$LOG"; FAIL=$((FAIL+1)); fi; }
skip() { echo "SKIP  $1" | tee -a "$LOG"; SKIP=$((SKIP+1)); }
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }
k() { xdotool key --clearmodifiers "$@"; sleep 0.7; }
title() { xdotool getwindowname "$(mainwin)" 2>/dev/null; }
title_is() { # folder name: the window title starts with it ("R — Panero")
  local i; for i in $(seq 1 15); do case "$(title)" in "$1 "*) return 0 ;; esac; sleep 0.2; done
  echo "      title: $(title)" | tee -a "$LOG"; return 1; }
mainwin() { local w best=0 main=""
  for w in $(xdotool search --onlyvisible --class panero 2>/dev/null); do
    eval "$(xdotool getwindowgeometry --shell "$w" | sed 's/^/W_/')"
    if [ $((W_WIDTH*W_HEIGHT)) -gt $best ]; then best=$((W_WIDTH*W_HEIGHT)); main=$w; fi
  done; echo "$main"; }
logged() { grep -q -- "$1" "$RUNLOG"; }
wait_logged() { local i; for i in $(seq 1 20); do logged "$1" && return 0; sleep 0.25; done; return 1; }
mean() { # image, WxH+X+Y: mean grey value 0..1 of that area
  convert "$1" -crop "$2" -colorspace Gray -format '%[fx:mean]' info: 2>/dev/null; }

[ -x "$STAGE/usr/bin/panero" ] || { echo "no staged build in $STAGE" >&2; exit 2; }
rm -rf "$DATA" "$SHOTS"; mkdir -p "$DATA/L/Documents" "$DATA/L/Music" "$DATA/L/.hiddendir" "$DATA/R" "$SHOTS"
: > "$LOG"
for f in a.txt b.pdf c.png d.zip e.cpp; do echo x > "$DATA/L/$f"; done
echo hidden > "$DATA/L/.hidden.txt"
for f in r1.txt r2.mp3; do echo x > "$DATA/R/$f"; done
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
HAVE_PAPIRUS=0; [ -f "$STAGE/usr/share/panero/icons/Papirus/index.theme" ] && HAVE_PAPIRUS=1
HAVE_INTER=0; [ -f "$STAGE/usr/share/panero/fonts/Inter-Regular.ttf" ] && HAVE_INTER=1

seed() { # lines for [Panero Appearance]
  rm -rf "$DEVHOME"; mkdir -p "$DEVHOME/config"
  printf 'First Time=false\nConfig Version=1\n\n[ViewerModule]\nFirstRun=false\n\n[Panero]\nFirst Start Assistant Shown=true\n\n[Look&Feel]\nShow Hidden=true\n\n[Panero Appearance]\n%s\n' "$1" \
    > "$DEVHOME/config/panerorc"
}
RUNDIR=$(mktemp -d /tmp/panero-look.XXXXXX) # (socket paths below a deep build folder exceed 108 bytes)
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$RUNDIR" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 \
       PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1
unset WAYLAND_DISPLAY
mkdir -p "$DEVHOME"
Xvfb -displayfd 3 -screen 0 1400x900x24 -nolisten tcp 3>"$RUNDIR/display" >/dev/null 2>&1 & XPID=$!
for i in $(seq 1 20); do [ -s "$RUNDIR/display" ] && break; sleep 0.3; done
export DISPLAY=":$(cat "$RUNDIR/display")"
setxkbmap us 2>/dev/null || true
APID=""
start() { # left, right
  : > "$RUNLOG"
  dbus-run-session -- "$STAGE/usr/bin/panero" --debug --left="$1" --right="$2" >>"$RUNLOG" 2>&1 & APID=$!
  for i in $(seq 1 40); do [ -n "$(mainwin)" ] && break; sleep 0.25; done
  sleep 5
  eval "$("$ROOT/dev/scripts/xwin.sh")"
}
stop() {
  [ -n "$APID" ] || return 0
  local pid; pid=$(pgrep -P "$APID" -x panero)
  if [ -n "$pid" ]; then
    kill "$pid" 2>/dev/null
    sleep 1.5
    kill -9 "$pid" 2>/dev/null
  fi
  wait "$APID" 2>/dev/null; APID=""
}
test_on_exit 'stop; kill $XPID 2>/dev/null; test_remove "$RUNDIR"'
# positions inside the window (Xvfb without a window manager, 1260x765 window)
TAB_Y=69          # tab strip
LEFT_FREE_X=450   # free space right of the left panel's "+"
LEFT_TAB0_X=287   # the left panel's first tab
RIGHT_PLUS_X=1224 # the right panel's path-row "+" (one tab)
ROW_Y0=169        # first file row ("..") with no tab strip (below the drive buttons row)
LEFT_ROW_X=420
OTHER_BTN_Y=104   # path bar with no tab strip (below the drive buttons row)
LEFT_OTHER_X=690  # the left panel's other-panel button (icon part)
want() { case " ${PHASES:-1 2 3 4 5} " in *" $1 "*) return 0 ;; esac; return 1; }
# the path of the panel that is not the active one can be read (review 10-6): the strongest ink of the path row
path_readable() { # picture
  python3 -I - "$SHOTS/$1.png" "$1" <<'PY'
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert('RGB')
def lum(c):
    return sum(f * (v / 12.92 if v <= .03928 else ((v + .055) / 1.055) ** 2.4) for f, v in zip((.2126, .7152, .0722), (x / 255 for x in c)))
from collections import Counter
row = im.crop((470, 161, 625, 182)) # the left panel's path; the right one is active at the start
ground = lum(Counter(row.getdata()).most_common(1)[0][0])
best = max((max(l, ground) + .05) / (min(l, ground) + .05) for l in map(lum, set(row.getdata())))
print('      path of the other panel: contrast %.1f' % best)
sys.exit(0 if 4.3 <= best < 9 else 1)
PY
}
click() { xdotool mousemove $((X+$1)) $((Y+$2)) click "${3:-1}"; sleep 0.7; }

LOOK='Theme=1
Icon Set=line'

# ================= 1. look, tabs, hidden files (light) =================
if want 1; then
seed "$LOOK"
start "$DATA/L" "$DATA/R"
shot 01-light
check "light: the other panel's path can be read, and is quieter" path_readable 01-light
if [ $HAVE_PAPIRUS = 1 ]; then
  check "Papirus file icons by default (light)" logged 'Panero appearance: dark = false icon theme = "panero-line-light-panero-files-Papirus-'
else skip "Papirus not in the staged build (-DPANERO_ICON_THEMES_DIR)"; fi
if [ $HAVE_INTER = 1 ]; then
  check "Inter is the application font" logged 'font = "Inter"'
else skip "Inter not in the staged build (-DPANERO_FONTS_DIR)"; fi
check "tab bar hidden with one tab (left)" logged 'Panero tabs: left 1 shown false'
check "tab bar hidden with one tab (right)" logged 'Panero tabs: right 1 shown false'
# hidden rows: ".hiddendir" (row 2) lighter than "Documents" (row 3)
hidden=$(mean "$SHOTS/01-light.png" "70x12+$((X+308))+$((Y+ROW_Y0+18))")
normal=$(mean "$SHOTS/01-light.png" "70x12+$((X+308))+$((Y+ROW_Y0+42))")
echo "      grey of the name: hidden $hidden, normal $normal (1 = white)" | tee -a "$LOG"
check "hidden folder drawn faded (Details)" python3 -I -c "import sys; sys.exit(0 if $hidden - $normal > 0.03 else 1)"

# ---- hidden files in the Brief and Thumbnails views
click "$LEFT_ROW_X" "$ROW_Y0"
k alt+shift+b; sleep 1; shot 04-hidden-brief
k alt+shift+t; sleep 2; shot 05-hidden-thumbnails
k alt+shift+d
sleep 1

# ---- tabs: double click on the free space, "+", middle click
k ctrl+t
check "two tabs reveal the tab strip" wait_logged 'Panero tabs: left 2 shown true'
click "$LEFT_FREE_X" "$TAB_Y" ; xdotool click --repeat 2 --delay 80 1; sleep 1
check "double click on the free tab space opens a tab" wait_logged 'Panero tabs: left 3'
click "$RIGHT_PLUS_X" "$OTHER_BTN_Y"
check "path-row \"+\" opens a tab (right)" wait_logged 'Panero tabs: right 2'
shot 02-two-tabs
click "$LEFT_TAB0_X" "$TAB_Y" 2
check "middle click closes a tab" bash -c "grep 'Panero tabs: left' '$RUNLOG' | tail -1 | grep -q 'left 2'"
shot 03-tab-closed

stop
fi

# ================= 2. the other panel's folder =================
if want 2; then
seed "$LOOK"
start "$DATA/L" "$DATA/R"
goto() { # open a folder in the left panel by its path; the focus back in its list
  k ctrl+l; xdotool type --delay 20 "$1"; k Return; sleep 0.8; click "$LEFT_ROW_X" "$ROW_Y0"; }
click "$LEFT_ROW_X" "$ROW_Y0"                       # the left panel is active
check "left panel active on L" title_is L
k ctrl+equal
check "Ctrl+= shows the other panel's folder here" title_is R
goto "$DATA/L"
check "back on L" title_is L
k Tab
check "Tab: the right panel (still on R) is active" title_is R
k Tab
k ctrl+shift+equal; sleep 0.8                       # on this (US) keyboard it is Ctrl++
shot 06a-pattern
check "Ctrl++ asks for the pattern to mark, also on a US keyboard" bash -c "[ -n \"\$(xdotool search --onlyvisible --name 'Mark by Pattern' 2>/dev/null)\" ]"
k Escape; sleep 0.3
click "$LEFT_ROW_X" "$ROW_Y0"                       # (no window manager here: back into the window)
k alt+shift+o
shot 06b-sent
k Tab
check "Alt+Shift+O shows this folder in the other panel" title_is L
k Tab
k Home; k Down; k Down                              # .., .hiddendir, Documents
k ctrl+Right
k Tab
check "Ctrl+Right (towards the other panel): the folder under the cursor there" title_is Documents
k Tab
k ctrl+Left
check "Ctrl+Left (the panel's own side): the folder under the cursor here" title_is Documents
goto "$DATA/L"
shot 06-other-panel-button
click "$LEFT_OTHER_X" "$OTHER_BTN_Y"
check "path bar button: the other panel's folder here" title_is Documents
goto "$DATA/L"
click "$LEFT_OTHER_X" "$OTHER_BTN_Y" 3
k Tab
check "path bar button, right-click: this folder in the other panel" title_is L
grep -i 'ambiguous' "$RUNLOG" | sed 's/^/      /' | head -3 | tee -a "$LOG"
stop
fi

# ================= 3. drive buttons =================
if want 3; then
for variant in "16 icon" "22 beside" "32 under" "22 short"; do
  set -- $variant
  seed "$LOOK
Show Drive Buttons=true
Drive Button Icon Size=$1
Drive Button Text=$2"
  start "$DATA/L" "$DATA/R"
  shot "07-drives-$1-$2"
  check "drive buttons: icon size $1, text $2" wait_logged "Panero drive buttons: .* icon size $1 text \"$2\""
  stop
done
# the button heights follow the icon size and the text position
seed "$LOOK
Show Drive Buttons=true
Drive Button Icon Size=32
Drive Button Text=under"
start "$DATA/L" "$DATA/R"; big=$(grep -o 'icon size 32 text "under" height [0-9]*' "$RUNLOG" | head -1 | awk '{print $NF}'); stop
seed "$LOOK
Show Drive Buttons=true
Drive Button Icon Size=16
Drive Button Text=icon"
start "$DATA/L" "$DATA/R"; small=$(grep -o 'icon size 16 text "icon" height [0-9]*' "$RUNLOG" | head -1 | awk '{print $NF}'); stop
echo "      drive button height: small/icon ${small:-?} px, large/under ${big:-?} px" | tee -a "$LOG"
check "large buttons with the name under the icon are taller" test "${big:-0}" -gt "$(( ${small:-99} + 20 ))"
fi

if want 5; then
seed "$LOOK
Show Drive Buttons=true
Drive Button Icon Size=22
Drive Button Text=beside"
start "$DATA/L" "$DATA/R"
click 295 70 3
shot 07-drive-context-menu
click 440 164
shot 07-drive-icon-size-menu
click 575 216
check "drive menu applies large icons to both bars" bash -c "[ \$(grep -c 'icon size 32 text \"beside\"' '$RUNLOG') -ge 2 ]"
click 295 70 3
click 440 190
shot 07-drive-text-menu
click 575 268
check "drive menu applies text below the icon to both bars" bash -c "[ \$(grep -c 'icon size 32 text \"under\"' '$RUNLOG') -ge 2 ]"
check "drive menu saves the icon size" grep -qx 'Drive Button Icon Size=32' "$DEVHOME/config/panerorc"
check "drive menu saves the text style" grep -qx 'Drive Button Text=under' "$DEVHOME/config/panerorc"
shot 07-drive-context-applied
stop
start "$DATA/L" "$DATA/R"
check "drive menu appearance survives restart" bash -c "[ \$(grep -c 'icon size 32 text \"under\"' '$RUNLOG') -ge 2 ]"
stop
fi

# ================= 4. dark =================
if want 4; then
seed "${LOOK/Theme=1/Theme=2}
Show Drive Buttons=true"
start "$DATA/L" "$DATA/R"
shot 08-dark
check "dark: the other panel's path can be read, and is quieter" path_readable 08-dark
if [ $HAVE_PAPIRUS = 1 ]; then
  check "Papirus-Dark with the dark look" logged 'icon theme = "panero-line-dark-panero-files-Papirus-Dark-'
fi
click "$LEFT_ROW_X" "$ROW_Y0"
k alt+shift+t; sleep 2; shot 09-dark-thumbnails
stop
fi

echo "PASS: $PASS  FAIL: $FAIL  SKIP: $SKIP  (screenshots: $SHOTS)" | tee -a "$LOG"
[ "$FAIL" -eq 0 ]
