#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# View (F3) and Edit (F4) everywhere (D-069): Panero Text took the place of
# Krusader's viewer and editor. In a private Xvfb session with a throwaway HOME:
# - a file on a server (WebDAV, rclone serving a folder on this computer): F4
#   opens it from a working copy, Save writes it back, the version from before
#   goes to the Trash and Panero's Undo brings it back to the server; a file
#   someone changed there meanwhile asks first; a server that is gone keeps the
#   changes in the window; the working copy goes with the tab;
# - View a File… takes any path: a picture opens in Photos, any other file as
#   bytes; F4 on a picture opens Photos at Edit; F3 on a file that is no text
#   shows its bytes;
# - a password in an address is not written to the settings.
# Needs the rclone of the build (build/rclone); without it the server part is
# skipped.
#
#   dev/scripts/gui-view-edit-test.sh   (pictures: build/view-edit-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup view-edit
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false
F="$TW_HOME/files"; SRV="$TW_HOME/server"
rm -rf "$F" "$SRV"; mkdir -p "$F" "$SRV"
convert -size 300x200 gradient:'#0f766e'-'#fde68a' "$F/photo.jpg"
head -c 5000 /dev/urandom > "$F/data.xyz"; printf '\0' >> "$F/data.xyz"
printf 'first line\nsecond line\n' > "$SRV/notes.txt"; cp "$SRV/notes.txt" "$TW_HOME/notes.orig"
head -c 3000 /dev/urandom > "$SRV/data.xyz"

LOG=""
wait_log() { for _ in $(seq 1 "${2:-40}"); do grep -q -- "$1" "$LOG" && return 0; sleep 0.25; done; return 1; }
count() { grep -c -- "$1" "$LOG"; }
wait_more() { for _ in $(seq 1 "${3:-40}"); do [ "$(grep -c -- "$1" "$LOG")" -gt "$2" ] && return 0; sleep 0.25; done; return 1; }
k() { xdotool key --clearmodifiers "$@"; sleep 0.4; }
focus_panel() {
  xdotool windowraise "$MAIN" 2>/dev/null; sleep 0.3
  xdotool mousemove "$((MX + 300))" "$((MY + 260))" click 1; sleep 0.4
  xdotool windowfocus "$MAIN" 2>/dev/null; sleep 0.2
}
pick() { focus_panel; k Home; xdotool type --delay 40 "$1"; sleep 0.6; k Escape; }
focus_text() {
  local w; w=$(tw_wait_window "$1" 10); [ -n "$w" ] || return 1
  TEXTW=$w; xdotool windowraise "$w" 2>/dev/null; sleep 0.3
  eval "$(xdotool getwindowgeometry --shell "$w" | sed 's/^/T/')"
  xdotool mousemove "$((TX + 300))" "$((TY + 300))"; sleep 0.2; xdotool windowfocus "$w" 2>/dev/null; sleep 0.3
}
main() { MAIN=$(tw_main_window 20); sleep 1.5; eval "$(xdotool getwindowgeometry --shell "$MAIN" | sed 's/^/M/')"; }

# --- files of this computer -------------------------------------------------------------------
tw_start --left="$F" --right="$F"
LOG="$TW_LOG"; main
pick data.xyz
k F3
tw_check "F3 on a file no tool knows shows its bytes" wait_log "ui: text raw data.xyz mode=bytes"
focus_text '^data.xyz'; k ctrl+w
pick photo
k F4
tw_check "F4 on a picture opens Photos at Edit" wait_log "ui: image edit started"
sleep 0.8; tw_shot 01-picture-edit
for w in $(xdotool search --onlyvisible --name '^photo.jpg'); do xdotool windowfocus "$w"; k Escape; k Escape; done
kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 10

