#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The sidebar's pinned defaults and Recent section (FM-4) in a private Xvfb
# session with a temporary HOME: the seven pinned folders on a first start;
# Recent from the desktop's recently-used.xbel (missing files, web pages and
# pinned folders left out) and Panero's own history (a folder visited, a
# photo opened); a recent file shown in its folder; Remove from Recent,
# Clear Recent, Hide Recent and showing it again from a section title's
# menu. The desktop's list is a file written here; it is never changed.
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DATA="$(mktemp -d /tmp/panero-recent.XXXXXX)"
export PANERO_DEV_HOME="$DATA/home"
DEVHOME="$PANERO_DEV_HOME"
SHOTS="$ROOT/build/recent-shots"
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
for d in Desktop Documents Downloads Music Pictures Videos Projects; do mkdir -p "$DEVHOME/$d"; done
convert -size 320x240 gradient:'#2563eb'-'#f59e0b' -quality 92 "$DEVHOME/Projects/pic.jpg"
printf 'a report\n' > "$DEVHOME/Projects/report.pdf"
printf 'notes\n' > "$DEVHOME/Projects/notes.txt"
ago() { date -u -d "$1" +%Y-%m-%dT%H:%M:%S.123456Z; }
mkdir -p "$DEVHOME/data"
XBEL="$DEVHOME/data/recently-used.xbel"
cat > "$XBEL" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<xbel version="1.0" xmlns:bookmark="http://www.freedesktop.org/standards/desktop-bookmarks" xmlns:mime="http://www.freedesktop.org/standards/shared-mime-info">
  <bookmark href="file://$DEVHOME/Projects/report.pdf" added="$(ago '2 hours ago')" modified="$(ago '2 hours ago')" visited="$(ago '1 hour ago')">
    <info><metadata owner="http://freedesktop.org"><mime:mime-type type="application/pdf"/></metadata></info>
  </bookmark>
  <bookmark href="file://$DEVHOME/gone.txt" added="$(ago '50 minutes ago')" modified="$(ago '50 minutes ago')" visited="$(ago '50 minutes ago')"/>
  <bookmark href="https://example.invalid/page" added="$(ago '40 minutes ago')" modified="$(ago '40 minutes ago')" visited="$(ago '40 minutes ago')"/>
  <bookmark href="file://$DEVHOME/Documents" added="$(ago '30 minutes ago')" modified="$(ago '30 minutes ago')" visited="$(ago '30 minutes ago')">
    <info><metadata owner="http://freedesktop.org"><mime:mime-type type="inode/directory"/></metadata></info>
  </bookmark>
</xbel>
EOF
XBEL_SUM=$(sha256sum "$XBEL")

STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
RUNTIME="$DATA/run"; mkdir -p "$RUNTIME"; chmod 700 "$RUNTIME"
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$RUNTIME" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 \
       PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
unset WAYLAND_DISPLAY SESSION_MANAGER XDG_CURRENT_DESKTOP DESKTOP_SESSION KDE_FULL_SESSION
Xvfb -displayfd 3 -screen 0 1400x900x24 -nolisten tcp 3>"$RUNTIME/display" >/dev/null 2>&1 & XPID=$!
for _ in $(seq 1 20); do [ -s "$RUNTIME/display" ] && break; sleep 0.2; done
[ -s "$RUNTIME/display" ] || { echo "FAIL  Xvfb could not start" >&2; kill "$XPID"; rm -rf "$DATA"; exit 1; }
export DISPLAY=":$(cat "$RUNTIME/display")"
RUNLOG="$DATA/run.log"
PIDFILE="$RUNTIME/panero.pid"
APID=
k() { xdotool key --clearmodifiers "$@"; sleep 0.5; }
lastline() { grep "ui: $1" "$RUNLOG" | tail -1; }
count() { grep -c -- "ui: $1" "$RUNLOG"; }
wait_more() { # pattern before-count [tries]
  for _ in $(seq 1 "${3:-40}"); do [ "$(grep -c -- "$1" "$RUNLOG")" -gt "$2" ] && return 0; sleep 0.25; done; return 1
}
recent_now() { grep -E 'ui: recent [0-9]+:' "$RUNLOG" | tail -1 | sed 's/^.*ui: recent [0-9]*: //'; }
wait_recent() { # extended regex the latest list must match
  for _ in $(seq 1 40); do recent_now | grep -Eq -- "$1" && return 0; sleep 0.25; done; return 1
}
place() { # name in the latest section line: x,y
  grep 'ui: recent section' "$RUNLOG" | tail -1 | grep -o -- " $1=[0-9]*,[0-9]*" | head -1 | cut -d= -f2
}
click_at() { # x,y [button]
  xdotool mousemove "${1%,*}" "${1#*,}" click "${2:-1}"; sleep 0.6
}
stop() {
  [ -n "$APID" ] || return 0
  local p; p=$(cat "$PIDFILE" 2>/dev/null)
  [ -n "$p" ] && kill "$p" 2>/dev/null
  sleep 2
  [ -n "$p" ] && kill -9 "$p" 2>/dev/null
  kill "$APID" 2>/dev/null; sleep 0.5; kill -9 "$APID" 2>/dev/null; wait "$APID" 2>/dev/null
  APID=
}
test_on_exit 'stop; cp "$RUNLOG" "$ROOT/build/recent-test.log" 2>/dev/null; kill "$XPID" 2>/dev/null; test_remove "$DATA"'

