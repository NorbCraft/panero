#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test (Xvfb, temporary HOME/XDG, D-022): the first-start assistant on
# an empty profile; the Settings window by Ctrl+, and by the gear's "All
# Settings..." (an option changed and its config key checked); the Quick
# Settings popup; Krusader bookmarks imported into Pinned; Ctrl+D shows the
# Pinned list; the Tools menu. Screenshots go to build/settings-shots.
#
#   dev/scripts/gui-settings-test.sh   (after a staged build: DESTDIR=build/stage ninja -C build install)
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DEVHOME="$ROOT/build/dev-settings"
SHOTS="$ROOT/build/settings-shots"
STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
RC="$DEVHOME/config/panerorc"
PASS=0; FAIL=0
check() { local name="$1"; shift
  if "$@"; then echo "PASS  $name"; PASS=$((PASS+1)); else echo "FAIL  $name"; FAIL=$((FAIL+1)); fi; }
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }
key() { xdotool key --clearmodifiers "$@"; sleep 0.6; }
win() { xdotool search --onlyvisible --name "$1" 2>/dev/null | head -1; }
waitwin() { local i; for i in $(seq 1 "${2:-20}"); do [ -n "$(win "$1")" ] && return 0; sleep 0.5; done; return 1; }
rcvalue() { # group key
  awk -v g="[$1]" -v k="$2" '$0==g{f=1;next} /^\[/{f=0} f && index($0,k"=")==1{print substr($0,length(k)+2)}' "$RC"; }
mainwin() { local w best=0 main=""
  for w in $(xdotool search --onlyvisible --class panero 2>/dev/null); do
    eval "$(xdotool getwindowgeometry --shell "$w" | sed 's/^/W_/')"
    if [ $((W_WIDTH*W_HEIGHT)) -gt $best ]; then best=$((W_WIDTH*W_HEIGHT)); main=$w; fi
  done; echo "$main"; }

LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
rm -rf "$DEVHOME" "$SHOTS"; mkdir -p "$DEVHOME"/{config,data,cache,runtime} "$SHOTS"; chmod 700 "$DEVHOME/runtime"
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$DEVHOME/runtime" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 PANERO_NO_WHATS_NEW=1 \
       PANERO_UI_TRACE=1
