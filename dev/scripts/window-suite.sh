#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The whole window suite: every dev/scripts/gui-*-test.sh, several at the same time
# (each has its own display, bus and home). Tests that share a folder, and the light and
# dark runs of one test, stay one after another. A test that failed is run once more
# alone at the end: only what fails twice counts, and what passed the second time is
# named (a check that depends on the load of the computer should be made better).
#
#   dev/scripts/window-suite.sh [jobs]        default 5
#   dev/scripts/window-suite.sh 5 pdf text    only tests whose name has one of the words
#
# Exit code and last line: 0 "all passed" (with the tests that were skipped, if any);
# 1 a test failed twice, had no result at all, or nothing but skipped tests ran; 2 nothing
# was started (wrong words, a test without lib/test-env.sh); 3 passed, but some only when
# run again (look at them: a fault that shows sometimes is a fault).
#
# Run after a staged build (`DESTDIR=$PWD/build/stage cmake --install build`); do not
# build or edit a test while it runs. Outputs: build/suite/. Not in it: gui-qt5ct-test.sh
# (needs Docker and the package).
set -u
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT" || exit 2
JOBS=5
if [ $# -gt 0 ]; then
  [[ $1 =~ ^[1-9][0-9]*$ ]] || { echo "the first argument is the number of jobs, not \"$1\": window-suite.sh 5 $*" >&2; exit 2; }
  JOBS=$1; shift
fi
open=$(grep -LE 'lib/(test-env|tool-window-test|files-window-test)\.sh' dev/scripts/gui-*-test.sh | grep -v qt5ct) # (in a container)
[ -z "$open" ] || { echo "not cut off from this computer (source lib/test-env.sh first): $open" >&2; exit 2; }
# shellcheck source=lib/test-env.sh
source dev/scripts/lib/test-env.sh
if gdbus call --system --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus --method org.freedesktop.DBus.GetId >/dev/null 2>&1; then
  echo "the tests could reach the system bus of this computer: nothing was started" >&2; exit 2
fi
unset PANERO_TEST_RUN # each test has its own
trap - EXIT INT TERM
OUT="$ROOT/build/suite"; rm -rf "$OUT"; mkdir -p "$OUT"
lanes=()
# (the tests with a cloud drive too: every Panero shows a mounted drive in its drive row, and
# two of them at a time make the row of the other tests' windows a line higher)
together=("cloud cloud-button cloud-restart cloud-freeze chooser:c share-link share-link:plain cloud-drives:gone cloud-drives:quit cloud-drives:signout cloud-drives:solve" "chooser:a" "chooser:b" "chooser:d" "meanwhile:slow" "meanwhile:watch" "main-window:names main-window:pins" "main-window:terminal main-window:listing" "main-window:find" "archive:compress" "archive:extract" "archive:side" "archive:password" "text-save:bytes" "text-save:full" "text-save:outside" "text-save:crash" "undo:newfolder" "undo:undo" "undo:stop" "synchronize:errors" "synchronize:delete" "synchronize:replace" "synchronize:slow" "pdf-tabs pdf-tabs:dark" "text text:dark" "popups popups:dark" "fnkeys-shift fnkeys-shift:dark" "one-panero:folders" "one-panero:windows" "wayland-windows:new" "wayland-windows:photo" "photo-save:copy" "photo-save:changed" "photo-save:undo" "photo-save:raw pdf-file:changed pdf-file:readonly" "pdf-file:print pdf-file:recent" "pdf-file:signed pdf-file:shared pdf-file:slow" "pdf-file:open pdf-file:extract" "photo-view:sharp photo-view:types" "photo-view:outside photo-view:ends" "player-list:broken player-list:cloud player-list:trim player-list:openin" "advanced-search" "settings-keep:pages settings-keep:recent" "settings-keep:restart" "cloud-pin" "end:photos end:pages end:fill end:main" "end:tools end:awake end:logout" "end:rate" "end:quit" "quickview-heavy:tar quickview-heavy:lines" "narrow" "toolbar" "small-screen small-screen:large")
known=" qt5ct chooser "
for lane in "${together[@]}"; do for t in $lane; do known+="${t%%:*} "; done; done
# the long ones first, so the end is not one test that all wait for
for t in pdf settings quickview jobs panel player fileops portal; do together+=("$t"); known+="$t "; done
for f in dev/scripts/gui-*-test.sh; do
  t=$(basename "$f" -test.sh); t=${t#gui-}
  [[ $known == *" $t "* ]] || together+=("$t")
done
for lane in "${together[@]}"; do
  if [ $# -gt 0 ]; then
    keep=""; for t in $lane; do for word in "$@"; do [[ $t == *"$word"* ]] && { keep+="$t "; break; }; done; done
    lane=${keep% }
  fi
  [ -n "$lane" ] && lanes+=("$lane")
done
[ ${#lanes[@]} -gt 0 ] || { echo "no test has one of these words in its name: $*" >&2; exit 2; }
export SUITE_ID="suite$$"
left_running() { # the mark of one test: its programs that still run (tests stop their own, lib/test-env.sh)
  ( unset PANERO_SUITE_RUN; grep -lzE -- "^PANERO_TEST_RUN=${1//./\\.}" /proc/[0-9]*/environ 2>/dev/null | cut -d/ -f3 )
}
export -f left_running
run_lane() { # tests of one lane, one after another
  local t start code left
  for t in $1; do
    start=$SECONDS
    export PANERO_SUITE_RUN="$SUITE_ID.${t/:/-}$2."
    # shellcheck disable=SC2046 # "name:argument"
    timeout 900 "dev/scripts/gui-${t%%:*}-test.sh" $([[ $t == *:* ]] && echo "${t#*:}") > "build/suite/${t/:/-}$2.log" 2>&1 < /dev/null
    code=$?
    left=$(left_running "$PANERO_SUITE_RUN"); [ -n "$left" ] && { sleep 2; left=$(left_running "$PANERO_SUITE_RUN"); }
    if [ -n "$left" ]; then
      # shellcheck disable=SC2046,SC2086
      echo "FAIL  left running:" $(ps -o comm= -p $left | sort | uniq -c) >> "build/suite/${t/:/-}$2.log"
      # shellcheck disable=SC2086
      kill -9 $left 2>/dev/null
    fi
    # some tests count, some stop at the first failure: the exit code and the lines decide
    grep -q '^FAIL' "build/suite/${t/:/-}$2.log" && code=1
    # no result at all is not a pass
    [ "$code" -eq 0 ] && ! grep -qE '^(PASS|SKIP)' "build/suite/${t/:/-}$2.log" && { code=1; echo "FAIL  no result: nothing was checked" >> "build/suite/${t/:/-}$2.log"; }
    printf '%s %s %s\n' "$t" "$code" "$((SECONDS - start))" >> "build/suite/results$2.txt"
    [ "$code" -eq 0 ] || echo "failed$2: $t (exit $code)"
  done
}
export -f run_lane
printf '%s\0' "${lanes[@]}" | xargs -0 -P "$JOBS" -I{} bash -c 'run_lane "$1" ""' _ {}
touch "$OUT/results-again.txt"
while read -r t code _; do [ "$code" -eq 0 ] || run_lane "$t" -again; done < "$OUT/results.txt"
passed=$(cat "$OUT"/*.log | grep -c '^PASS')
skipped=$(grep -l '^SKIP' "$OUT"/*.log | xargs -rn1 basename | sed 's/\.log$//' | tr '\n' ' ')
echo "tests: $(wc -l < "$OUT/results.txt"), checks passed: $passed"
echo "slowest: $(sort -k3 -nr "$OUT/results.txt" | head -5 | awk '{printf "%s %ds  ", $1, $3}')"
[ -n "$skipped" ] && { echo "skipped:"; grep -h '^SKIP' "$OUT"/*.log | sort -u | sed 's/^/  /'; }
grep -lq '^NOTE  no file watcher' "$OUT"/*.log && echo "without file watchers (none was free): $(grep -l '^NOTE  no file watcher' "$OUT"/*.log | xargs -n1 basename | sed 's/\.log$//' | tr '\n' ' ')"
again=$(awk '$2 == 0 {print $1}' "$OUT/results-again.txt" | tr '\n' ' '); bad=$(awk '$2 != 0 {print $1}' "$OUT/results-again.txt" | tr '\n' ' ')
for t in $again; do echo "failed the first time: $t"; grep '^FAIL' "$OUT/${t/:/-}.log" | sed 's/^/  /' | head -8; done
if [ -n "$bad" ]; then
  for t in $bad; do grep '^FAIL' "$OUT/${t/:/-}-again.log" | sed "s/^/  $t: /" | head -8; done
  echo "FAILED: $bad"
  exit 1
fi
[ "$passed" -gt 0 ] || { echo "NOTHING CHECKED: every test was skipped: $skipped"; exit 1; }
[ -n "$skipped" ] && skipped=" (skipped, in part or whole: ${skipped% })"
[ -n "$again" ] && { echo "passed, but only when run again: ${again% }$skipped"; exit 3; }
echo "all passed$skipped"
