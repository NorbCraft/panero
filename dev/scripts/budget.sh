#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The budget script (TOOLS-SPEC §9): start to window and idle memory of the file
# manager, measured the same way each phase (Xvfb without a window manager, a
# throwaway profile, a folder of 200 files on each side).
#
#   dev/scripts/budget.sh [--runs N] [--binary PATH] [--label TEXT] [--limit MS | --against PATH]
#
#   --binary   another Panero to measure, e.g. the installed /usr/bin/panero as the
#              baseline (default: build/stage). Only a throwaway HOME is used.
#   --limit    the most the median start to window may take, in ms (0: no limit; default
#              340 on the build computer when nothing else runs on it)
#   --against  a Panero to compare with, started in turn with the other one: the limit is
#              then its median and 5 % (at least 15 ms). For a computer that is in use,
#              where the times of two calls cannot be compared.
#
# Prints one line per run and a summary: the median start to window (ms), idle RSS and
# PSS (MB, after 6 s), and whether any tool plugin was loaded at start (D-Bus /Tools).
# Ends with 1 when a start showed no window, when a tool plugin was loaded at start, or
# when the median is over the limit.
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
RUNS=5; BIN=""; LABEL=""; LIMIT=340; AGAINST=""
while [ $# -gt 0 ]; do
  case "$1" in
    --runs) RUNS="$2"; shift 2 ;;
    --binary) BIN="$2"; shift 2 ;;
    --label) LABEL="$2"; shift 2 ;;
    --limit) LIMIT="$2"; shift 2 ;;
    --against) AGAINST="$2"; shift 2 ;;
    *) echo "unknown option $1" >&2; exit 2 ;;
  esac
done
tw_setup budget
[ -z "$BIN" ] && BIN="$TW_STAGE/usr/bin/panero"
[ "$BIN" != "$TW_STAGE/usr/bin/panero" ] && unset PANERO_PLUGIN_DIR   # its own plugins
[ -z "$LABEL" ] && LABEL="$("$BIN" --version 2>/dev/null | tail -1)"
D="$TW_HOME/Data"; mkdir -p "$D/L" "$D/R"
for i in $(seq 1 200); do echo "$i" > "$D/L/file-$i.txt"; echo "$i" > "$D/R/note-$i.md"; done

# start_ms BINARY LOG: starts it; sets pid, and ms to the time until its window is there
start_ms() {
  local t0 w
  t0=$(date +%s%N)
  "$1" --left="$D/L" --right="$D/R" >"$2" 2>&1 &
  pid=$!; ms=""
  while [ $(($(date +%s%N) - t0)) -lt 15000000000 ] && kill -0 "$pid" 2>/dev/null; do # 15 s
    for w in $(xdotool search --onlyvisible --class panero 2>/dev/null); do
      eval "$(xdotool getwindowgeometry --shell "$w" | sed 's/^/BG_/')"
      if [ $((BG_WIDTH * BG_HEIGHT)) -gt 400000 ]; then ms=$(( ($(date +%s%N) - t0) / 1000000 )); return; fi
    done
    sleep 0.005
  done
}
end_run() { kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null; sleep 1; }

starts=(); others=(); rss=(); pss=(); plugins=""; bad=0
for run in $(seq 1 "$RUNS"); do
  start_ms "$BIN" "$TW_HOME/budget-$run.log"
  sleep 6
  r=$(awk '/^VmRSS/ {print int($2/1024)}' /proc/$pid/status 2>/dev/null)
  p=$(awk '/^Pss:/ {print int($2/1024)}' /proc/$pid/smaps_rollup 2>/dev/null)
  if [ "$run" = 1 ]; then plugins=$(tw_tools loaded 2>/dev/null); [[ "$plugins" == *UnknownObject* || "$plugins" == *UnknownMethod* ]] && plugins="no /Tools in this version"; fi
  echo "run $run: start to window ${ms:-?} ms, idle RSS ${r:-?} MB, PSS ${p:-?} MB"
  if [ -n "$ms" ]; then starts+=("$ms"); else echo "FAIL: run $run showed no window (see $TW_HOME/budget-$run.log)"; bad=1; fi
  rss+=("${r:-0}"); pss+=("${p:-0}")
  end_run
  [ -n "$AGAINST" ] || continue
  (unset PANERO_PLUGIN_DIR; start_ms "$AGAINST" "$TW_HOME/budget-other-$run.log"; echo "$ms" > "$TW_HOME/budget-other"; sleep 1; end_run)
  ms=$(cat "$TW_HOME/budget-other"); [ -z "$ms" ] || others+=("$ms")
done
median() { printf '%s\n' "$@" | sort -n | awk '{a[NR]=$1} END {print a[int((NR+1)/2)]}'; }
start=; [ ${#starts[@]} = 0 ] || start=$(median "${starts[@]}")
echo "budget ($LABEL, $RUNS runs): start to window ${start:-?} ms (median), idle RSS $(median "${rss[@]}") MB, PSS $(median "${pss[@]}") MB; tool plugins loaded at start: ${plugins:-n/a}"
if [ -n "$AGAINST" ]; then
  [ ${#others[@]} = 0 ] && { echo "FAIL: $AGAINST showed no window"; bad=1; LIMIT=0; } || {
    other=$(median "${others[@]}"); LIMIT=$((other + (other / 20 > 15 ? other / 20 : 15)))
    echo "$AGAINST: start to window $other ms (median), so the limit is $LIMIT ms"; }
fi
if [ "$LIMIT" -gt 0 ] && [ -n "$start" ] && [ "$start" -gt "$LIMIT" ]; then echo "FAIL: $start ms is over the limit of $LIMIT ms"; bad=1; fi
case "$plugins" in
  "(@as [],)"|"no /Tools in this version") ;;
  "("*) echo "FAIL: a tool plugin was loaded at start: $plugins"; bad=1 ;;
  *) echo "FAIL: Panero did not say which tool plugins it loaded: ${plugins:-no answer}"; bad=1 ;;
esac
tw_finish >/dev/null
exit "$bad"
