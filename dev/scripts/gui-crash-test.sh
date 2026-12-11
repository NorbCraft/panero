#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Crash safety (Phase 25A, D-057 C1): Panero is killed (SIGKILL, by its own PID) while
# it copies many files; the next start finds the interrupted copy in the operations
# journal; Continue makes the copy whole. Also checks that a copy that ends normally
# leaves no open entry, and the other answers: Remove Partial Files and Keep as It Is
# (D-060 C2).
# Runs the staged build under Xvfb with an isolated profile on disposable files.
#
#   dev/scripts/gui-crash-test.sh     (after dev/scripts/run-dev.sh has staged a build)
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OPS="$(mktemp -d /tmp/panero-crash-ops-XXXXXX)"
DEVHOME="$(mktemp -d /tmp/panero-crash-home-XXXXXX)"
LOG="$ROOT/build/crash-test.log"
SHOTS="$ROOT/build/crash-shots"; rm -rf "$SHOTS"; mkdir -p "$SHOTS"
PANERO_DEV_HOME="$DEVHOME" "$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
mkdir -p "$OPS/L/many" "$OPS/R"
printf 'small\n' > "$OPS/L/small.txt"
python3 -I -c "
import os, sys
d = sys.argv[1]
for i in range(int(sys.argv[2])):
    with open(os.path.join(d, 'f%05d.dat' % i), 'wb') as f:
        f.write(os.urandom(2048))
" "$OPS/L/many" "${PANERO_CRASH_TEST_FILES:-40000}"
: > "$LOG"
PASS=0; FAIL=0
check() { # name, command...
  local name="$1"; shift
  if "$@"; then echo "PASS  $name" | tee -a "$LOG"; PASS=$((PASS+1))
  else echo "FAIL  $name" | tee -a "$LOG"; FAIL=$((FAIL+1)); fi
}

STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_STATE_HOME="$DEVHOME/state" \
       XDG_RUNTIME_DIR="$(mktemp -d /tmp/panero-crash-XXXXXX)" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local PANERO_JOB_WINDOW_DELAY=0 \
       PANERO_UI_TRACE=1
JOURNAL="$XDG_STATE_HOME/panero/operations.jsonl"
mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"; unset WAYLAND_DISPLAY
DISP=":$((80 + RANDOM % 9))"
Xvfb "$DISP" -screen 0 1400x900x24 -nolisten tcp >/dev/null 2>&1 & XPID=$!
sleep 1; export DISPLAY="$DISP"

RUN=0
start_panero() { # -> APID (dbus-run-session), PPID_PANERO (Panero itself)
  RUN=$((RUN+1))
  dbus-run-session -- "$STAGE/usr/bin/panero" --left="$OPS/L" --right="$OPS/R" >"$DEVHOME/run$RUN.log" 2>&1 & APID=$!
  PPID_PANERO=""
  for i in $(seq 1 40); do PPID_PANERO=$(pgrep -P "$APID" -x panero | head -1); [ -n "$PPID_PANERO" ] && break; sleep 0.25; done
  for i in $(seq 1 40); do grep -q 'ui: journal checked' "$DEVHOME/run$RUN.log" && break; sleep 0.25; done
  sleep 2
}
stop_panero() { [ -n "$PPID_PANERO" ] && kill "$PPID_PANERO" 2>/dev/null; wait "$APID" 2>/dev/null; }
k() { xdotool key "$@"; sleep 0.6; }
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }

# 1. a short copy that ends normally: nothing open afterwards
start_panero
check "first start: no interrupted operation" grep -q 'ui: journal checked interrupted=0' "$DEVHOME/run1.log"
eval $("$ROOT/dev/scripts/xwin.sh")
xdotool mousemove $((X+500)) $((Y+174)) click 1; sleep 0.5
k Home; k Down; k Down      # .. | many | small.txt
k F5; sleep 1.5; "$ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3; k Return
for i in $(seq 1 20); do [ -f "$OPS/R/small.txt" ] && break; sleep 0.5; done
check "short copy done" test -f "$OPS/R/small.txt"
sleep 1

