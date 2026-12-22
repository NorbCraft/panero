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
# Run after a staged build (`DESTDIR=$PWD/build/stage cmake --install build`); do not
# build or edit a test while it runs. Outputs: build/suite/. Not in it: gui-qt5ct-test.sh
# (needs Docker and the package).
set -u
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT" || exit 2
JOBS=${1:-5}; shift
OUT="$ROOT/build/suite"; rm -rf "$OUT"; mkdir -p "$OUT"
lanes=()
# (the tests with a cloud drive too: every Panero shows a mounted drive in its drive row, and
# two of them at a time make the row of the other tests' windows a line higher)
together=("cloud cloud-button cloud-restart cloud-freeze chooser:c share-link" "chooser:a" "chooser:b" "pdf-tabs pdf-tabs:dark" "text text:dark" "popups popups:dark" "fnkeys-shift fnkeys-shift:dark")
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
run_lane() { # tests of one lane, one after another
  local t start code
  for t in $1; do
    start=$SECONDS
    # shellcheck disable=SC2046 # "name:argument"
    timeout 900 "dev/scripts/gui-${t%%:*}-test.sh" $([[ $t == *:* ]] && echo "${t#*:}") > "build/suite/${t/:/-}$2.log" 2>&1 < /dev/null
    code=$?
    # some tests count, some stop at the first failure: the exit code and the lines decide
    grep -q '^FAIL' "build/suite/${t/:/-}$2.log" && code=1
    printf '%s %s %s\n' "$t" "$code" "$((SECONDS - start))" >> "build/suite/results$2.txt"
    [ "$code" -eq 0 ] || echo "failed$2: $t (exit $code)"
  done
}
export -f run_lane
printf '%s\0' "${lanes[@]}" | xargs -0 -P "$JOBS" -I{} bash -c 'run_lane "$1" ""' _ {}
touch "$OUT/results-again.txt"
while read -r t code _; do [ "$code" -eq 0 ] || run_lane "$t" -again; done < "$OUT/results.txt"
passed=$(cat "$OUT"/*.log | grep -c '^PASS')
echo "tests: $(wc -l < "$OUT/results.txt"), checks passed: $passed, skipped: $(grep -l '^SKIP' "$OUT"/*.log | xargs -rn1 basename | tr '\n' ' ')"
echo "slowest: $(sort -k3 -nr "$OUT/results.txt" | head -5 | awk '{printf "%s %ds  ", $1, $3}')"
again=$(awk '$2 == 0 {print $1}' "$OUT/results-again.txt" | tr '\n' ' '); bad=$(awk '$2 != 0 {print $1}' "$OUT/results-again.txt" | tr '\n' ' ')
[ -n "$again" ] && echo "passed only when run again alone: $again"
if [ -n "$bad" ]; then
  echo "FAILED: $bad"
  for t in $bad; do grep '^FAIL' "$OUT/${t/:/-}-again.log" | sed "s/^/  $t: /" | head -8; done
  exit 1
fi
echo "all passed"
