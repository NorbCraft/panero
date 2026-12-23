#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test (Xvfb, temporary HOME/XDG, D-024): What's New after an update
# (and not again at the next start), F1 keyboard shortcut overview with its
# filter (no "ambiguous shortcut"), the Help menu, What's New from the menu,
# Report a Problem (Copy, Open the Issue Page through a stand-in xdg-open),
# settings export -> change a setting -> import -> restart -> setting
# restored (backup *.before-import, cloud configuration never exported).
# Light and dark screenshots go to build/help-shots.
#
#   dev/scripts/gui-help-test.sh   (after a staged build: DESTDIR=build/stage ninja -C build install)
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
export PANERO_DEV_HOME="$ROOT/build/dev-help"
DEVHOME="$PANERO_DEV_HOME"
SHOTS="$ROOT/build/help-shots"
STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
RC="$DEVHOME/config/panerorc"
VERSION=$(sed -n 's/^set(VERSION "\(.*\)")/\1/p' "$ROOT/CMakeLists.txt")
PASS=0; FAIL=0
check() { local name="$1"; shift
  if "$@"; then echo "PASS  $name"; PASS=$((PASS+1)); else echo "FAIL  $name"; FAIL=$((FAIL+1)); fi; }
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }
key() { xdotool key --clearmodifiers "$@"; sleep 0.7; }
win() { xdotool search --onlyvisible --name "$1" 2>/dev/null | tail -1; }
waitwin() { local i; for i in $(seq 1 $((${2:-20} * 2))); do [ -n "$(win "$1")" ] && return 0; sleep 0.5; done; return 1; }
gonewin() { local i; for i in $(seq 1 $((${2:-10} * 2))); do [ -z "$(win "$1")" ] && return 0; sleep 0.5; done; return 1; }
focus() { local w; w=$(win "$1"); [ -n "$w" ] && xdotool windowfocus --sync "$w" 2>/dev/null; sleep 0.3; }
rcvalue() { # file group key
  awk -v g="[$2]" -v k="$3" '$0==g{f=1;next} /^\[/{f=0} f && index($0,k"=")==1{print substr($0,length(k)+2)}' "$1"; }
mainwin() { local w best=0 main=""
  for w in $(xdotool search --onlyvisible --class panero 2>/dev/null); do
    eval "$(xdotool getwindowgeometry --shell "$w" | sed 's/^/W_/')"
    if [ $((W_WIDTH*W_HEIGHT)) -gt $best ]; then best=$((W_WIDTH*W_HEIGHT)); main=$w; fi
  done; echo "$main"; }
waitmain() { local i; for i in $(seq 1 60); do
    [ -n "$(mainwin)" ] && [ "$(xdotool getwindowname "$(mainwin)" 2>/dev/null)" != "" ] && { sleep 2; return 0; }
    sleep 0.5; done; return 1; }
focusmain() { local m; m=$(mainwin); eval "$(xdotool getwindowgeometry --shell "$m" | sed 's/^/M_/')"
  xdotool windowfocus --sync "$m" 2>/dev/null; xdotool mousemove $((M_X+M_WIDTH*3/4)) $((M_Y+M_HEIGHT/2)) click 1; sleep 0.8; }
panero_pids() {
  local pid
  for pid in $(pgrep -x panero); do
    if grep -zqxF "XDG_RUNTIME_DIR=$RUNTIME" "/proc/$pid/environ" 2>/dev/null; then
      echo "$pid"
    fi
  done
}
wait_panero_restart() {
  local i pid
  for i in $(seq 1 60); do
    for pid in $(panero_pids); do
      [ "$pid" != "$1" ] && return 0
    done
    sleep 0.5
  done
  return 1
}