# 2. a long copy, then Panero is killed while it runs. First the flyout of the short
# copy closes (the pointer away from it), then the panel gets the keys again.
xdotool mousemove $((X+300)) $((Y+600))
for i in $(seq 1 20); do grep -q 'ui: activity flyout closed (done)' "$DEVHOME/run1.log" && break; sleep 0.5; done
xdotool mousemove $((X+500)) $((Y+174)) click 1; sleep 0.5
k Home; k Down              # many
shot before-long-f5
k F5; sleep 1.5; shot long-f5-dialog; "$ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3; k Return
for i in $(seq 1 60); do [ "$(ls "$OPS/R/many" 2>/dev/null | wc -l)" -ge 200 ] && break; sleep 0.25; done
shot long-copy
COPIED=$(ls "$OPS/R/many" 2>/dev/null | wc -l)
check "long copy running when Panero is killed ($COPIED files)" test "$COPIED" -ge 1 -a "$COPIED" -lt "${PANERO_CRASH_TEST_FILES:-40000}"
check "journal has the copy's beginning" grep -q '"type":"copy"' "$JOURNAL"
kill -KILL "$PPID_PANERO"; wait "$APID" 2>/dev/null
sleep 1

# a partial file of the copy, as a crash in the middle of a bigger file leaves it
printf 'part' > "$OPS/R/many/f99999.dat.part"
# and what a kill leaves of a local copy (D-060 C1): KIO writes it under its final
# name, so the file is there, only shorter (seen with 400 MB files and a real kill)
head -c 1000 "$OPS/L/many/f00000.dat" > "$OPS/R/many/f00000.dat"

# 3. the next start finds it, says so, and the Activity offers it (opened by itself)
PANERO_DEV_ACTIVITY=4000 start_panero
sleep 2.5
check "next start: the interrupted copy is found" grep -Eq "ui: interrupted copy to $OPS/R/? partial=[0-9]+" "$DEVHOME/run2.log"
check "the cut-off file counts as partial too" grep -Eq "ui: interrupted copy to $OPS/R/? partial=([2-9]|[1-9][0-9]+)" "$DEVHOME/run2.log"
check "next start: only that one" grep -q 'ui: journal checked interrupted=1' "$DEVHOME/run2.log"
grep -h "ui: interrupted" "$DEVHOME/run2.log" | sed "s|$OPS|<ops>|" | tee -a "$LOG"
check "journal compacted to the open entry" test "$(wc -l < "$JOURNAL")" -eq 1
check "journal readable only by the user" test "$(stat -c %a "$JOURNAL")" = 600
check "next start: the notice says so" grep -q "ui: interrupted notice \"A copy to R was interrupted\"" "$DEVHOME/run2.log"

# 4. Show in the Activity, then Continue: the partial file goes, the rest is copied
SH=$(grep -o 'ui: activity flyout interrupted-show at [0-9]*,[0-9]*' "$DEVHOME/run2.log" | tail -1 | sed 's/.* at //')
check "the Activity offers the interrupted copy" test -n "$SH"
if [ -n "$SH" ]; then
  xdotool mousemove "${SH%,*}" "${SH#*,}" click 1; sleep 2
  shot interrupted-question
  check "the question is Panero's pop-up with Continue" grep -Eq 'ui: popup tone=warning heading="A copy to R was interrupted.*Continue\*' "$DEVHOME/run2.log"
  "$ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3; k Return
  sleep 6; shot after-continue
  # wait while the copy makes progress (it may take minutes)
  LAST=-1; STILL=0
  while :; do
    NOW=$(ls "$OPS/R/many" | grep -c '\.dat$')
    [ "$NOW" -ge "${PANERO_CRASH_TEST_FILES:-40000}" ] && break
    if [ "$NOW" -eq "$LAST" ]; then STILL=$((STILL+1)); [ "$STILL" -ge 20 ] && break; else STILL=0; fi
    LAST=$NOW; sleep 1
  done
  echo "copied after Continue: $(ls "$OPS/R/many" | grep -c '\.dat$') of ${PANERO_CRASH_TEST_FILES:-40000}" | tee -a "$LOG"
  check "Continue removed the partial file" test ! -e "$OPS/R/many/f99999.dat.part"
  check "Continue copied the rest" test "$(ls "$OPS/R/many" | grep -c '\.dat$')" -ge "${PANERO_CRASH_TEST_FILES:-40000}"
  check "Continue made the cut-off file whole" cmp -s "$OPS/L/many/f00000.dat" "$OPS/R/many/f00000.dat"
  check "the interrupted copy is resolved" grep -q 'ui: interrupted copy resolved' "$DEVHOME/run2.log"