# --- files on a server ------------------------------------------------------------------------
RCLONE="$TW_ROOT/build/rclone/rclone"
if [ -x "$RCLONE" ]; then
  PORT=$((20000 + RANDOM % 20000))
  serve() { "$RCLONE" serve webdav --config /dev/null --addr 127.0.0.1:$PORT --dir-cache-time 0s "$SRV" > "$TW_HOME/server.log" 2>&1 & SERVER=$!; sleep 1.5; }
  serve
  TW_PIDS+=("$SERVER")
  tw_start --left="webdav://127.0.0.1:$PORT/" --right="$F"
  LOG="$TW_LOG"; main; sleep 1
  pick notes
  k F4
  tw_check "F4 on a file on a server fetches it" wait_log "ui: text fetched notes.txt result=0"
  tw_check "… and opens it in Panero Text" wait_log "ui: text opened notes.txt lines=2"
  copies="$XDG_DATA_HOME/panero/text-remote"
  tw_check "… from a working copy only the user can read" bash -c "[ \"\$(stat -c %a '$copies'/*/)\" = 700 ] && ls '$copies'/*/notes.txt"
  sleep 1; focus_text '^notes.txt'; k ctrl+End
  xdotool type --delay 20 "from Panero"; sleep 0.3
  tw_shot 02-server-changed "$TEXTW"
  k ctrl+s
  tw_check "Ctrl+S saves it on the server" wait_log "ui: text saved notes.txt kept=1"
  tw_check "… the file there has the change" grep -q "from Panero" "$SRV/notes.txt"
  tw_check "… the version from before is in the Trash" bash -c "cmp -s '$XDG_DATA_HOME'/Trash/files/notes.txt '$TW_HOME/notes.orig'"
  sleep 0.5; tw_shot 03-server-saved "$TEXTW"
  # someone else changes it
  sleep 1.2; printf 'changed there\n' > "$SRV/notes.txt"
  focus_text '^notes.txt'; xdotool type --delay 20 " again"; sleep 0.3
  before=$(count "ui: popup tone=warning")
  k ctrl+s
  tw_check "a file changed there meanwhile asks first" wait_more "ui: popup tone=warning" "$before"
  sleep 0.5; tw_shot 04-changed-there
  k Escape; sleep 0.5
  tw_check "… Cancel leaves the server's version" grep -qx "changed there" "$SRV/notes.txt"
  # the server goes away
  kill "$SERVER"; wait "$SERVER" 2>/dev/null
  focus_text '^notes.txt'
  k ctrl+s
  tw_check "without the server the changes stay in the window" wait_log "ui: text send failed notes.txt"
  sleep 0.6; tw_shot 05-server-gone
  k Escape
  serve
  focus_text '^notes.txt'
  before=$(count "ui: text saved notes.txt")
  k ctrl+s; sleep 1
  k Return # Save Anyway: the server's version was changed
  tw_check "… and Save works again when it is back" wait_more "ui: text saved notes.txt" "$before"
  tw_check "… with the text of the window" grep -q "from Panero again" "$SRV/notes.txt"
  # Panero's Undo
  focus_panel; k ctrl+z
  tw_check "Panero's Undo brings the first version back to the server" wait_log "ui: text undo restored notes.txt"
  tw_check "… on the server" cmp -s "$SRV/notes.txt" "$TW_HOME/notes.orig"
  tw_check "… and in the open tab" wait_log "ui: text reloaded notes.txt"
  sleep 1; focus_text '^notes.txt'; k ctrl+w; sleep 1
  tw_check "the working copy goes with the tab" bash -c "[ -z \"\$(ls -A '$copies')\" ]"
  tw_check "Panero is still running" tw_alive "$TW_PID"
  tw_run --tool text "webdav://someone:secret-word@127.0.0.1:$PORT/notes.txt"
  tw_check "an address with a password opens" wait_log "ui: text opened notes.txt" 40
  sleep 1
  tw_check "… and the password is not in the settings" bash -c "! grep -rq secret-word '$XDG_CONFIG_HOME' '$XDG_DATA_HOME'"
  # Panero ends unexpectedly: what was typed is offered again (review 3-15), and working
  # copies without anything to recover go
  for w in $(xdotool search --onlyvisible --name '^notes.txt'); do xdotool windowfocus "$w"; k ctrl+w; done
  mkdir -p "$copies/$(printf 'a%.0s' $(seq 40))" "$copies/oldone" "$copies/newone"; touch -d '3 days ago' "$copies/oldone"
  kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 10
  tw_start --tool text "webdav://127.0.0.1:$PORT/notes.txt"; LOG="$TW_LOG"
  tw_check "the file on the server opens in a new Panero" wait_log "ui: text opened notes.txt" 60
  sleep 1; focus_text '^notes.txt'; k ctrl+Home; xdotool type --delay 20 "not saved yet "
  tw_check "working copies from before are cleaned up" bash -c "for _ in \$(seq 20); do [ \"\$(ls '$copies' | grep -cE '^(a{40}|oldone)\$')\" = 0 ] && break; sleep 0.25; done; [ \"\$(ls '$copies' | grep -cE '^(a{40}|oldone)\$')\" = 0 ] && [ -d '$copies/newone' ]"
  for _ in $(seq 1 90); do find "$XDG_DATA_HOME/panero/text-recovery" -name '*.kate-swp' -size +100c | grep -q . && break; sleep 0.25; done; sleep 0.5
  kill -9 "$TW_PID"; wait "$TW_PID" 2>/dev/null
  tw_start --tool text "webdav://127.0.0.1:$PORT/notes.txt"; LOG="$TW_LOG"
  wait_log "ui: text opened notes.txt" 60; sleep 1.5; focus_text '^notes.txt'; tw_shot 07-server-recover "$TEXTW"
  k alt+r; sleep 0.8
  k ctrl+s; wait_log "ui: text saved notes.txt" 20
  tw_check "after a crash the text typed in a file on a server is recovered" grep -q "^not saved yet " "$SRV/notes.txt"
  kill "$SERVER" 2>/dev/null
else
  echo "SKIP  files on a server: no build/rclone/rclone (dev/scripts/fetch-rclone.sh)"
fi
tw_finish
