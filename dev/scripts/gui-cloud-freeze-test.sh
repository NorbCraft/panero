#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Freeze check of cloud drive browsing: a stand-in drive (rclone "alias" remote
# on a disposable folder, isolated profile, Xvfb), then rclone is stopped
# (SIGSTOP) so every access to the mount hangs - the worst case of a busy or
# slow provider. After each GUI action Panero must live, its main thread must not be
# waiting on FUSE (/proc wchan) and the window must answer a question over D-Bus within
# 5 s (a wait in a loop, a lock or a D-Bus call shows only there); the drive must still be
# the stopped one. What each tool did is judged by its trace at the end. On a freeze the
# main thread's stack is printed (Panero runs under gdb).
#
#   dev/scripts/gui-cloud-freeze-test.sh     (after a staged build, see gui-cloud-test.sh)
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
export PANERO_DEV_HOME="$ROOT/build/dev-cloud-freeze"
"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
DEVHOME="$PANERO_DEV_HOME"
DATA="$ROOT/build/dev-cloud-freeze-data"
OUT="$ROOT/build/cloud-freeze"; rm -rf "$DATA" "$OUT"; mkdir -p "$DATA/Documents/Reports" "$DATA/Photos" "$OUT"
for f in Documents/a.pdf Documents/b.pdf Documents/Reports/r1.txt Photos/p1.jpg notes.txt README; do
  head -c 4000 /dev/urandom > "$DATA/$f"
done
# real files for the tools (Phases 26, 27): Panero PDF, Quick View and Panero Player
# open them on the stopped drive. c-doc.pdf and d-clip.mp4 sort after a.pdf and b.pdf.
python3 -I "$ROOT/dev/scripts/make-test-pdfs.py" "$OUT/pdfs" >/dev/null
cp "$OUT/pdfs/text.pdf" "$DATA/Documents/c-doc.pdf"
[ -f "$ROOT/build/fixtures/video/clip-h264.mp4" ] || "$ROOT/dev/scripts/make-fixtures.sh" >/dev/null
cp "$ROOT/build/fixtures/video/clip-h264.mp4" "$DATA/Documents/d-clip.mp4"
printf 'Notes on the cloud drive.\n' > "$DATA/Documents/e-notes.txt" # Panero Text (Phase 31), after d-clip.mp4
mkdir -p "$DEVHOME/config/panero/cloud"; chmod 700 "$DEVHOME/config/panero/cloud"
printf '[TestDrive]\ntype = alias\nremote = %s\n' "$DATA" > "$DEVHOME/config/panero/cloud/rclone.conf"
chmod 600 "$DEVHOME/config/panero/cloud/rclone.conf"
# with the drive buttons on: they must not touch the drive either
printf '\n[Panero Appearance]\nShow Drive Buttons=true\n' >> "$DEVHOME/config/panerorc"
STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$DEVHOME/runtime" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 PANERO_UI_TRACE=1
mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"; unset WAYLAND_DISPLAY
MNT="$XDG_RUNTIME_DIR/panero-cloud/TestDrive"
source "$ROOT/dev/scripts/lib/xvfb.sh"; start_xvfb 1400x900x24
dbus-run-session -- bash -c '
  printf "%s" "panero-test-keyring" | gnome-keyring-daemon --unlock --components=secrets >/dev/null
  gnome-keyring-daemon --start --components=secrets >/dev/null
  exec gdb -batch -nx -ex "set pagination off" -ex "handle SIGPIPE SIGUSR1 SIGUSR2 SIG32 SIG33 SIG34 nostop noprint pass" \
    -ex run -ex "echo \n===MAIN THREAD===\n" -ex "thread 1" -ex "bt 60" -ex kill --args "$0" --left="$1" --right="$1"' \
  "$STAGE/usr/bin/panero" "$DEVHOME" >"$OUT/gdb.log" 2>&1 & DPID=$!