# ---- a returning user who last saw an older version --------------------------------------
"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
rm -rf "$SHOTS"; mkdir -p "$SHOTS" "$DEVHOME"/{data,cache,bin,Files}
sed -i "s/^Last Version Seen=.*/Last Version Seen=0.0.9/" "$RC"
printf '\n[Startup]\nShow menubar=true\n\n[Look&Feel]\nShow Hidden=false\n\n[Panero Appearance]\nTheme=1\n' >> "$RC"
# a cloud drive with a "key": must never be exported
mkdir -p "$DEVHOME/config/panero/cloud"; chmod 700 "$DEVHOME/config/panero/cloud"
printf '[TestDrive]\ntype = alias\ntoken = secret-do-not-export\n' > "$DEVHOME/config/panero/cloud/rclone.conf"
mkdir -p "$DEVHOME/data/panero"
printf '<!DOCTYPE xbel>\n<xbel>\n <bookmark href="%s/Files"><title>Help test</title></bookmark>\n</xbel>\n' "$DEVHOME" \
  > "$DEVHOME/data/panero/krbookmarks.xml"
# "Open the Issue Page" goes through xdg-open: a stand-in records the address
printf '#!/bin/sh\necho "$@" >> "%s/opened-urls"\n' "$DEVHOME" > "$DEVHOME/bin/xdg-open"; chmod +x "$DEVHOME/bin/xdg-open"

LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
# a short runtime folder: KIO's sockets do not fit below a long checkout path
RUNTIME=$(mktemp -d "${TMPDIR:-/tmp}/panero-help.XXXXXX")
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$RUNTIME" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 \
       PATH="$DEVHOME/bin:$PATH"
unset WAYLAND_DISPLAY PANERO_NO_FIRST_START_ASSISTANT PANERO_NO_WHATS_NEW XDG_CURRENT_DESKTOP QT_QPA_PLATFORMTHEME
# a private session bus that outlives a Panero restart (dbus-run-session would end with the first Panero)
dbus-daemon --session --fork --address="unix:path=$RUNTIME/bus" --print-pid=3 3>"$DEVHOME/dbus.pid" >/dev/null
export DBUS_SESSION_BUS_ADDRESS="unix:path=$RUNTIME/bus"
Xvfb -displayfd 3 -screen 0 1600x1000x24 -nolisten tcp 3>"$DEVHOME/display" >/dev/null 2>&1 & XPID=$!
for i in $(seq 1 20); do [ -s "$DEVHOME/display" ] && break; sleep 0.3; done
export DISPLAY=":$(cat "$DEVHOME/display")"; echo "display $DISPLAY, version $VERSION"
LOG="$DEVHOME/run.log"; : > "$LOG"
start() { "$STAGE/usr/bin/panero" "$@" >>"$LOG" 2>&1 & }
# The import restarts Panero with a new PID and inherits this test's runtime folder.
stop() {
  local pid
  for pid in $(panero_pids); do kill "$pid" 2>/dev/null; done
  sleep 2
  for pid in $(panero_pids); do kill -9 "$pid" 2>/dev/null; done
}
# helpers started on the private bus (gvfs) end with it; their FUSE mount is unmounted first
cleanup() { stop; kill "$XPID" 2>/dev/null; [ -s "$DEVHOME/dbus.pid" ] && kill "$(cat "$DEVHOME/dbus.pid")" 2>/dev/null
            sleep 1; fusermount -u "$RUNTIME/gvfs" 2>/dev/null || fusermount -uz "$RUNTIME/gvfs" 2>/dev/null
            rm -rf "$RUNTIME" 2>/dev/null || true; }
test_on_exit cleanup

# ---- 1. What's New once after an update ------------------------------------------------------
start --left="$DEVHOME/Files" --right="$DEVHOME"
waitmain
check "What's New opens after an update (last seen 0.0.9)" waitwin "^What's New in Panero$" 10
sleep 1; shot 01-whats-new-after-update-light
check "the version is remembered (Last Version Seen=$VERSION)" test "$(rcvalue "$RC" Panero 'Last Version Seen')" = "$VERSION"
focus "^What's New in Panero$"; key Escape
check "What's New closes" gonewin "^What's New in Panero$"