: > "$RUNLOG"
dbus-run-session -- bash -c '"$1/usr/bin/panero" --left="$2" --right="$2" & p=$!; echo $p > "$3"; wait $p' \
  bash "$STAGE" "$DEVHOME" "$PIDFILE" >>"$RUNLOG" 2>&1 & APID=$!
win=
for _ in $(seq 1 60); do win=$(xdotool search --onlyvisible --class panero 2>/dev/null | head -1); [ -n "$win" ] && break; sleep 0.25; done
check "Panero starts" test -n "$win"
sleep 2
xdotool windowactivate --sync "$win" 2>/dev/null; sleep 0.3
eval "$("$ROOT/dev/scripts/xwin.sh")"
xdotool mousemove $((X+600)) $((Y+400)) click 1; sleep 0.5

check "first start: Home, Desktop, Documents, Downloads, Pictures, Music and Videos are pinned" \
  bash -c "grep -q 'ui: pins Home|Desktop|Documents|Downloads|Pictures|Music|Videos\$' '$RUNLOG'"
check "Recent has the desktop's recent file" wait_recent '(^|\|)report\.pdf(\||$)'
now=$(recent_now)
echo "      recent: $now"
check "… but not a missing file, a web page or a pinned folder (or Home)" \
  bash -c "! grep -Eq '(^|\|)(gone\.txt|page|Documents/|home/)(\||$)' <<<'$now'"
shot 01-start

# a folder visited: first in Recent
xdotool type --delay 60 "Proj"; sleep 0.4; k Return
check "a folder visited comes first" wait_recent '^Projects/(\||$)'
# a photo opened from the panel (in Panero's own Photos)
xdotool type --delay 60 "pic"; sleep 0.4; k Return
check "a photo opened from the panel comes first" wait_recent '^pic\.jpg\|Projects/'
sleep 1.5
viewer=$(xdotool search --onlyvisible --name '^pic\.jpg' 2>/dev/null | tail -1)
[ -n "$viewer" ] && { xdotool windowfocus "$viewer" 2>/dev/null; k Escape; }
xdotool windowactivate --sync "$win" 2>/dev/null; sleep 0.5
shot 02-recent
# out again, so the next check sees the panel move
k BackSpace; sleep 0.8

# a recent file: shown in its folder with the cursor on it
before=$(count "reveal folder=$DEVHOME/Projects current=report.pdf")
sleep 0.6
xy=$(place report.pdf)
check "the Recent rows are traced" test -n "$xy"
[ -n "$xy" ] && click_at "$xy"
check "a click on a recent file shows it in its folder" wait_more "ui: reveal folder=$DEVHOME/Projects current=report.pdf" "$before"

# Remove from Recent (its right-click menu: Show in Folder, Open, Remove from Recent, …)
sleep 0.6
xy=$(place report.pdf)
[ -n "$xy" ] && click_at "$xy" 3
k Down; k Down; k Down; k Return
check "Remove from Recent takes it out" bash -c "for _ in \$(seq 1 40); do grep -E 'ui: recent [0-9]+:' '$RUNLOG' | tail -1 | grep -Eq '(: |\|)report\.pdf(\||\$)' || exit 0; sleep 0.25; done; exit 1"

# Clear Recent (the section's menu: Clear Recent, Hide Recent)
sleep 0.6
xy=$(grep 'ui: recent section' "$RUNLOG" | tail -1 | grep -o 'options=[0-9]*,[0-9]*' | cut -d= -f2)
[ -n "$xy" ] && click_at "$xy"
k Down; k Return
check "Clear Recent empties it" bash -c "for _ in \$(seq 1 40); do grep -E 'ui: recent [0-9]+:' '$RUNLOG' | tail -1 | grep -q 'ui: recent 0:' && exit 0; sleep 0.25; done; exit 1"
sleep 0.8; shot 03-cleared
# into Projects again (no file is opened: that would start a program)
xdotool mousemove $((X+600)) $((Y+600)) click 1; sleep 0.4
k BackSpace; sleep 0.6; k Home
xdotool type --delay 60 "Proj"; sleep 0.4; k Return
check "after Clear, only what is used again is listed" wait_recent '^Projects/$'

# Hide Recent, then shown again from a section title's menu
sleep 0.6
before=$(count "recent section shown=0")
xy=$(grep 'ui: recent section' "$RUNLOG" | tail -1 | grep -o 'options=[0-9]*,[0-9]*' | cut -d= -f2)
[ -n "$xy" ] && click_at "$xy"
k Down; k Down; k Return
check "Hide Recent hides the section" wait_more "ui: recent section shown=0" "$before"
sleep 0.6; shot 04-hidden
before=$(count "recent section shown=1")
xy=$(grep 'ui: recent section' "$RUNLOG" | tail -1 | grep -o 'pinned=[0-9]*,[0-9]*' | cut -d= -f2)
[ -n "$xy" ] && click_at "$xy" 3
k Down; k Return
check "a section title's menu shows it again" wait_more "ui: recent section shown=1" "$before"
sleep 0.4; shot 05-shown-again

check "the desktop's list was never changed" bash -c "[ \"\$(sha256sum '$XBEL')\" = '$XBEL_SUM' ]"

stop
check "Panero's history and the setting are kept in panerorc" \
  bash -c "grep -q '^\[Panero Recent\]' '$DEVHOME/config/panerorc' && grep -q '^Cleared At=2' '$DEVHOME/config/panerorc'"
echo "recent: $PASS passed, $FAIL failed (screenshots: $SHOTS)"
[ "$FAIL" -eq 0 ]
