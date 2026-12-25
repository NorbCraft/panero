#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: small things of the main window (review 8-17).
#
#   names     a file whose name is not UTF-8 does not stop the work on the others; Redirect Link
#             keeps the old link when the new one cannot be made; a folder without rights says why
#   pins      what another Panero program pinned and unpinned stays so
#   terminal  no "cd" goes to the terminal while a program runs in it (faketerminalpart.cpp)
#   listing   the list follows changes that come quickly one after the other
#   find      the results' count after some went to the Trash; results are no frequent folder
#
#   dev/scripts/gui-main-window-test.sh names|pins|terminal|listing|find  (pictures: build/main-window-*-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
PART=${1:-names}
tw_setup "main-window-$PART"
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_SEARCH_NO_INDEX=1 XDG_CURRENT_DESKTOP=GNOME
RC="$XDG_CONFIG_HOME/panerorc"
kwriteconfig5 --file "$RC" --group "Panero Appearance" --key "Show Drive Buttons" false
L="$TW_HOME/L"; R="$TW_HOME/R"; mkdir -p "$L" "$R"
k() { xdotool key --clearmodifiers --delay 40 "$@"; sleep "${KS:-0.3}"; }
ty() { xdotool type --delay 15 "$1"; sleep 0.3; }
said() { local i; for ((i = 0; i < ${2:-50}; i++)); do grep -aq -- "$1" "$TW_LOG" && return 0; sleep 0.1; done; return 1; }
until_true() { local i; for ((i = 0; i < 50; i++)); do "$@" && return 0; sleep 0.1; done; return 1; }
start() { # left right
  tw_start --left="$1" --right="$2"
  WIN=$(tw_main_window 30); said "ui: panel right shows" 100; sleep 1
  xdotool windowfocus "$WIN" 2>/dev/null; xdotool mousemove 600 750 click 1; sleep 0.4 # the left panel
}
goto() { xdotool windowfocus "$WIN"; k ctrl+l; k ctrl+a; ty "$1"; k Return; said "ui: panel left shows file://$1 " 30; sleep 0.5; }
action() { gdbus call --session --dest io.github.norbcraft.panero --object-path /panero/MainWindow_1 --method org.kde.KMainWindow.activateAction "$1" >/dev/null 2>&1 & sleep 1; }

case $PART in
names)
  BAD=$'\xff\xfe'bad.txt
  mkdir -p "$L/names" "$L/links" "$L/norights"
  for n in one two three; do echo $n > "$L/names/$n.txt"; done; echo bad > "$L/names/$BAD"
  ln -s /etc/hostname "$L/links/a-link"; chmod 000 "$L/norights"
  start "$L/names" "$R"
  k ctrl+a; k F5
  tw_check "copying four files, one with a name that is not UTF-8: Panero says so" said 'heading="Panero cannot use a file with this name"'
  tw_shot names-asks
  k Return; sleep 0.7; tw_shot names-copy; k Return
  tw_check "… and copies the other three" until_true test -f "$R/one.txt" -a -f "$R/two.txt" -a -f "$R/three.txt"
  sleep 0.3
  tw_check "… nothing else" test "$(ls -A "$R" | wc -l)" = 3
  k ctrl+a; k Delete; sleep 0.5; tw_shot names-delete; k Return; sleep 0.7
  xdotool search --onlyvisible --name '^Move to Trash' >/dev/null 2>&1 && k Return
  tw_check "to the Trash: the three go, the other one stays" until_true test "$(echo "$L/names"/*.txt)" = "$L/names/$BAD"
  tw_check "… and the panel shows it alone" said "ui: panel left totals files=1 "
  tw_check "… and is not touched" test "$(cat "$L/names/$BAD")" = bad

  goto "$L/links"; k End
  long=$(printf 'x%.0s' $(seq 1 4100)) # (longer than a path may be: the new link cannot be made)
  action "redirect link"; k ctrl+a; xdotool type --delay 1 "$long"; k Return
  tw_check "Redirect Link that fails: the old link is still there" test "$(readlink "$L/links/a-link")" = /etc/hostname
  tw_check "… and Panero says so" said 'The link “a-link” was not changed'
  k Escape; chmod 500 "$L/links"
  action "redirect link"; k ctrl+a; ty "/etc/passwd"; tw_shot names-redirect; k Return
  tw_check "in a folder without the right to write too" bash -c "[ \$(grep -ac 'heading=\"The link “a-link” was not changed' '$TW_LOG') = 2 ]"
  tw_check "… and the old link is still there" test "$(readlink "$L/links/a-link")" = /etc/hostname
  tw_shot names-redirect-failed; k Escape; chmod 700 "$L/links"
  action "redirect link"; k ctrl+a; ty "/etc/passwd"; k Return
  tw_check "with the right to write it leads to the new place" until_true test "$(readlink "$L/links/a-link")" = /etc/passwd
  tw_check "… nothing hidden is left behind" test "$(ls -A "$L/links")" = a-link

  xdotool windowfocus "$WIN"; k ctrl+l; k ctrl+a; ty "$L/norights"; k Return
  tw_check "a folder without rights: the message says why" said "ui: panel left error You do not have permission to open the folder"
  tw_shot names-norights; k Escape
  chmod 700 "$L/norights"
  ;;
pins)
  for n in A B C D; do mkdir -p "$TW_HOME/$n"; done
  pins() { kreadconfig5 --file "$RC" --group "Panero Pins" --key Urls; }
  save() { kwriteconfig5 --file "$RC" --group "Panero Pins" --key Urls "$1"; kwriteconfig5 --file "$RC" --group "Panero Pins" --key Labels "$2"; }
  U="file://$TW_HOME"
  save "$U/A,$U/B" "A,B"
  start "$TW_HOME/D" "$R"
  tw_check "the pins at the start" said 'ui: pins A|B$'
  save "$U/B,$U/C" "B,C" # another Panero program unpinned A and pinned C
  action "add bookmark"
  tw_check "pinning a folder keeps what the other program did" said 'ui: pins B|C|D$'
  tw_check "… in the settings too" until_true test "$(pins)" = "$U/B,$U/C,$U/D"
  tw_shot pins
  ;;
