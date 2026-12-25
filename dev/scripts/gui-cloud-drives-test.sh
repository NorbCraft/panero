#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# What happens to files at the end of a cloud drive's connection (review 2-1 to 2-6). The
# drive is a WebDAV server of the test's own (rclone serve, on 127.0.0.1), the home
# a throw-away one:
#
#   gone     the drive in the right panel is disconnected: the panel leaves it, and a
#            folder moved with F6 is not lost in the empty folder it left behind
#   quit     Quit while a file is uploaded: the question; "Wait and Quit" ends after the
#            upload; "Quit Anyway" at once, and the next start uploads the rest by itself
#   signout  a kept folder with a change that cannot be uploaded, Sign Out and Remove: Esc
#            on the question changes nothing
#   solve    everything deleted in a kept folder: nothing is deleted in the cloud, the
#            Cloud button's flyout has "Solve…", its pop-up brings the files back
#
#   dev/scripts/gui-cloud-drives-test.sh [gone|quit|signout|solve]   (default: all)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
CASES=${1:-gone quit signout solve}
tw_setup "cd${1:+-$1}" # (short: the path of rclone's socket has room for 107 characters)
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_CLOUD_TRANSFER_TRACE=1 \
       PANERO_TEST_FIRST_SYNC_MS=2000 # (else kept folders are synchronized a minute after the start)
