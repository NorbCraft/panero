#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The budget script (TOOLS-SPEC §9): start to window and idle memory of the file
# manager, measured the same way each phase (Xvfb without a window manager, a
# throwaway profile, a folder of 200 files on each side).
#
#   dev/scripts/budget.sh [--runs N] [--binary PATH] [--label TEXT]
#
#   --binary  another Panero to measure, e.g. the installed /usr/bin/panero as the
#             baseline (default: build/stage). Only a throwaway HOME is used.
#
# Prints one line per run and a summary: the median start to window (ms), idle RSS and
# PSS (MB, after 6 s), and whether any tool plugin was loaded at start (D-Bus /Tools).
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
RUNS=5; BIN=""; LABEL=""
while [ $# -gt 0 ]; do
  case "$1" in
    --runs) RUNS="$2"; shift 2 ;;
    --binary) BIN="$2"; shift 2 ;;
    --label) LABEL="$2"; shift 2 ;;
    *) echo "unknown option $1" >&2; exit 2 ;;
  esac
done
tw_setup budget
[ -z "$BIN" ] && BIN="$TW_STAGE/usr/bin/panero"
[ "$BIN" != "$TW_STAGE/usr/bin/panero" ] && unset PANERO_PLUGIN_DIR   # its own plugins
[ -z "$LABEL" ] && LABEL="$("$BIN" --version 2>/dev/null | tail -1)"
D="$TW_HOME/Data"; mkdir -p "$D/L" "$D/R"
for i in $(seq 1 200); do echo "$i" > "$D/L/file-$i.txt"; echo "$i" > "$D/R/note-$i.md"; done

starts=(); rss=(); pss=(); plugins=""
for run in $(seq 1 "$RUNS"); do
  t0=$(date +%s%N)
  "$BIN" --left="$D/L" --right="$D/R" >"$TW_HOME/budget-$run.log" 2>&1 &
  pid=$!
  ms=""
  for _ in $(seq 1 1500); do
    for w in $(xdotool search --onlyvisible --class panero 2>/dev/null); do
      eval "$(xdotool getwindowgeometry --shell "$w" | sed 's/^/BG_/')"
      if [ $((BG_WIDTH * BG_HEIGHT)) -gt 400000 ]; then ms=$(( ($(date +%s%N) - t0) / 1000000 )); break 2; fi
    done
    sleep 0.005
  done
  sleep 6
  r=$(awk '/^VmRSS/ {print int($2/1024)}' /proc/$pid/status 2>/dev/null)
  p=$(awk '/^Pss:/ {print int($2/1024)}' /proc/$pid/smaps_rollup 2>/dev/null)
  if [ "$run" = 1 ]; then plugins=$(tw_tools loaded 2>/dev/null); [[ "$plugins" == Error* ]] && plugins="no /Tools in this version"; fi
  echo "run $run: start to window ${ms:-?} ms, idle RSS ${r:-?} MB, PSS ${p:-?} MB"
  starts+=("${ms:-0}"); rss+=("${r:-0}"); pss+=("${p:-0}")
  kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null; sleep 1
done
median() { printf '%s\n' "$@" | sort -n | awk '{a[NR]=$1} END {print a[int((NR+1)/2)]}'; }
echo "budget ($LABEL, $RUNS runs): start to window $(median "${starts[@]}") ms (median), idle RSS $(median "${rss[@]}") MB, PSS $(median "${pss[@]}") MB; tool plugins loaded at start: ${plugins:-n/a}"
tw_finish >/dev/null
