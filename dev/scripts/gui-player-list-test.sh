#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Panero Player and the other files of the folder:
#   broken  a damaged film in the list is skipped and named; one at the end is named, too,
#           and never the film before it (review 7-11).
#   cloud   on a cloud drive only the file that plays is read, not the whole folder (7-5).
#   trim    Esc and closing the window while a trimmed clip takes the place of an older file:
#           it is finished, and no hidden file stays (review 7-9).
#   openin  Open In says so when a program does not start (review 7-17).
#
#   dev/scripts/gui-player-list-test.sh [broken|cloud|trim|openin]   (default: all)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
command -v ffmpeg >/dev/null || { echo "SKIP  player-list: ffmpeg is not installed"; exit 0; }
CASES=${1:-broken cloud trim openin}
tw_setup "plist-${1:-all}"
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_PLAYER_AUDIO_OUTPUT=null PANERO_PLAYER_RENDER=memory
D="$TW_HOME/play"; rm -rf "$D"; mkdir -p "$D"

soon() { local n=$(( $1 * 5 )); shift; while (( n-- > 0 )); do "$@" 2>/dev/null && return 0; sleep 0.2; done; return 1; }
seen() { grep -aqE "ui: player:? ?$1" "$TW_LOG"; }
title() { [ -n "$(xdotool search --onlyvisible --name "$1" 2>/dev/null)" ]; }
stop() { kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 8 || kill -9 "$TW_PID" 2>/dev/null; }
film() { ffmpeg -v error -y -f lavfi -i "testsrc2=size=320x180:rate=25:duration=${2:-2}" -f lavfi -i "sine=frequency=440:duration=${2:-2}" -c:v libx264 -preset ultrafast -pix_fmt yuv420p -c:a aac -shortest "$1"; }

case_broken() {
  film "$D/1-first.mp4"; cp "$D/1-first.mp4" "$D/3-third.mp4"
  head -c 60000 /dev/urandom > "$D/2-broken.mp4"; cp "$D/2-broken.mp4" "$D/4-broken.mp4"
  tw_start --tool player "$D/1-first.mp4"
  tw_check "broken: the first film plays" soon 12 title '^1-first'
  tw_check "broken: the damaged one is named" soon 12 seen "cannot play 2-broken.mp4"
  tw_check "broken: ... and the third plays" soon 8 title '^3-third'
  sleep 0.4; tw_shot broken-1
  tw_check "broken: a damaged one at the end is named, too" soon 12 seen "cannot play 4-broken.mp4"
  tw_check "broken: ... in the title as well" soon 5 title '^4-broken'
  tw_check "broken: the films that played are not blamed" bash -c "! grep -aqE 'cannot play (1-first|3-third)' '$TW_LOG'"
  sleep 0.6; tw_shot broken-2
  stop
}