# ---- 2. F1: the keyboard shortcut overview ----------------------------------------------------
focusmain
key F1
check "F1 opens the keyboard shortcut overview" waitwin '^Keyboard Shortcuts$' 6
sleep 0.5; shot 02-shortcuts-light
focus '^Keyboard Shortcuts$'
xdotool type --delay 60 "copy"; sleep 1; shot 03-shortcuts-filter-copy-light
key ctrl+a; xdotool type --delay 60 "ctrl+t"; sleep 1; shot 04-shortcuts-filter-ctrl-t-light
key Escape
check "the overview closes with Escape" gonewin '^Keyboard Shortcuts$'
focusmain; key F1; waitwin '^Keyboard Shortcuts$' 6; focus '^Keyboard Shortcuts$'
key alt+h                                            # Change Shortcuts...
check "Change Shortcuts... opens the shortcut editor" waitwin 'Configure Keyboard Shortcuts' 8
check "... and the overview closed" gonewin '^Keyboard Shortcuts$'
sleep 0.5; shot 04b-shortcut-editor-light
focus 'Configure Keyboard Shortcuts'; key Escape
check "the shortcut editor closes" gonewin 'Configure Keyboard Shortcuts'
check "no ambiguous shortcut in the log" bash -c "! grep -qi 'ambiguous' '$LOG'"
grep -i 'ambiguous' "$LOG" | head -3

# ---- 3. Help menu, What's New from the menu ----------------------------------------------------
focusmain
key alt+h; sleep 0.5; shot 05-help-menu-light
key w
check "Help > What's New opens the notes" waitwin "^What's New in Panero$" 6
sleep 0.5; shot 06-whats-new-from-help-light
focus "^What's New in Panero$"; key Escape; gonewin "^What's New in Panero$"

# ---- 4. Report a Problem -----------------------------------------------------------------------
focusmain
key alt+h; key r
check "Help > Report a Problem opens" waitwin '^Report a Problem$' 6
focus '^Report a Problem$'
key alt+p; shot 07-report-problem-copied-light
key alt+o; sleep 2
check "Open the Issue Page opens the issue form in the browser" grep -q "https://github.com/NorbCraft/panero/issues/new" "$DEVHOME/opened-urls"
check "nothing else was opened" test "$(wc -l < "$DEVHOME/opened-urls" 2>/dev/null)" = 1
focus '^Report a Problem$'; key Escape
check "Report a Problem closes" gonewin '^Report a Problem$'

# ---- 5. export -----------------------------------------------------------------------------------
EXPORT="$DEVHOME/Files/panero-settings-test.tar.gz"
focusmain
key alt+s; key x
check "Settings > Export Settings opens" waitwin '^Export Settings$' 6
sleep 0.5; shot 08-export-light
focus '^Export Settings$'; key Return; sleep 2      # Export... -> file dialog
focus '^Export Settings$'; key ctrl+a; xdotool type --delay 30 "$EXPORT"; sleep 0.5; key Return
check "the export is confirmed" waitwin '^Settings Exported$' 10
"$ROOT/dev/scripts/xfocus-top.sh" "Settings Exported"
key alt+o
check "the export confirmation closes" gonewin '^Settings Exported$'
check "the export file exists" test -s "$EXPORT"
LIST=$(tar tzf "$EXPORT" 2>/dev/null | tr '\n' ' ')
echo "      export: $LIST"
check "the export has panerorc, bookmarks and the manifest" \
  bash -c "grep -q 'config/panerorc' <<< '$LIST' && grep -q 'data/panero/krbookmarks.xml' <<< '$LIST' && grep -q 'PANERO-SETTINGS.txt' <<< '$LIST'"
check "the cloud configuration and its key are not exported" \
  bash -c "! tar xzOf '$EXPORT' | grep -q 'secret-do-not-export' && ! grep -q cloud <<< '$LIST'"