sleep 10
GDB=$(pgrep -P "$DPID" -x gdb)
PAN=$(pgrep -P "$GDB" -x panero)
echo "panero pid $PAN"
eval $("$ROOT/dev/scripts/xwin.sh")
import -window root "$OUT/01-start.png"
drive_xy() { # the first cloud drive's row in the sidebar (traced), as x,y
  local xy=
  for _ in $(seq 1 40); do
    xy=$(grep 'ui: cloud rows' "$1" 2>/dev/null | tail -1 | grep -o 'rclone:TestDrive=[0-9]*,[0-9]*' | cut -d= -f2)
    [ -n "$xy" ] && break; sleep 0.25
  done
  echo "${xy:-0,0}"
}
DRIVE=$(drive_xy "$OUT/gdb.log")
xdotool mousemove "${DRIVE%,*}" "${DRIVE#*,}" click 1
for i in $(seq 1 40); do mountpoint -q "$MNT" && break; sleep 0.5; done
sleep 4
RC=$(pgrep -P "$PAN" -f "rclone.*mount.* $MNT( |$)" | head -1)
echo "rclone pid $RC"
if [[ -z "$RC" ]]; then
  echo "FAIL  the stand-in drive did not mount (see $OUT)"
  kill "$PAN" 2>/dev/null; kill $DPID $XPID 2>/dev/null; exit 1
fi
import -window root "$OUT/02-opened.png"
# warm: into Documents and back
xdotool mousemove $((X+1000)) $((Y+500)) click 1; sleep 0.5
xdotool key Home Return; sleep 2; xdotool key BackSpace; sleep 2

PASS=0; FAIL=0
check() { # name, command...
  local name="$1"; shift
  if "$@"; then echo "PASS  $name"; PASS=$((PASS+1)); else echo "FAIL  $name"; FAIL=$((FAIL+1)); fi
}
BUS=$(tr '\0' '\n' < "/proc/$PAN/environ" | sed -n 's/^DBUS_SESSION_BUS_ADDRESS=//p')
answers() { # the main thread answers a question over D-Bus within 5 s
  DBUS_SESSION_BUS_ADDRESS="$BUS" timeout 5 gdbus call --session --timeout 5 --dest io.github.norbcraft.panero \
    --object-path /Tools --method io.github.norbcraft.panero.Tools.loaded >/dev/null 2>&1
}
wrong() { # what is wrong with the window now ("" = nothing)
  local w s
  [ -d "/proc/$PAN" ] || { echo "Panero is gone"; return; }
  s=$(awk '{print $3}' "/proc/$RC/stat" 2>/dev/null); [ "$s" = T ] || { echo "the stopped drive is gone (rclone: ${s:-ended})"; return; }
  w=$(cat "/proc/$PAN/task/$PAN/wchan" 2>/dev/null)
  [[ "$w" == *fuse* || "$w" == *request_wait* ]] && { echo "the main thread waits for the drive ($w)"; return; }
  answers || echo "the window does not answer (wchan $w)"
}
close_with() { # key, window title. (Not "key" with a window: xdotool then ends with an X error
  xdotool search --limit 1 --name "$2" windowfocus --sync; sleep 0.3 # as the window closes, and
  xdotool key "$1"                                                   # Ctrl stays pressed)
}
step() { # name, xdotool args...  (or "sleep N", "close_with KEY TITLE")
  local name="$1" what; shift
  if [[ "$1" == sleep ]]; then sleep "$2"; elif [[ "$1" == close_with ]]; then "$@"; else xdotool "$@"; fi
  sleep 3
  what=$(wrong)
  [ -n "$what" ] && [ -d "/proc/$PAN" ] && { sleep 2; what=$(wrong); }
  if [ -n "$what" ]; then echo "FAIL  step $name: $what"; FAIL=$((FAIL+1)); FROZE="$name ($what)"; return 1; fi
  echo "PASS  step $name"; PASS=$((PASS+1))
}
check "the window answers before the drive stops" answers