fi
sleep 2
stop_panero

# 5. the start after that: nothing pending
start_panero
check "third start: nothing interrupted" grep -q 'ui: journal checked interrupted=0' "$DEVHOME/run3.log"
stop_panero

# 6. the other answers (D-060 C2), with an interrupted copy as the journal records it:
# a finished file, a cut-off one and a .part file in the destination
interrupted_copy() { # id -> the journal says a copy of L/two to R began now
  rm -rf "$OPS/R/two"; mkdir -p "$OPS/R/two"
  cp "$OPS/L/two/done.dat" "$OPS/R/two/done.dat"
  head -c 500 "$OPS/L/two/cut.dat" > "$OPS/R/two/cut.dat"
  printf 'part' > "$OPS/R/two/next.dat.part"
  printf '{"id":"%s","event":"begin","type":"copy","sources":["file://%s/L/two"],"destination":"file://%s/R/","time":"%s"}\n' \
    "$1" "$OPS" "$OPS" "$(date -u +%Y-%m-%dT%H:%M:%SZ)" >> "$JOURNAL"
}
answer_interrupted() { # mnemonic key; run number
  local sh; sh=$(grep -o 'ui: activity flyout interrupted-show at [0-9]*,[0-9]*' "$DEVHOME/run$2.log" | tail -1 | sed 's/.* at //')
  [ -n "$sh" ] || return 1
  xdotool mousemove "${sh%,*}" "${sh#*,}" click 1; sleep 2
  "$ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3; k "$1"; sleep 2
}
mkdir -p "$OPS/L/two"; head -c 4000 /dev/urandom > "$OPS/L/two/done.dat"; head -c 4000 /dev/urandom > "$OPS/L/two/cut.dat"
interrupted_copy c2-remove
PANERO_DEV_ACTIVITY=4000 start_panero; sleep 2.5
check "C2: the interrupted copy is found with its partial files" grep -Eq "ui: interrupted copy to $OPS/R/? partial=2" "$DEVHOME/run$RUN.log"
answer_interrupted alt+r "$RUN"
shot c2-remove
check "Remove Partial Files: the .part file and the cut-off file are gone" \
  bash -c "test ! -e '$OPS/R/two/next.dat.part' && test ! -e '$OPS/R/two/cut.dat'"
check "… the finished file stays, the sources too" \
  bash -c "cmp -s '$OPS/L/two/done.dat' '$OPS/R/two/done.dat' && test -f '$OPS/L/two/cut.dat'"
stop_panero
interrupted_copy c2-keep
PANERO_DEV_ACTIVITY=4000 start_panero; sleep 2.5
answer_interrupted alt+k "$RUN"
check "Keep as It Is: everything stays as it was" \
  bash -c "test -f '$OPS/R/two/next.dat.part' && test \"\$(stat -c %s '$OPS/R/two/cut.dat')\" = 500 && test -f '$OPS/R/two/done.dat'"
check "… and the copy is resolved" grep -q 'ui: interrupted copy resolved' "$DEVHOME/run$RUN.log"
stop_panero

kill "$XPID" 2>/dev/null
mkdir -p "$ROOT/build/crash-logs"; cp "$DEVHOME"/run*.log "$ROOT/build/crash-logs/" 2>/dev/null
rm -rf "$OPS" "$XDG_RUNTIME_DIR" "$DEVHOME"
echo "RESULT: $PASS passed, $FAIL failed (log $LOG)"
[ "$FAIL" -eq 0 ]