check "the exported settings have Show Hidden=false" bash -c "tar xzOf '$EXPORT' config/panerorc | grep -q '^Show Hidden=false'"

# ---- 6. change a setting, import, restart ------------------------------------------------------------
focusmain
key alt+period; sleep 1                              # Show Hidden Files on (saved again on quit)
echo "      Show Hidden after the change: $(rcvalue "$RC" 'Look&Feel' 'Show Hidden')"
OLDPID=$(panero_pids | head -1)
key alt+s; key i
check "Settings > Import Settings asks for the file" waitwin '^Import Settings$' 6
sleep 1; focus '^Import Settings$'; key ctrl+a; xdotool type --delay 30 "$EXPORT"; sleep 0.5; key Return
sleep 2
check "the import shows what will be replaced" waitwin '^Import Settings$' 6
shot 09-import-confirm-light
focus '^Import Settings$'; key Return                # Restart and Import
check "Panero closes for the import" bash -c '
  [ -n "$1" ] || exit 1
  for i in $(seq 1 40); do
    kill -0 "$1" 2>/dev/null || exit 0
    sleep 0.5
  done
  exit 1' bash "$OLDPID"
check "Panero starts again with a new PID" wait_panero_restart "$OLDPID"
waitmain
check "the import result is shown" waitwin '^Settings Imported$' 10
sleep 0.5; shot 10-import-result-light
echo "      new Panero: $(panero_pids) (before: $OLDPID)"
check "the imported setting is back (Show Hidden=false)" test "$(rcvalue "$RC" 'Look&Feel' 'Show Hidden')" = false
check "the settings at quit were kept as panerorc.before-import (Show Hidden=true)" \
  test "$(rcvalue "$RC.before-import" 'Look&Feel' 'Show Hidden')" = true
check "bookmarks backup written" test -f "$DEVHOME/data/panero/krbookmarks.xml.before-import"
check "the staged files were removed" test ! -e "$DEVHOME/cache/panero/settings-import"
check "the cloud configuration was not touched" grep -q 'secret-do-not-export' "$DEVHOME/config/panero/cloud/rclone.conf"
check "no What's New right after an import" test -z "$(win "^What's New in Panero$")"
focus '^Settings Imported$'; key Return
stop

# ---- 7. the next start: no What's New again ---------------------------------------------------------------
start --left="$DEVHOME/Files" --right="$DEVHOME"
waitmain; sleep 3
check "no What's New at the next start" test -z "$(win "^What's New in Panero$")"
stop

# ---- 8. dark screenshots -----------------------------------------------------------------------------------
sed -i 's/^Theme=1$/Theme=2/' "$RC"
start --left="$DEVHOME/Files" --right="$DEVHOME"
waitmain
focusmain; key F1; waitwin '^Keyboard Shortcuts$' 6; sleep 0.5; shot 11-shortcuts-dark
focus '^Keyboard Shortcuts$'; xdotool type --delay 60 "tab"; sleep 1; shot 12-shortcuts-filter-tab-dark; key Escape
focusmain; key alt+h; sleep 0.5; shot 13-help-menu-dark; key w
waitwin "^What's New in Panero$" 6; sleep 0.5; shot 14-whats-new-dark
focus "^What's New in Panero$"; key Escape
focusmain; key alt+h; key r; waitwin '^Report a Problem$' 6; sleep 0.5; shot 15-report-problem-dark
focus '^Report a Problem$'; key Escape
focusmain; key alt+s; key x; waitwin '^Export Settings$' 6; sleep 0.5; shot 16-export-dark
focus '^Export Settings$'; key Escape
check "dark pass: no ambiguous shortcut in the log" bash -c "! grep -qi 'ambiguous' '$LOG'"
stop

echo "passed $PASS, failed $FAIL (screenshots: $SHOTS)"
[[ $FAIL == 0 ]]