terminal)
  PLUGIN="$TW_ROOT/build/autotests/panero_fake_terminal.so"
  tw_check "the terminal's stand-in is built" test -s "$PLUGIN" || exit 1
  mkdir -p "$XDG_DATA_HOME/kservices5" "$L/one" "$L/two" "$L/three"
  printf '[Desktop Entry]\nType=Service\nName=Terminal\nX-KDE-Library=%s\nX-KDE-ServiceTypes=KParts/ReadOnlyPart\n' "$PLUGIN" > "$XDG_DATA_HOME/kservices5/konsolepart.desktop"
  export PANERO_FAKE_TERMINAL_LOG="$TW_HOME/typed" PANERO_FAKE_TERMINAL_BUSY="$TW_HOME/busy"
  typed() { grep -qF -- "$1" "$PANERO_FAKE_TERMINAL_LOG"; }
  start "$L" "$R"
  k ctrl+alt+e; sleep 1
  tw_check "the terminal opens" until_true typed "shell in "
  xdotool windowfocus "$WIN"; tw_shot terminal
  goto "$L/one"
  tw_check "it follows the panel" until_true typed "$L/one"
  touch "$PANERO_FAKE_TERMINAL_BUSY" # an editor runs in it
  goto "$L/two"; sleep 0.5
  tw_check "a program runs in it: nothing is typed" bash -c "! grep -qF '$L/two' '$PANERO_FAKE_TERMINAL_LOG'"
  rm "$PANERO_FAKE_TERMINAL_BUSY"
  goto "$L/three"
  tw_check "after it the terminal follows again" until_true typed "$L/three"
  ;;
listing)
  # the file watcher (KDirWatch) compares whole seconds and may miss the second of two changes
  for n in one two three; do echo $n > "$L/$n.txt"; done; mkdir "$L/dir"
  start "$L" "$R"
  k ctrl+a; k F5; sleep 0.7; k Return
  tw_check "four items are copied" until_true test -f "$R/two.txt" -a -d "$R/dir"
  xdotool windowfocus "$WIN"; sleep 0.5; k ctrl+a; k Delete
  tw_check "… and moved to the Trash" until_true test ! -e "$L/one.txt" -a ! -e "$L/two.txt" -a ! -e "$L/three.txt" -a ! -e "$L/dir"
  tw_check "the list is empty at once" said "ui: panel left totals files=0 bytes=0 text=Empty folder" 15
  tw_shot listing
  # another program: a file goes early in a second, one more later in the same second
  for n in 1 2 3 4 5 6 7; do echo x > "$L/$n"; done; said "ui: panel left totals files=7 " 30; sleep 1
  for run in 1 2 3; do
    python3 -I - "$L" $run <<'PY'
import os, sys, time
folder, run = sys.argv[1:]
time.sleep(1.02 - time.time() % 1)
os.remove(f"{folder}/{2 * int(run) - 1}")
time.sleep(0.93 - time.time() % 1)
os.remove(f"{folder}/{2 * int(run)}")
PY
    tw_check "two files another program deletes within a second are both gone ($run)" said "ui: panel left totals files=$((7 - 2 * run)) " 30
    sleep 0.5
  done
  # another program deletes the other panel's folder and makes it again
  echo y > "$L/new.txt"; said "ui: panel left totals files=2 " 30
  rm -r "$R"; tw_check "the other panel's folder is gone: it says so" said "ui: panel right error The folder .* does not exist"
  tw_shot listing-gone
  mkdir "$R"; sleep 0.5; xdotool windowfocus "$WIN"; k ctrl+a; k F5; sleep 0.7; k Return
  tw_check "the folder is there again, and files are copied to it" until_true test -f "$R/new.txt"
  tw_check "… the panel shows them" said "ui: panel right totals files=2 " 30; sleep 0.5
  tw_check "… and no longer says that the folder does not exist" bash -c "grep -a 'ui: panel right read, error line' '$TW_LOG' | tail -1 | grep -q hidden"
  tw_shot listing-again
  ;;
find)
  for n in 1 2 3; do echo $n > "$L/needle-$n.txt"; done
  start "$L" "$R"
  k ctrl+f; sleep 0.5; ty needle; k Return
  tw_check "Find has three results" said "ui: search status .* 3 found"
  sleep 1; k Down; tw_shot find-three; k Delete; sleep 0.6; tw_shot find-question
  xdotool search --onlyvisible --name '^Move to Trash' >/dev/null 2>&1 && k Return
  tw_check "one goes to the Trash" until_true test "$(ls "$L" | wc -l)" = 2
  tw_check "… and the count follows" said "ui: search status .* 2 found"
  tw_shot find-two
  k ctrl+a; k Delete; sleep 0.6; k Return
  tw_check "the last two go as well" until_true test "$(ls "$L" | wc -l)" = 0
  tw_check "… and nothing is left" said "ui: search status Nothing is left of what was found in"
  tw_shot find-none
  kill "$TW_PID"; tw_wait_exit "$TW_PID" 10
  tw_check "the folder is counted as a frequent one" grep -q "^PopularUrls=.*$L" "$RC"
  tw_check "… the results are not" bash -c "! grep '^PopularUrls=' '$RC' | grep -q virt:"
  ;;
esac
[ "$PART" = find ] || tw_check "Panero runs on" tw_alive "$TW_PID"
tw_finish