unset WAYLAND_DISPLAY PANERO_NO_FIRST_START_ASSISTANT
# the desktop's defaults before Panero: a text editor, another PDF program and a web
# browser for web pages (no Panero tool takes them)
MIMEAPPS="$DEVHOME/config/mimeapps.list"
printf '[Default Applications]\ntext/plain=org.gnome.TextEditor.desktop\napplication/pdf=org.gnome.Evince.desktop\ntext/html=firefox.desktop\n' > "$MIMEAPPS"
has_tool() { ls "$STAGE"/usr/lib/*/panero/plugins/tools/panero_"$1".so >/dev/null 2>&1; }
# a free display chosen by Xvfb itself (other tests may run at the same time)
Xvfb -displayfd 3 -screen 0 1600x1000x24 -nolisten tcp 3>"$DEVHOME/display" >/dev/null 2>&1 & XPID=$!
for i in $(seq 1 20); do [ -s "$DEVHOME/display" ] && break; sleep 0.3; done
export DISPLAY=":$(cat "$DEVHOME/display")"; echo "display $DISPLAY"
APID=""
start() { dbus-run-session -- "$STAGE/usr/bin/panero" "$@" >>"$DEVHOME/run.log" 2>&1 & APID=$!; }
stop() {
  [ -n "$APID" ] || return 0
  local pid; pid=$(pgrep -P "$APID" -x panero)
  if [ -n "$pid" ]; then
    kill "$pid" 2>/dev/null
    sleep 2
    kill -9 "$pid" 2>/dev/null
  fi
  wait "$APID" 2>/dev/null; APID=""
}
test_on_exit 'stop; kill $XPID 2>/dev/null'

# ---- 1. first start: the assistant on an empty profile ---------------------------------
start --left="$DEVHOME" --right="$DEVHOME"
waitwin '^Welcome to Panero$' 40
check "first start (empty profile) opens the first-start assistant" test -n "$(win '^Welcome to Panero$')"
shot 01-welcome
# D-045 B08/B09, D-057 FS1: nothing preselected; Next stays disabled until a card is chosen
key Return
check "Next waits for a way of working" test -n "$(win '^Welcome to Panero$')"
eval "$(xdotool getwindowgeometry --shell "$(win '^Welcome to Panero$')")"
xdotool mousemove $((X + 390)) $((Y + 170)) click 1; sleep 0.6   # the middle card: two panels, commander
shot 02-welcome-commander
for _ in 1 2 3 4 5; do key Return; sleep 0.4; done   # Next through the assistant's steps
key Return                                   # Start Panero
sleep 8; shot 06-first-main-window
main_ready() { [ -n "$(mainwin)" ] && [ -z "$(win '^Welcome to Panero$')" ]; }
check "the main window opens after the welcome page" main_ready
check "the welcome page is remembered (First Start Assistant Shown)" test "$(rcvalue Panero 'First Start Assistant Shown')" = true
check "the commander card stores the mouse selection (Panero mode 5)" test "$(rcvalue 'Look&Feel' 'Mouse Selection')" = 5
# the tools open their files from the first start on (owner, 0.8.0~dev.1), once, Photos
# too (D-064 P1); the previous program comes back when a tool is switched off (below)
check "first start: Panero PDF opens PDFs" grep -qx 'application/pdf=io.github.norbcraft.panero.pdf.desktop' "$MIMEAPPS"
check "first start: the user's other defaults are kept" grep -qx 'text/html=firefox.desktop' "$MIMEAPPS"
check "first start: Photos opens photos" grep -qx 'image/jpeg=io.github.norbcraft.panero.imageviewer.desktop' "$MIMEAPPS"
check "first start: done once (Tools Made Default)" test "$(rcvalue 'Panero Integration' 'Tools Made Default')" = true
check "first start: done once for Photos (Photos Made Default)" test "$(rcvalue 'Panero Integration' 'Photos Made Default')" = true
# Panero Text (Phase 31, D-067), once, with its own key as Photos
if has_tool text; then
  check "first start: Panero Text opens text files" grep -qx 'text/plain=io.github.norbcraft.panero.text.desktop' "$MIMEAPPS"
  check "first start: done once for Text (Text Made Default)" test "$(rcvalue 'Panero Integration' 'Text Made Default')" = true
fi
if ls "$STAGE"/usr/lib/*/panero/plugins/tools/panero_player.so >/dev/null 2>&1; then
  check "first start: Panero Player opens videos and music" bash -c \
    "grep -qx 'video/mp4=io.github.norbcraft.panero.player.desktop' '$MIMEAPPS' && grep -qx 'audio/mpeg=io.github.norbcraft.panero.player.desktop' '$MIMEAPPS'"
fi
stop

# ---- 2. returning user: no assistant; bookmarks imported into Pinned -------------------
mkdir -p "$DEVHOME/data/panero" "$DEVHOME/Work/Reports" "$DEVHOME/Tunes"
cat > "$DEVHOME/data/panero/krbookmarks.xml" <<XML
<!DOCTYPE xbel>
<xbel>
 <bookmark href="$DEVHOME/Work" icon="folder"><title>Work</title></bookmark>
 <folder icon="folder"><title>More</title>
  <bookmark href="file://$DEVHOME/Tunes" icon="folder"><title>My Tunes</title></bookmark>
  <bookmark href="$DEVHOME" icon="folder"><title>Home again</title></bookmark>
 </folder>
</xbel>
XML
cp "$DEVHOME/data/panero/krbookmarks.xml" "$DEVHOME/bookmarks.orig"
# a returning user who had Krusader bookmarks (pins never saved: the default list)
sed -i '/^\[Panero Pins\]/,/^$/d' "$RC"
printf '\n[Startup]\nShow menubar=true\n' >> "$RC"
start --left="$DEVHOME" --right="$DEVHOME/Work"
sleep 9
check "a returning user gets no assistant" test -z "$(win '^Welcome to Panero$')"
URLS=$(rcvalue 'Panero Pins' Urls)
echo "      pins: $URLS"
check "bookmark Work imported into Pinned" grep -q "$DEVHOME/Work" <<< "$URLS"
check "bookmark in a folder (My Tunes) imported into Pinned" grep -q "My Tunes" <<< "$(rcvalue 'Panero Pins' Labels)"
check "Home is not pinned twice" test "$(tr ',' '\n' <<< "$URLS" | grep -c "^file://$DEVHOME\$")" -le 1
check "import flag set (Bookmarks Imported=true)" test "$(rcvalue 'Panero Pins' 'Bookmarks Imported')" = true
check "bookmarks file kept unchanged" cmp -s "$DEVHOME/data/panero/krbookmarks.xml" "$DEVHOME/bookmarks.orig"
check "bookmarks backup written" test -f "$DEVHOME/data/panero/krbookmarks.xml.before-pinned"
MAIN=$(mainwin)
xdotool windowfocus --sync "$MAIN" 2>/dev/null; xdotool windowsize "$MAIN" 1500 900; sleep 1
eval "$(xdotool getwindowgeometry --shell "$MAIN" | sed 's/^/M_/')"
xdotool mousemove $((M_X+M_WIDTH*3/4)) $((M_Y+M_HEIGHT/2)) click 1; sleep 1
key ctrl+d; shot 10-ctrl-d-pinned-menu
key Escape

# ---- 3. Tools menu (menu bar shown) ------------------------------------------------------
key alt+t; shot 11-tools-menu
key Escape; key Escape

# ---- 4. Ctrl+, opens Settings; Drives & Cloud: drive buttons off, Apply ----------------
key ctrl+comma; sleep 2
waitwin '^Settings' 10
SET=$(win '^Settings')
check "Ctrl+, opens the Settings window" test -n "$SET"
shot 20-settings-appearance
if [ -n "$SET" ]; then
  xdotool windowfocus --sync "$SET" 2>/dev/null
  eval "$(xdotool getwindowgeometry --shell "$SET" | sed 's/^/S_/')"
  # a drop-down list (Appearance: Follow the desktop, Light, Dark) opens under its field
  # with readable rows (the owner's note on 0.10.0~dev.1: a tiny list of cut-off rows)
  before=$(grep -c 'ui: combo list' "$DEVHOME/run.log")
  xdotool mousemove $((S_X+510)) $((S_Y+117)) click 1; sleep 1.2; shot 20a-settings-combo-list
  check "a drop-down list opens under its field with whole rows" bash -c \
    "[ \$(grep -c 'ui: combo list' '$DEVHOME/run.log') -gt $before ] && grep 'ui: combo list' '$DEVHOME/run.log' | tail -1 \
     | awk '{ for (i = 1; i <= NF; i++) { split(\$i, kv, \"=\"); v[kv[1]] = kv[2] } }
            END { exit !(v[\"rows\"] == 3 && v[\"row\"] >= 24 && v[\"height\"] >= v[\"rows\"] * v[\"row\"] && v[\"below\"] == 1) }'"
  key Escape
  # the page tree: Appearance, Panels, Mouse & Keys, Drives & Cloud, Desktop Integration, Advanced (~20 px rows)
  xdotool mousemove $((S_X+60)) $((S_Y+28+1*20)) click 1; sleep 1; shot 20b-settings-panels
  xdotool mousemove $((S_X+60)) $((S_Y+28+2*20)) click 1; sleep 1; shot 20c-settings-mouse
  xdotool mousemove $((S_X+60)) $((S_Y+28+3*20)) click 1; sleep 1
  shot 21-settings-drives
  echo "      settings window at ${S_X},${S_Y} ${S_WIDTH}x${S_HEIGHT}"
  xdotool mousemove $((S_X+340)) $((S_Y+112)) click 1; sleep 0.8   # "Show drive buttons above each panel"
  shot 22-settings-drives-changed
  xdotool mousemove $((S_X+S_WIDTH-150)) $((S_Y+S_HEIGHT-37)) click 1; sleep 2; shot 23-settings-applied   # Apply
  # drive buttons are on by default (D-046): the click switches them off
  check "Settings > Drives & Cloud: drive buttons switched off and applied" \
    test "$(rcvalue 'Panero Appearance' 'Show Drive Buttons')" = false
  # the Activity button's look (Look, the owner's choice on 0.6.0~dev.4; the looks
  # themselves: gui-activity-button-test.sh): applied settings reach it at once
  check "applied settings reach the Activity button at once (default look C)" \
    grep -q 'ui: activity button setting look=c' "$DEVHOME/run.log"
  # Desktop Integration (D-048 F1): Panero as the default file manager, on and off again
  FM1="$DEVHOME/data/dbus-1/services/org.freedesktop.FileManager1.service"
  xdotool mousemove $((S_X+60)) $((S_Y+28+4*20)) click 1; sleep 1; shot 23b-settings-desktop
  xdotool mousemove $((S_X+340)) $((S_Y+112)) click 1; sleep 0.8   # "Open folders from other applications in Panero"
  xdotool mousemove $((S_X+S_WIDTH-150)) $((S_Y+S_HEIGHT-37)) click 1; sleep 2; shot 23c-settings-desktop-on
  check "Desktop Integration: Panero opens folders (mimeapps.list)" \
    grep -qx 'inode/directory=io.github.norbcraft.panero.desktop' "$MIMEAPPS"
  check "Desktop Integration: the user's other defaults are kept" grep -qx 'text/html=firefox.desktop' "$MIMEAPPS"
  check "Desktop Integration: the activation file is written" bash -c "head -1 '$FM1' | grep -q '^# Written by Panero'"
  check "Desktop Integration: the switch is stored" test "$(rcvalue 'Panero Integration' 'Default File Manager')" = true
  xdotool mousemove $((S_X+340)) $((S_Y+112)) click 1; sleep 0.8
  xdotool mousemove $((S_X+S_WIDTH-150)) $((S_Y+S_HEIGHT-37)) click 1; sleep 2
  check "Desktop Integration off: the folder entries are removed again" bash -c "! grep -q 'inode/directory' '$MIMEAPPS'"
  check "Desktop Integration off: the user's other defaults are kept" grep -qx 'text/html=firefox.desktop' "$MIMEAPPS"
  check "Desktop Integration off: the activation file is removed" test ! -e "$FM1"
  # Default programs (F2): Panero PDF opens PDFs since the first start; off and on again,
  # the previous program comes back
  check "Default programs: the switch is stored as on" test "$(rcvalue 'Panero Integration' 'Default Program pdf')" = true
  xdotool mousemove $((S_X+340)) $((S_Y+337)) click 1; sleep 0.8   # "Open PDFs with Panero PDF"
  xdotool mousemove $((S_X+S_WIDTH-150)) $((S_Y+S_HEIGHT-37)) click 1; sleep 2; shot 23d-settings-pdf-off
  check "Default programs off: the previous PDF program is the default again" \
    grep -qx 'application/pdf=org.gnome.Evince.desktop' "$MIMEAPPS"
  check "Default programs off: Panero PDF is no longer listed for PDFs" bash -c "! grep -q 'panero.pdf' '$MIMEAPPS'"
  check "Default programs off: the user's other defaults are kept" grep -qx 'text/html=firefox.desktop' "$MIMEAPPS"
  check "Default programs off: the switch is stored as off" test "$(rcvalue 'Panero Integration' 'Default Program pdf')" = false
  xdotool mousemove $((S_X+340)) $((S_Y+337)) click 1; sleep 0.8
  xdotool mousemove $((S_X+S_WIDTH-150)) $((S_Y+S_HEIGHT-37)) click 1; sleep 2
  check "Default programs on again: Panero PDF opens PDFs (mimeapps.list)" \
    grep -qx 'application/pdf=io.github.norbcraft.panero.pdf.desktop' "$MIMEAPPS"
  # Panero Player (Phase 27), when it is built: videos and music, off
  if ls "$STAGE"/usr/lib/*/panero/plugins/tools/panero_player.so >/dev/null 2>&1; then
    xdotool mousemove $((S_X+340)) $((S_Y+391)) click 1; sleep 0.8   # "Open videos and music with Panero Player"
    xdotool mousemove $((S_X+S_WIDTH-150)) $((S_Y+S_HEIGHT-37)) click 1; sleep 2; shot 23e-settings-player-off
    check "Default programs off: Panero Player is no longer listed" bash -c "! grep -q 'panero.player' '$MIMEAPPS'"
  fi
  # Panero Text (Phase 31), off: the text editor from before comes back
  if has_tool text; then
    xdotool mousemove $((S_X+340)) $((S_Y+445)) click 1; sleep 0.8   # "Open text files with Panero Text"
    xdotool mousemove $((S_X+S_WIDTH-150)) $((S_Y+S_HEIGHT-37)) click 1; sleep 2; shot 23f-settings-text-off
    check "Default programs off: the previous text editor is the default again" \
      grep -qx 'text/plain=org.gnome.TextEditor.desktop' "$MIMEAPPS"
    check "Default programs off: Panero Text is no longer listed" bash -c "! grep -q 'panero.text' '$MIMEAPPS'"
  fi
  xdotool mousemove $((S_X+60)) $((S_Y+28+5*20)) click 1; sleep 1; shot 24-settings-advanced
  xdotool mousemove $((S_X+70)) $((S_Y+28+8*20)) click 1; sleep 1; shot 25-settings-advanced-colors
  key Escape; sleep 1
fi
check "the Settings window closes" test -z "$(win '^Settings')"

# ---- 5. the gear: Quick Settings popup, "All Settings..." opens Settings at Appearance ----
MAIN=$(mainwin)
# the first start now opens the window at its default size (FS-1): keep it on the test screen
xdotool windowsize "$MAIN" 1200 760 windowmove "$MAIN" 0 0; sleep 1
eval "$(xdotool getwindowgeometry --shell "$MAIN" | sed 's/^/M_/')"
xdotool windowfocus --sync "$MAIN" 2>/dev/null
xdotool mousemove $((M_X+M_WIDTH-26)) $((M_Y+50)) click 1; sleep 1.5   # gear (menu bar shown: last button, 2nd row)
shot 30-quick-settings
key alt+a; sleep 2.5
check "Quick Settings > All Settings... opens the Settings window" waitwin '^Settings' 6
shot 31-all-settings-appearance
key Escape; sleep 1

# ---- 6. Mount Manager stays on Alt+/ although it left the menus ---------------------------
xdotool mousemove $((M_X+M_WIDTH*3/4)) $((M_Y+M_HEIGHT/2)) click 1; sleep 1
key alt+slash; sleep 2; shot 40-mount-manager
check "Alt+/ still opens the Mount Manager" waitwin 'Mount' 6
key Escape
stop

echo "passed $PASS, failed $FAIL (screenshots: $SHOTS)"
[[ $FAIL == 0 ]]