case_cloud() {
  local C="$XDG_CACHE_HOME/panero/mounts/TestDrive/Films" i; mkdir -p "$C"
  film "$C/v01.mp4" 4; for i in 02 03 04 05 06 07 08; do cp "$C/v01.mp4" "$C/v$i.mp4"; done
  ffmpeg -v error -y -f lavfi -i "sine=frequency=440:duration=4" -metadata title="A song" "$C/s01.mp3"; for i in 02 03 04 05 06; do cp "$C/s01.mp3" "$C/s$i.mp3"; done
  old() { touch -a -d "2 days ago" "$C"/*; }
  readfiles() { local f; for f in "$C"/*; do [ $(( $(date +%s) - $(stat -c %X "$f") )) -lt 3600 ] && printf '%s ' "$(basename "$f")"; done; }
  old; cat "$C/v08.mp4" >/dev/null
  [ "$(readfiles)" = "v08.mp4 " ] || { echo "SKIP  cloud: this folder's drive does not note when a file was read"; return; }
  old; tw_start --tool player "$C/v01.mp4"; soon 10 title '^v01' && sleep 3; tw_shot cloud-1
  local got; got=$(readfiles); echo "      a film opened, read: $got"
  # (the next one is opened ahead by the player itself when the first is near its end)
  tw_check "cloud: opening a film reads that film" bash -c "[[ '$got' == *v01.mp4* ]]"
  tw_check "cloud: ... and not the others of the folder" bash -c "! grep -qE 'v0[3-8]|s0' <<<'$got'"
  stop
  old; tw_start --tool player "$C/s01.mp3"; soon 10 title '^s01' && sleep 3; tw_shot cloud-2
  got=$(readfiles); echo "      a song opened, read: $got"
  tw_check "cloud: opening a song does not read the whole album" bash -c "[[ '$got' == *s01.mp3* ]] && ! grep -qE 's0[3-6]|v0' <<<'$got'"
  stop
}

case_trim() {
  local fix="$TW_ROOT/build/fixtures/player/keyframes.mp4" slow lib w at x y wide name
  [ -f "$fix" ] || "$TW_ROOT/dev/scripts/make-fixtures.sh" >/dev/null
  slow=$(mktemp -d /tmp/panero-slow-trim.XXXXXX); mkdir -p "$slow/panero-slow"; cp "$fix" "$slow/panero-slow/"
  lib=$(tw_shim slowstat); export PANERO_SLOWSTAT_MS=1500 PANERO_SLOWSTAT_WHEN="$slow/now"
  LD_PRELOAD="$lib" tw_start --tool player --position trim "$slow/panero-slow/keyframes.mp4"
  soon 15 seen "trim strip="; sleep 1.5
  at=$(grep -aoP 'player trim strip=\K[0-9,]+' "$TW_LOG" | tail -1); IFS=, read -r x y wide _ <<<"$at"
  w=$(tw_wait_window 'Panero Player|keyframes' 10); xdotool windowfocus "$w"; sleep 0.4
  xdotool mousemove $((x + wide * 7 / 10)) $((y + 30)) click 1; sleep 1.2; xdotool windowfocus "$w"; xdotool key o; sleep 0.8
  xdotool key ctrl+s; soon 5 grep -aq "save popup open" "$TW_LOG"; sleep 0.6
  name=$(grep -a "save popup open" "$TW_LOG" | tail -1 | sed 's/.* name=//; s/ folder=.*//'); echo old >"$slow/panero-slow/$name.mp4"
  "$TW_ROOT/dev/scripts/xfocus-top.sh"; xdotool key Return; sleep 1; "$TW_ROOT/dev/scripts/xfocus-top.sh"
  xdotool key alt+r; for _ in $(seq 100); do seen "trim verified" && break; sleep 0.02; done; touch "$slow/now"
  xdotool windowfocus "$w"; sleep 0.2; xdotool key Escape; sleep 0.4; xdotool key ctrl+w; sleep 0.3; tw_shot trim-1
  tw_check "trim: the window is still there while the old file moves" bash -c "kill -0 $TW_PID && ! grep -aq 'player trim saved' '$TW_LOG'"
  tw_check "trim: ... and closes by itself when the clip has its place" tw_wait_exit "$TW_PID" 40
  tw_check "trim: the clip is there" [ "$(ffprobe -v error -show_entries stream=codec_name -of csv=p=0 "$slow/panero-slow/$name.mp4" 2>/dev/null | head -1)" = h264 ]
  tw_check "trim: ... and nothing half finished" [ "$(ls -A "$slow/panero-slow" | grep -c '^\.')" = 0 ]
  tw_check "trim: the old file is in the Trash" bash -c "[ \"\$(cat '$XDG_DATA_HOME/Trash/files/$name.mp4' '$slow'/.Trash*/files/'$name.mp4' /tmp/.Trash-$UID/files/'$name.mp4' 2>/dev/null)\" = old ]"
  kill "$TW_PID" 2>/dev/null; rm -rf "$slow"; unset PANERO_SLOWSTAT_MS PANERO_SLOWSTAT_WHEN
}

case_openin() {
  # a program that is in the menu but cannot start
  mkdir -p "$XDG_DATA_HOME/applications"
  printf '[Desktop Entry]\nType=Application\nName=Broken Program\nExec=/nonexistent/program %%f\nMimeType=video/mp4;\n' > "$XDG_DATA_HOME/applications/broken-program.desktop"
  printf '[Default Applications]\nvideo/mp4=broken-program.desktop\n' > "$XDG_CONFIG_HOME/mimeapps.list"
  kbuildsycoca5 >/dev/null 2>&1
  film "$D/clip.mp4" 4; tw_start --tool player "$D/clip.mp4"; soon 10 title '^clip'; soon 6 seen "header open-in="
  local at; at=$(grep -aoP 'ui: player header open-in=\K[0-9]+,[0-9]+' "$TW_LOG" | tail -1)
  xdotool windowfocus "$(tw_wait_window '^clip' 5)"; xdotool mousemove "${at%,*}" "${at#*,}" click 1; sleep 0.6; tw_shot openin-1
  xdotool key Down; sleep 0.2; xdotool key Return
  tw_check "openin: a program that does not start is named" soon 8 title 'Broken Program.* could not be started'
  sleep 0.4; tw_shot openin-2
  stop
}

for c in $CASES; do "case_$c"; done
tw_finish
