#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test of other programs' Open and Save dialogs (FM-8, D-057 FM8), under Xvfb
# in a private D-Bus session with a throwaway HOME. The test starts its own
# panero-portal (the staged one), GTK's portal backend (the fallback) and the
# desktop portal itself, and stops only those (by PID). The real portal, the
# owner's portals.conf and the owner's session are never used.
#
#   A  Panero's chooser answers OpenFile, SaveFile and SaveFiles; Esc cancels;
#      the program's Close closes it; Replace is asked for an existing file.
#   B  Faults: no chooser program, a chooser that never shows a window (5 s),
#      a chooser killed while open, no fallback at all; GTK's dialog takes over.
#   C  The switch in Settings › Desktop Integration writes the user's
#      portals.conf and offers to restart the desktop portal (a stand-in for
#      systemd on the test's bus writes down the request), the desktop portal
#      then uses Panero's chooser, and the switch off gives the file back as
#      it was (the restart refused: at the next sign-in).
#
# Needs: Xvfb, xdotool, gdbus, ImageMagick (import), xdg-desktop-portal and
# xdg-desktop-portal-gtk. Run after `DESTDIR=$PWD/stage cmake --install .` in build/.

set -u
source "$(dirname "${BASH_SOURCE[0]}")/lib/tool-window-test.sh"

