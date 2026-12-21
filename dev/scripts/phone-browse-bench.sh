#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Browsing a connected phone (gvfs, as on Zorin/GNOME): how long Panero takes to
# show the phone's storage, DCIM and the Camera folder one after another (as a
# person clicks), whether its window froze on the way ("ui: stall"), and the same
# folders listed by GIO (what Files uses) and through gvfs's folder (ls -l) as the
# benchmark. Read only: nothing is copied to, changed on or deleted from the
# phone. Needs the phone connected with file transfer allowed; without one it
# says SKIP.
#
#   dev/scripts/phone-browse-bench.sh            (after a staged build)
#
# Panero runs as in the window tests (throwaway HOME, Xvfb, its own D-Bus); its
# runtime folder gets a link "gvfs" to the session's gvfs folder, so the phone's
# path is a slow path there as in the real session.
set -uo pipefail
GVFS="/run/user/$(id -u)/gvfs"
PHONE=$(ls -d "$GVFS"/mtp:host=* 2>/dev/null | head -1)
if [ -z "$PHONE" ]; then
  echo "SKIP  no phone in $GVFS (connect it and allow file transfer)"
  exit 0
fi
STORAGE=$(ls -1 "$PHONE" | head -1)
HOSTURI="mtp://${PHONE##*mtp:host=}"
STEPS=("" "DCIM" "DCIM/Camera")
echo "phone: ${PHONE##*/}, storage \"$STORAGE\""

# The benchmark first, with the session's own GIO (before the test environment)
now() { date +%s.%3N; }
ms() { awk -v a="$1" -v b="$2" 'BEGIN { printf "%d", (b - a) * 1000 }'; }
for s in "${STEPS[@]}"; do
  rel="$STORAGE${s:+/$s}"
  t0=$(now); n=$(gio list -a standard::name,standard::type,standard::size,time::modified "$HOSTURI/$rel" 2>/dev/null | wc -l); t1=$(now)
  m=$(ls -l "$PHONE/$rel" 2>/dev/null | wc -l); t2=$(now)
  echo "bench  ${s:-storage}: $n entries; GIO (Files) $(ms "$t0" "$t1") ms, gvfs folder ls -l $(ms "$t1" "$t2") ms"
done

SESSION_BUS="${DBUS_SESSION_BUS_ADDRESS:-}"
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup phone-bench
ln -s "$GVFS" "$XDG_RUNTIME_DIR/gvfs"
BASE="$XDG_RUNTIME_DIR/gvfs/${PHONE##*/}"
# Panero lists gvfs folders with "gio list": here that one command reaches the
# session's gvfs (as in the real session), the test's own D-Bus stays private
mkdir -p "$TW_HOME/bin"
{
  echo '#!/usr/bin/env bash'
  printf 'BUS=%q; TEST=%q; REAL=%q\n' "$SESSION_BUS" "$XDG_RUNTIME_DIR/gvfs" "$GVFS"
  cat <<'WRAP'
if [ "$1" = list ] && [ -n "$BUS" ]; then
  args=()
  for a in "$@"; do args+=("${a/#"$TEST"/$REAL}"); done
  exec env -u GIO_USE_VFS DBUS_SESSION_BUS_ADDRESS="$BUS" XDG_RUNTIME_DIR="${REAL%/gvfs}" /usr/bin/gio "${args[@]}"
fi
exec /usr/bin/gio "$@"
WRAP
} >"$TW_HOME/bin/gio"
chmod +x "$TW_HOME/bin/gio"
export PATH="$TW_HOME/bin:$PATH"
export PANERO_UI_TRACE=1
LOG="$TW_HOME/stamped.log"
# each line of Panero's output with the time it came
"$TW_STAGE/usr/bin/panero" --left="$BASE" --right="$TW_HOME" 2>&1 \
  | python3 -I -u -c 'import sys, time
for l in sys.stdin: print("%.3f %s" % (time.time(), l), end="", flush=True)' >"$LOG" &
TW_PIDS+=($!)
w=$(tw_main_window 20)
tw_check "the main window opened" test -n "$w"
PAN=$(pgrep -u "$(id -u)" -f "^$TW_STAGE/usr/bin/panero --left=$BASE" | head -1)
TW_PIDS+=("$PAN")
sleep 3
shows() { grep -cF "ui: panel left shows file://$1 ok=1" "$LOG"; }

# the storage, then DCIM, then Camera: a click in the panel types the name's start
# (quick search) and Return opens it, as a person would
step() { # name to type, folder that must show
  local before t0 t1 i
  before=$(shows "$2")
  xdotool windowfocus "$w" 2>/dev/null; sleep 0.3
  # the left panel's ".." row: the panel gets the keys
  eval "$(xdotool getwindowgeometry --shell "$w")"
  xdotool mousemove $((X + 450)) $((Y + 169)) click 1; sleep 0.3
  xdotool type --delay 60 "$1"; sleep 0.4
  t0=$(now); xdotool key Return
  for ((i = 0; i < 600; i++)); do
    [ "$(shows "$2")" -gt "$before" ] && break
    sleep 0.05
  done
  t1=$(now)
  [ "$(shows "$2")" -gt "$before" ] || { echo "FAIL  ${2##*/} did not show within 30 s"; TW_FAIL=$((TW_FAIL + 1)); return; }
  local stalls worst
  stalls=$(awk -v a="$t0" -v b="$t1" '$1 >= a && $1 <= b + 0.5 && /ui: stall/ { n++; s += $4; if ($4 > m) m = $4 } END { printf "%d stalls, %d ms in all, the longest %d ms", n, s, m }' "$LOG")
  echo "panero ${2##*/}: shown after $(ms "$t0" "$t1") ms; $stalls"
  STEP_T1=$t1
}
step "${STORAGE:0:4}" "$BASE/$STORAGE"
sleep 2
step "DCIM" "$BASE/$STORAGE/DCIM"
sleep 2
step "Camera" "$BASE/$STORAGE/DCIM/Camera"
# after it shows: the next 15 s, with the cursor moving down the list
t0=$(now)
sleep 3
for i in $(seq 1 20); do xdotool key Down; sleep 0.1; done
xdotool key End; sleep 1; xdotool key Home
sleep 10
t1=$(now)
echo "panero Camera, the 15 s after: $(awk -v a="$t0" -v b="$t1" '$1 >= a && $1 <= b && /ui: stall/ { n++; s += $4; if ($4 > m) m = $4 } END { printf "%d stalls, %d ms in all, the longest %d ms", n, s, m }' "$LOG")"
# no pictures: the phone's photos and names are the owner's
# a photo opened from the phone in Photos (the cursor is on the first file), then back
t0=$(now)
xdotool key Down; sleep 0.3; xdotool key Return
sleep 8
xdotool key Escape; sleep 2
t1=$(now)
echo "panero Photos on the phone, 10 s: $(awk -v a="$t0" -v b="$t1" '$1 >= a && $1 <= b && /ui: stall/ { n++; s += $4; if ($4 > m) m = $4 } END { printf "%d stalls, %d ms in all, the longest %d ms", n, s, m }' "$LOG")"
grep 'ui: stall' "$LOG" | awk '$4 >= 1000' | head -5 | sed 's/^/long   /'
tw_check "the window never froze for a second or more" test -z "$(grep 'ui: stall' "$LOG" | awk '$4 >= 1000')"
cp "$LOG" "$TW_SHOTS/panero.log"
tw_finish