echo "== rclone stopped =="; kill -STOP "$RC"
FROZE=""
step "idle" sleep 1 &&
step "cursor down" key Down &&
step "cursor down 2" key Down &&
step "enter Documents" key Home Return &&
step "wait 35s (timers)" sleep 35 &&
step "cursor in Documents" key Down &&
step "up" key BackSpace &&
step "enter Documents again" key Return &&
step "open a.pdf" key Home Down Down Return &&
step "wait 8s" sleep 8 &&
step "focus panel" mousemove $((X+1000)) $((Y+600)) click 1 &&
step "context menu" key Home Down Down shift+F10 &&
step "close menu" key Escape &&
step "F3 on c-doc.pdf: Panero PDF" key Home Down Down Down Down F3 &&
step "wait 10s (PDF)" sleep 10 && import -window root "$OUT/04-pdf.png" &&
step "close Panero PDF" close_with Escape "^c-doc\.pdf" &&
step "PDF closed" sleep 1 && import -window root "$OUT/04b-pdf-closed.png" &&
step "focus panel (after PDF)" mousemove $((X+1000)) $((Y+600)) click 1 &&
step "Quick View on d-clip.mp4" key Home Down Down Down Down Down ctrl+q &&
step "wait 10s (Quick View video)" sleep 10 && import -window root "$OUT/05-quickview-video.png" &&
step "close Quick View" key ctrl+q &&
step "F3 on d-clip.mp4: Panero Player" key Home Down Down Down Down Down F3 &&
step "wait 10s (Player)" sleep 10 && import -window root "$OUT/06-player.png" &&
step "close Panero Player" close_with ctrl+w "^d-clip\.mp4" &&
step "Player closed" sleep 1 && import -window root "$OUT/06b-player-closed.png" &&
step "focus panel (after Player)" mousemove $((X+1000)) $((Y+600)) click 1 &&
step "F3 on e-notes.txt: Panero Text" key Home Down Down Down Down Down Down F3 &&
step "wait 10s (Text)" sleep 10 && import -window root "$OUT/07-text.png" &&
step "close Panero Text" close_with ctrl+w "^e-notes\.txt" &&
step "Text closed" sleep 1 &&
step "focus panel (after Text)" mousemove $((X+1000)) $((Y+600)) click 1 &&
step "ctrl+r" key ctrl+r &&
step "wait 35s" sleep 35 &&
step "up to root" key BackSpace &&
step "cursor at root" key Down &&
step "sidebar click drive" mousemove "${DRIVE%,*}" "${DRIVE#*,}" click 1 &&
step "wait 25s" sleep 25
import -window root "$OUT/03-end.png"
if [ -z "$FROZE" ]; then # what the steps were for did happen
  said() { grep -aqE -- "$1" "$OUT/gdb.log"; }
  check "Panero PDF opened on the stopped drive" said 'ui: tool pdf open 1 file\(s\): ok'
  check "Quick View showed the video's place on it" said 'ui: quick view actions open-player'
  check "Panero Player opened on it" said 'ui: tool player open 1 file\(s\): ok'
  check "Panero Text opened on it" said 'ui: tool text open 1 file\(s\): ok'
fi
echo "frozen: ${FROZE:-no}"
[ -d "/proc/$PAN" ] && kill -INT "$PAN"
for _ in $(seq 1 16); do [ -d "/proc/$PAN" ] || break; sleep 0.5; done
kill -CONT "$RC" 2>/dev/null; sleep 1
if [[ -n "$FROZE" ]]; then sed -n '/===MAIN THREAD===/,$p;/received signal/,+20p' "$OUT/gdb.log" | head -40; fi
echo "cloud freeze: $PASS passed, $FAIL failed (screenshots: $OUT)"
[ "$FAIL" -eq 0 ]