tw_setup portal
# an early stop (a failed step, Ctrl+C) still stops what the test started
cleanup() { local i; for ((i = ${#TW_PIDS[@]} - 1; i >= 0; i--)); do kill "${TW_PIDS[$i]}" 2>/dev/null; done; }
test_on_exit cleanup
export PANERO_UI_TRACE=1 XDG_CURRENT_DESKTOP=GNOME
PORTAL_BIN=$(find "$TW_STAGE/usr/lib" -name panero-portal -type f | head -1)
FRONTEND=/usr/libexec/xdg-desktop-portal
GTK_BACKEND=/usr/libexec/xdg-desktop-portal-gtk
for need in "$PORTAL_BIN" "$FRONTEND" "$GTK_BACKEND"; do
  [ -x "$need" ] || { echo "missing: $need"; exit 2; }
done

# the user's folders, and their own portals.conf (GTK only: GNOME's backend is never started here)
DOCS="$TW_HOME/Docs"; OUT="$TW_HOME/Out"
rm -rf "${DOCS:?}" "${OUT:?}"; mkdir -p "$DOCS/Sub" "$OUT"
printf 'a\n' > "$DOCS/a.txt"; printf 'c\n' > "$DOCS/c d.txt"
convert -size 8x8 xc:red "$DOCS/b.png" 2>/dev/null || printf 'png' > "$DOCS/b.png"
# the sidebar's pinned folders: the chooser's places (owner, p30-dev1 Q8)
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Pins" --key Urls "file://$OUT,file://$DOCS"
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Pins" --key Labels "Outbox,My Docs"
CONF="$XDG_CONFIG_HOME/xdg-desktop-portal/gnome-portals.conf"
mkdir -p "$(dirname "$CONF")"
printf '[preferred]\ndefault=gtk;\n' > "$CONF"
cp "$CONF" "$TW_HOME/portals-conf.orig"
# the installed backends, as the package puts them (panero.portal from the stage, GTK's from the system)
export XDG_DESKTOP_PORTAL_DIR="$TW_HOME/portals"
mkdir -p "$XDG_DESKTOP_PORTAL_DIR"
cp "$TW_STAGE/usr/share/xdg-desktop-portal/portals/panero.portal" /usr/share/xdg-desktop-portal/portals/gtk.portal "$XDG_DESKTOP_PORTAL_DIR/"

PLOG=""
start_portal() { # [chooser program]
  stop_portal
  PLOG="$TW_HOME/portal-$(( ${#TW_PIDS[@]} )).log"
  if [ -n "${1:-}" ]; then
    PANERO_PORTAL_CHOOSER="$1" "$PORTAL_BIN" >"$PLOG" 2>&1 &
  else
    "$PORTAL_BIN" >"$PLOG" 2>&1 &
  fi
  PORTAL_PID=$!
  TW_PIDS+=("$PORTAL_PID")
  wait_log "ui: portal ready" 10
}
stop_portal() {
  if [ -n "${PORTAL_PID:-}" ] && tw_alive "$PORTAL_PID"; then kill "$PORTAL_PID"; tw_wait_exit "$PORTAL_PID" 5; fi
  PORTAL_PID=""
}
wait_log() { # pattern seconds: in the portal's log
  local i
  for ((i = 0; i < ${2:-10} * 4; i++)); do grep -q -- "$1" "$PLOG" 2>/dev/null && return 0; sleep 0.25; done
  return 1
}
wait_file() { # file pattern seconds
  local i
  for ((i = 0; i < ${3:-10} * 4; i++)); do grep -q -- "$2" "$1" 2>/dev/null && return 0; sleep 0.25; done
  return 1
}
N=0
call() { # method title options [handle]: the impl call in the background, its answer in $ANSWER
  N=$((N + 1))
  ANSWER="$TW_HOME/answer-$N.txt"
  local handle="${4:-/org/freedesktop/portal/desktop/request/1_1/t$N}"
  gdbus call --session --timeout 120 --dest org.freedesktop.impl.portal.desktop.panero \
    --object-path /org/freedesktop/portal/desktop --method "org.freedesktop.impl.portal.FileChooser.$1" \
    "$handle" "test.app" "" "$2" "$3" >"$ANSWER" 2>&1 &
  CALL_PID=$!
  TW_PIDS+=("$CALL_PID")
}
window() { tw_wait_window "^$1\$" "${2:-10}"; }
k() { xdotool key --clearmodifiers "$@"; sleep 0.4; }
focus() { xdotool windowfocus --sync "$1" 2>/dev/null; xdotool windowraise "$1" 2>/dev/null; sleep 0.4; }
type_path() { k ctrl+l; xdotool type --delay 20 "$1"; sleep 0.3; k Return; }
gone() { tw_gone "^$1\$" "${2:-5}"; }
bytes() { printf "<b'%s'>" "$1"; }

# ======================================================================= A: Panero's chooser
start_portal
tw_check "panero-portal takes its name on the bus" grep -q "ui: portal ready fallback=gtk" "$PLOG"

call OpenFile "Open a Test File" "{'current_folder': $(bytes "$DOCS")}"
W=$(window "Open a Test File")
tw_check "OpenFile: Panero's chooser opens with the program's title" test -n "$W"
tw_check "… in the folder the program gives" wait_log "ui: chooser open title=Open a Test File folder=$DOCS" 5
tw_check "… its places: the sidebar's pinned folders" wait_log "ui: chooser places Outbox|My Docs" 5
tw_check "… and says it is shown (the 5-second guard stops)" wait_log "ui: portal shown 1" 5
tw_shot 01-open "$W"
focus "$W"; type_path "a.txt"
tw_check "OpenFile: the file chosen is the answer" wait_file "$ANSWER" "(uint32 0, {'uris': <\['file://$DOCS/a.txt'\]>, 'writable': <true>})" 10
tw_check "… and the chooser's window closes" gone "Open a Test File"

call OpenFile "Pick an Image" "{'filters': <[('Text', [(uint32 0, '*.txt')]), ('Images', [(uint32 1, 'image/png')])]>, 'current_filter': <('Images', [(uint32 1, 'image/png')])>, 'current_folder': $(bytes "$DOCS"), 'accept_label': <'_Upload'>}"
W=$(window "Pick an Image")
tw_check "a choice of filters: the current one shows only its files" wait_log "ui: chooser listed 2: Sub|b.png" 8
tw_shot 02-filters "$W"
focus "$W"; type_path "b.png"
tw_check "… the answer has the file and the filter chosen" wait_file "$ANSWER" "'current_filter': <('Images', \[(uint32 1, 'image/png')\])>" 10
tw_check "… with its URI" grep -q "file://$DOCS/b.png" "$ANSWER"

call OpenFile "Choose a Folder" "{'directory': <true>, 'current_folder': $(bytes "$DOCS")}"
W=$(window "Choose a Folder")
focus "$W"; k ctrl+Return
tw_check "OpenFile for a folder: Ctrl+Enter takes the folder shown" wait_file "$ANSWER" "'uris': <\['file://$DOCS'\]>" 10

call SaveFile "Save the Report" "{'current_name': <'report.txt'>, 'current_folder': $(bytes "$DOCS")}"
W=$(window "Save the Report")
tw_check "SaveFile: the chooser opens with the name to save" wait_log "ui: chooser open title=Save the Report" 8
tw_shot 03-save "$W"
focus "$W"; k Return
tw_check "SaveFile: Enter saves under the proposed name" wait_file "$ANSWER" "(uint32 0, {'uris': <\['file://$DOCS/report.txt'\]>})" 10

call SaveFile "Save Again" "{'current_name': <'a.txt'>, 'current_folder': $(bytes "$DOCS")}"
W=$(window "Save Again")
focus "$W"; k Return
tw_check "SaveFile on an existing file: Replace is asked" wait_log 'ui: chooser replace asked a.txt' 8
sleep 0.5; tw_shot 04-replace
k Return
tw_check "… Enter keeps the file (Cancel is the default)" wait_log 'ui: chooser replace no' 5
tw_check "… and the chooser stays open" test -n "$(window "Save Again" 2)"
focus "$(window "Save Again" 2)"; k Escape
tw_check "Esc cancels: response 1" wait_file "$ANSWER" "(uint32 1, @a{sv} {})" 10

call SaveFiles "Save Two Files" "{'files': <[b'one.txt', b'two.txt']>, 'current_folder': $(bytes "$OUT")}"
W=$(window "Save Two Files")
focus "$W"; k Return
tw_check "SaveFiles: the files' names in the folder chosen" \
  wait_file "$ANSWER" "'uris': <\['file://$OUT/one.txt', 'file://$OUT/two.txt'\]>" 10

call SaveFiles "Save Over" "{'files': <[b'a.txt']>, 'current_folder': $(bytes "$DOCS")}"
W=$(window "Save Over")
focus "$W"; k ctrl+Return
tw_check "SaveFiles over an existing file: Replace is asked" bash -c "sleep 1.5; grep -q 'ui: popup tone=warning heading=\"Replace “a.txt”?\"' '$PLOG'"
k Return
tw_check "… Cancel gives the chooser back" bash -c "sleep 1; [ \$(grep -c 'ui: chooser open title=Save Over' '$PLOG') -ge 2 ]"
focus "$(window "Save Over" 2)"; k Escape
tw_check "… and Esc cancels" wait_file "$ANSWER" "(uint32 1, @a{sv} {})" 10

HANDLE=/org/freedesktop/portal/desktop/request/1_1/closeme
call OpenFile "Closed by the Program" "{}" "$HANDLE"
W=$(window "Closed by the Program")
tw_check "the program's Close: the chooser is open first" test -n "$W"
gdbus call --session --dest org.freedesktop.impl.portal.desktop.panero --object-path "$HANDLE" \
  --method org.freedesktop.impl.portal.Request.Close >/dev/null 2>&1
tw_check "… Close ends the request (response 2)" wait_file "$ANSWER" "(uint32 2, @a{sv} {})" 10
tw_check "… and the chooser's window is gone" gone "Closed by the Program"

call OpenFile "Portal Stops" "{}"
W=$(window "Portal Stops")
stop_portal
tw_check "panero-portal stopped while its chooser is open: the chooser closes too" gone "Portal Stops" 4

# ======================================================================= B: faults, GTK's dialog takes over
"$GTK_BACKEND" -r >"$TW_HOME/gtk-backend.log" 2>&1 &
GTK_PID=$!; TW_PIDS+=("$GTK_PID"); sleep 2
tw_check "GTK's portal backend runs (the fallback)" tw_alive "$GTK_PID"

start_portal "$TW_HOME/no-such-chooser"
call OpenFile "Fallback Missing" "{}"
tw_check "no chooser program: handed to GTK at once" wait_log "ui: portal fallback 1 reason=missing to=gtk" 5
W=$(window "Fallback Missing" 10)
tw_check "… GTK's dialog shows the program's request" test -n "$W"
tw_shot 10-fallback-gtk "$W"
focus "$W"; k Escape
# GTK answers Esc with 2 (closed), and its own keys
tw_check "… and its answer is passed on" wait_file "$ANSWER" "(uint32 2, {'uris': <@as \[\]>" 10
tw_check "… (traced as GTK's)" wait_log "ui: portal answered 1 by=gtk response=2" 5

printf '#!/bin/sh\nexec sleep 60\n' > "$TW_HOME/hang-chooser.sh"; chmod +x "$TW_HOME/hang-chooser.sh"
start_portal "$TW_HOME/hang-chooser.sh"
START=$(date +%s.%N)
call SaveFile "Fallback Timeout" "{'current_name': <'x.txt'>}"
tw_check "a chooser that never shows a window: GTK's dialog after 5 s" wait_log "ui: portal fallback 1 reason=timeout to=gtk" 9
ELAPSED=$(awk -v a="$START" -v b="$(date +%s.%N)" 'BEGIN { printf "%.1f", b - a }')
tw_check "… not before 5 s, not much later ($ELAPSED s)" awk -v e="$ELAPSED" 'BEGIN { exit !(e >= 4.9 && e < 7) }'
HANG=$(sed -n 's/.*ui: portal chooser 1 pid=\([0-9]*\).*/\1/p' "$PLOG" | head -1)
tw_check "… and the hanging chooser is stopped" bash -c "[ -n '$HANG' ] && ! kill -0 '$HANG' 2>/dev/null"
W=$(window "Fallback Timeout" 10)
focus "$W"; k Escape
tw_check "… GTK's answer is passed on" wait_file "$ANSWER" "(uint32 2, {'uris': <@as \[\]>" 10

start_portal
call OpenFile "Fallback Killed" "{}"
W=$(window "Fallback Killed")
wait_log "ui: portal shown 1" 5
KILLED=$(sed -n 's/.*ui: portal chooser 1 pid=\([0-9]*\).*/\1/p' "$PLOG" | head -1)
[ -n "$KILLED" ] && kill -9 "$KILLED"   # the chooser this test started (through panero-portal)
tw_check "a chooser that dies while open: GTK's dialog takes over" wait_log "ui: portal fallback 1 reason=crash to=gtk" 5
W=$(window "Fallback Killed" 10)
tw_check "… with the same request" test -n "$W"
focus "$W"; k Escape
tw_check "… and the program gets GTK's answer" wait_file "$ANSWER" "(uint32 2, {'uris': <@as \[\]>" 10

printf '[preferred]\ndefault=nothing-here;\n' > "$CONF"
start_portal "$TW_HOME/no-such-chooser"
call OpenFile "No Fallback" "{}"
tw_check "no fallback installed: the request ends (response 2), nothing hangs" wait_file "$ANSWER" "(uint32 2, @a{sv} {})" 10
tw_check "… after trying the configured one" wait_log "fallback 1 nothing-here failed: org.freedesktop.DBus.Error.ServiceUnknown" 2
cp "$TW_HOME/portals-conf.orig" "$CONF"

# ======================================================================= C: the switch and the desktop portal
start_portal
# systemd on the test's own bus: only writes down the restarts asked for
RESTARTS="$TW_HOME/restarts.txt"; : > "$RESTARTS"
python3 -I "$TW_ROOT/dev/scripts/lib/fake-systemd-manager.py" "$RESTARTS" >"$TW_HOME/fake-systemd.log" 2>&1 &
TW_PIDS+=("$!")
tw_start --left="$DOCS" --right="$OUT"
MAIN=$(tw_main_window 40)
tw_check "Panero's window opens" test -n "$MAIN"
SET=""
for _ in 1 2 3; do   # the window's actions may come a moment after the window: once more if nothing opened
  gdbus call --session --dest io.github.norbcraft.panero --object-path /panero/MainWindow_1 \
    --timeout 3 --method org.kde.KMainWindow.activateAction konfigurator >"$TW_HOME/settings-call.txt" 2>&1   # Settings is modal: no answer
  SET=$(tw_wait_window '^Settings' 6)
  [ -n "$SET" ] && break
done
tw_check "Settings opens" test -n "$SET"
[ -n "$SET" ] || { tw_shot 19-no-settings; tw_finish; exit 1; }
sleep 2; focus "$SET"   # the window's pages are ready a moment after it shows
eval "$(xdotool getwindowgeometry --shell "$SET" | sed 's/^/S_/')"
at() { xdotool mousemove --window "$SET" "$1" "$2" click 1; sleep "${3:-0.8}"; }
at 60 $((28 + 4 * 20)) 1.5   # Desktop Integration
tw_shot 20-settings-desktop-screen
tw_shot 20-settings-desktop "$SET"
# the switch's place from Settings' trace (it moves when other groups add rows)
SWITCH_AT=$(for _ in $(seq 1 20); do grep -o 'ui: settings portal switch at [0-9]*,[0-9]*' "$TW_LOG" | tail -1 && break; sleep 0.25; done | grep -o '[0-9]*,[0-9]*')
tw_check "Settings says where the dialogs switch is" test -n "$SWITCH_AT"
xdotool mousemove "${SWITCH_AT%,*}" "${SWITCH_AT#*,}" click 1; sleep 0.8   # "Show Panero's dialog when other applications …"
at $((S_WIDTH - 150)) $((S_HEIGHT - 37)) 2   # Apply
tw_check "the switch on: Panero is first for the dialogs" wait_file "$TW_LOG" "ui: portal switch on=1 error=$" 5
tw_check "… Panero offers to restart the desktop portal (owner, p30-dev1 X9)" \
  wait_file "$TW_LOG" "ui: popup tone=question heading=\"Show Panero's dialog from now on?\" buttons=\[At the Next Sign-In|Restart the Portal Now\*\]" 5
sleep 0.5; tw_shot 21-restart-question
k Return
tw_check "… Restart the Portal Now asks systemd to restart xdg-desktop-portal" \
  wait_file "$RESTARTS" "^RestartUnit xdg-desktop-portal.service replace$" 5
tw_check "… which it does (no error shown)" wait_file "$TW_LOG" "ui: portal restart error=none" 5
tw_shot 21-settings-dialogs-on "$SET"
tw_check "… in the user's own portals.conf, the rest kept" \
  bash -c "grep -qx 'org.freedesktop.impl.portal.FileChooser=panero;' '$CONF' && grep -qx 'default=gtk;' '$CONF'"

# the real lookup (no test folder): the desktop portal reads the user's file first
env -u XDG_DESKTOP_PORTAL_DIR "$FRONTEND" -r -v >"$TW_HOME/frontend-real.log" 2>&1 &
FRONT_PID=$!; TW_PIDS+=("$FRONT_PID"); sleep 2
tw_check "the desktop portal reads the user's portals.conf the switch wrote" \
  grep -qF "Using portal configuration file '$CONF' for desktop 'gnome'" "$TW_HOME/frontend-real.log"
kill "$FRONT_PID"; tw_wait_exit "$FRONT_PID" 5
# the routing (a test folder of backends, which 1.18 also takes the configuration from)
cp "$CONF" "$XDG_DESKTOP_PORTAL_DIR/gnome-portals.conf"
"$FRONTEND" -r -v >"$TW_HOME/frontend.log" 2>&1 &
FRONT_PID=$!; TW_PIDS+=("$FRONT_PID"); sleep 2
tw_check "… and gives the dialogs to Panero" grep -q "Using panero.portal for org.freedesktop.impl.portal.FileChooser" "$TW_HOME/frontend.log"
# a program that stays on the bus until its answer comes (the portal closes the requests of one that left)
python3 -I "$TW_ROOT/dev/scripts/lib/portal-client.py" OpenFile "Through the Portal" "{'current_folder': $(bytes "$DOCS")}" 60 \
  >"$TW_HOME/frontend-call.txt" 2>&1 &
TW_PIDS+=("$!")
W=$(window "Through the Portal")
tw_check "a program's Open dialog through the desktop portal is Panero's" \
  bash -c "[ -n '$W' ] && grep -q 'ui: portal request [0-9]* method=OpenFile app=.* title=Through the Portal' '$PLOG'"
tw_shot 22-through-portal "$W"
focus "$W"; type_path "c d.txt"
tw_check "… and the program gets the file chosen" wait_file "$TW_HOME/frontend-call.txt" "(uint32 0, {'uris': <\['file://$DOCS/c%20d.txt'\]>" 10

focus "$SET"
xdotool mousemove "${SWITCH_AT%,*}" "${SWITCH_AT#*,}" click 1; sleep 0.8   # the switch off again
at $((S_WIDTH - 150)) $((S_HEIGHT - 37)) 2
tw_check "the switch off: the user's portals.conf is as it was" cmp -s "$CONF" "$TW_HOME/portals-conf.orig"
tw_check "… the restart is offered again" \
  wait_file "$TW_LOG" "ui: popup tone=question heading=\"Show the desktop's dialog again from now on?\"" 5
sleep 0.4; k Escape
tw_check "… Esc: at the next sign-in, nothing restarted" \
  bash -c "grep -q 'ui: portal restart asked now=0' '$TW_LOG' && [ \$(wc -l < '$RESTARTS') -eq 1 ]"

# a session that ends takes its panero-portal with it (review 4-11)
exec 3< <(exec dbus-daemon --session --nofork --print-address)
OTHER_BUS=$!; TW_PIDS+=("$OTHER_BUS")
read -r -t 5 OTHER_ADDRESS <&3
DBUS_SESSION_BUS_ADDRESS="$OTHER_ADDRESS" "$PORTAL_BIN" > "$TW_HOME/portal-other.log" 2>&1 &
OTHER_PORTAL=$!; TW_PIDS+=("$OTHER_PORTAL")
wait_file "$TW_HOME/portal-other.log" "ui: portal ready" 5
kill "$OTHER_BUS"
tw_check "panero-portal ends when its session's bus is gone" tw_wait_exit "$OTHER_PORTAL" 4
exec 3<&-

# nothing else of the test's is left running (helpers its private bus may have started)
STRAYS=""
for pid in $(pgrep -u "$(id -u)" 2>/dev/null); do
  { tr '\0' '\n' < "/proc/$pid/environ"; } 2>/dev/null | grep -qx "HOME=$TW_HOME" || continue
  [[ " ${TW_PIDS[*]} $$ " == *" $pid "* ]] && continue
  [ "$pid" = "$BASHPID" ] && continue
  case "$(tr '\0' ' ' < "/proc/$pid/cmdline" 2>/dev/null)" in
    *gui-portal-test.sh*|"") continue ;;
  esac
  STRAYS="$STRAYS $pid:$(tr '\0' ' ' < "/proc/$pid/cmdline" | cut -c1-60)"
done
# (they end with the private bus at the end; listed for the record)
echo "      started by the test's bus:${STRAYS:- none}"
stop_portal
tw_finish