printf "%s" "panero-test-keyring" | gnome-keyring-daemon --unlock --components=secrets >/dev/null
gnome-keyring-daemon --start --components=secrets >/dev/null 2>&1
RCLONE=$(ls "$TW_STAGE"/usr/lib/*/libexec/panero/rclone | head -1)
LOCAL="$TW_HOME/local"; SERVER="$TW_HOME/server"; MNT="$XDG_RUNTIME_DIR/panero-cloud/TestDrive"
KEPT="$TW_HOME/Cloud Offline/TestDrive"
cp "$XDG_CONFIG_HOME/panerorc" "$TW_HOME/panerorc.base"

server_start() { # [options]: serves $SERVER on $PORT
  "$RCLONE" --config /dev/null serve webdav "$SERVER" --addr "127.0.0.1:$PORT" --dir-cache-time 0s "$@" >/dev/null 2>&1 &
  SPID=$!; TW_PIDS+=("$SPID")
  for _ in $(seq 1 40); do (exec 3<>"/dev/tcp/127.0.0.1/$PORT") 2>/dev/null && return; sleep 0.1; done
}
server_stop() { kill "$SPID" 2>/dev/null; wait "$SPID" 2>/dev/null; }
fresh() { # a home without drives' leftovers and the drive "TestDrive"
  rm -rf "$LOCAL" "$SERVER" "$TW_HOME/Cloud Offline" "$XDG_CACHE_HOME/panero"
  mkdir -p "$LOCAL" "$SERVER/Docs" "$XDG_CONFIG_HOME/panero/cloud"; chmod 700 "$XDG_CONFIG_HOME/panero/cloud"
  cp "$TW_HOME/panerorc.base" "$XDG_CONFIG_HOME/panerorc"
  PORT=$(python3 -I -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])')
  printf '[TestDrive]\ntype = webdav\nurl = http://127.0.0.1:%s\nvendor = owncloud\n' "$PORT" > "$XDG_CONFIG_HOME/panero/cloud/rclone.conf"
  chmod 600 "$XDG_CONFIG_HOME/panero/cloud/rclone.conf"
}
keep_docs() { # the drive's folder Docs is kept on this device, as Offline Files leaves it
  mkdir -p "$KEPT/Docs"; echo testid > "$KEPT/.panero-cloud-id"
  printf '\n[Panero Cloud Offline TestDrive]\nId=testid\nPins=Docs\n' >> "$XDG_CONFIG_HOME/panerorc"
}
panero() {
  tw_start --left="$LOCAL" --right="$LOCAL"
  W=$(tw_main_window 20); [ -n "$W" ] || { echo "FAIL  no main window"; TW_FAIL=$((TW_FAIL + 1)); return 1; }
  sleep 2; eval "$(xdotool getwindowgeometry --shell "$W")"
}
panero_stop() {
  kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 15 || kill -9 "$TW_PID" 2>/dev/null
  fusermount3 -uz "$MNT" 2>/dev/null; sleep 0.5
}
soon() { # seconds, command...: true as soon as the command is
  local i n=$1; shift
  for ((i = 0; i < n * 4; i++)); do "$@" && return 0; sleep 0.25; done
  return 1
}
traced() { grep -aqE -- "$1" "$TW_LOG"; }
drive_xy() { grep -a 'ui: cloud rows' "$TW_LOG" | tail -1 | grep -o 'rclone:TestDrive=[0-9]*,[0-9]*' | cut -d= -f2; }
connect() { # opens the drive in the active panel
  local xy; soon 10 traced 'ui: cloud rows.*rclone:TestDrive='
  xy=$(drive_xy); xdotool mousemove "${xy%,*}" "${xy#*,}" click 1
  soon 20 mountpoint -q "$MNT"; sleep 2
}
drive_menu() { # entry, its place (for a Panero that does not trace the menu)
  local xy place; xy=$(drive_xy)
  xdotool mousemove "${xy%,*}" "${xy#*,}" click 3; sleep 0.8
  place=$(grep -a 'ui: cloud menu: ' "$TW_LOG" | tail -1 | sed 's/^.*ui: cloud menu: //' | tr '|' '\n' | tr -d '&' | grep -nx -- "$1" | cut -d: -f1)
  for _ in $(seq 1 "${place:-$2}"); do xdotool key Down; sleep 0.08; done
  xdotool key Return
}
panel() { xdotool mousemove $((X + $1)) $((Y + 500)) click 1; sleep 0.5; }
key() { "$TW_ROOT/dev/scripts/xfocus-top.sh" >/dev/null 2>&1; xdotool key "$@"; }
whole() { cmp -s "$LOCAL/holiday.mp4" "$SERVER/holiday.mp4"; }

case_gone() {
  fresh; server_start; mkdir -p "$LOCAL/Trip/sub"; echo one > "$LOCAL/Trip/one.jpg"; echo two > "$LOCAL/Trip/sub/two.jpg"
  panero || return
  panel 1000; connect
  tw_check "gone: the drive is open in the right panel" mountpoint -q "$MNT"
  tw_shot gone-1-connected
  drive_menu Disconnect 3
  soon 10 bash -c "! mountpoint -q '$MNT'"; sleep 1.5
  tw_check "gone: the drive is disconnected" bash -c "! mountpoint -q '$MNT'"
  tw_check "gone: the panel left it" traced 'ui: cloud drive gone rclone:TestDrive tabs=1 by itself=0'
  tw_check "gone: the folder it was in is gone too" test ! -e "$MNT"
  tw_shot gone-2-disconnected
  panel 500; xdotool key Home Down; sleep 0.4; xdotool key F6; sleep 1.5; tw_shot gone-3-move
  key Return; sleep 3; tw_shot gone-4-after
  tw_check "gone: nothing was moved into the drive's empty folder" bash -c "[ -z \"\$(find '$XDG_RUNTIME_DIR/panero-cloud' -name '*.jpg' 2>/dev/null)\" ]"
  tw_check "gone: the moved folder is whole" bash -c "[ \$(find '$TW_HOME' -path '*/Trip/*.jpg' | wc -l) -eq 2 ]"
  panero_stop; server_stop
}

case_quit() {
  fresh; server_start --bwlimit 400k # (after the first 4 MB)
  head -c 8M /dev/urandom > "$LOCAL/holiday.mp4"
  panero || return
  connect
  cp "$LOCAL/holiday.mp4" "$MNT/holiday.mp4"; sleep 6
  key F10
  tw_check "quit: Panero says that a file is not uploaded" soon 5 traced 'ui: popup tone=warning heading="1 file is not uploaded to TestDrive yet" buttons=\[Cancel\|Quit Anyway\|Wait and Quit\*\]' || return
  sleep 0.5; tw_shot quit-1-question
  key Escape; sleep 1
  tw_check "quit: Esc: Panero stays" tw_alive "$TW_PID"
  key F10; sleep 1.5; key Return; sleep 1; tw_shot quit-2-waiting
  tw_check "quit: Wait and Quit: it waits for the upload" traced 'ui: waiting paneroUploadsProgress'
  tw_check "quit: … and ends by itself" tw_wait_exit "$TW_PID" 40
  tw_check "quit: the server has the whole file" whole
  panero_stop

  rm -f "$SERVER/holiday.mp4"; head -c 8M /dev/urandom > "$LOCAL/holiday.mp4"
  panero || return
  connect
  cp "$LOCAL/holiday.mp4" "$MNT/holiday.mp4"; sleep 6
  key F10; sleep 1.5; key shift+Tab; sleep 0.3; tw_shot quit-3-anyway; key space
  tw_check "quit: Quit Anyway ends at once" tw_wait_exit "$TW_PID" 6
  tw_check "quit: the file is not on the server yet" bash -c "! cmp -s '$LOCAL/holiday.mp4' '$SERVER/holiday.mp4'"
  panero_stop
  panero || return
  tw_check "quit: the next start uploads it by itself" soon 45 whole
  tw_shot quit-4-next-start
  panero_stop; server_stop
}

case_signout() {
  fresh; server_start; echo "old text" > "$SERVER/Docs/report.txt"; echo b > "$SERVER/Docs/b.txt"; keep_docs
  panero || return
  tw_check "signout: the kept folder is there" soon 90 test -s "$KEPT/Docs/b.txt" || return
  sleep 4
  echo "only on this computer" > "$KEPT/Docs/report.txt"; server_stop
  drive_menu "Sign Out and Remove…" 5
  tw_check "signout: it is confirmed first" soon 5 traced 'ui: popup .*buttons='
  sleep 0.5; tw_shot signout-1-confirm
  key ${SIGNOUT_KEYS:-Tab}; sleep 0.3; key space
  tw_check "signout: the files that could not be uploaded are asked about" \
    soon 45 traced 'ui: popup tone=warning heading="The offline files of “TestDrive” could not be uploaded" buttons=\[Cancel\|Delete Them\|Keep Them\*\]'
  sleep 0.5; tw_shot signout-2-question
  key Escape; sleep 2; tw_shot signout-3-after-esc
  tw_check "signout: Esc: the kept files are untouched" bash -c "grep -q 'only on this computer' '$KEPT/Docs/report.txt' && test -s '$KEPT/Docs/b.txt'"
  tw_check "signout: Esc: the drive is still there" bash -c "grep -a 'ui: cloud rows' '$TW_LOG' | tail -1 | grep -q TestDrive"
  tw_check "signout: Esc: nothing went to the Trash" bash -c "[ -z \"\$(ls '$XDG_DATA_HOME/Trash/files' 2>/dev/null)\" ]"
  panero_stop
}

case_solve() {
  fresh; server_start; for i in 1 2 3; do echo "text $i" > "$SERVER/Docs/$i.txt"; done; keep_docs
  panero || return
  tw_check "solve: the kept folder is there" soon 90 test -s "$KEPT/Docs/3.txt" || return
  sleep 4; panero_stop
  rm -f "$KEPT/Docs/"*.txt
  panero || return
  tw_check "solve: the Cloud button shows a problem" soon 30 traced 'ui: cloud button drives=1 state=error'
  tw_check "solve: nothing was deleted in the cloud" bash -c "[ \$(ls '$SERVER/Docs' | wc -l) -eq 3 ]"
  local xy; xy=$(grep -ao 'ui: cloud button drives=1 state=[a-z]* running=[0-9]* at [0-9]*,[0-9]*' "$TW_LOG" | tail -1 | sed 's/.* at //')
  xdotool mousemove "${xy%,*}" "${xy#*,}" click 1; sleep 1.5; tw_shot solve-1-flyout
  tw_check "solve: its flyout has “Solve…”" traced 'ui: activity status ".*" button "Solve…" at '
  xy=$(grep -a 'ui: activity status ".*" button "Solve…" at ' "$TW_LOG" | tail -1 | sed 's/.* at //')
  xdotool mousemove "${xy%,*}" "${xy#*,}" click 1
  tw_check "solve: the pop-up asks" soon 5 traced 'ui: popup tone=[a-z]* heading=.*Bring Them Back'
  sleep 0.5; tw_shot solve-2-question
  key Tab; sleep 0.3; key space
  tw_check "solve: Bring Them Back: the files are there again" soon 30 bash -c "[ \$(ls '$KEPT/Docs' 2>/dev/null | wc -l) -eq 3 ]"
  tw_check "solve: and still in the cloud" bash -c "[ \$(ls '$SERVER/Docs' | wc -l) -eq 3 ]"
  sleep 1; tw_shot solve-3-after
  panero_stop; server_stop
}

for c in $CASES; do "case_$c"; done
tw_finish
