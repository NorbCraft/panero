#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: Panero's pop-ups for the file manager's questions (D-059, FM-11).
# - F7: New folder; a name that is here shows a problem and greys Create;
# - F5 with two panels: the Copy pop-up (the other panel's folder), Enter copies;
# - a file that is already there: Panero's pop-up; Enter is Keep Both ("a (1).txt"),
#   Replace replaces; a folder onto a folder is merged without asking;
# - a file that cannot be read: the warning pop-up; Enter skips it;
# - a folder typed into the Copy pop-up (with its completion list open) is used;
# - Esc on the Copy pop-up copies nothing.
#   dev/scripts/gui-popups-test.sh [light|dark]   (pictures: build/popups-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
THEME="${1:-light}"
tw_setup popups
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
if [ "$THEME" = dark ]; then
  printf '\n[Panero Appearance]\nTheme=2\n' >> "$XDG_CONFIG_HOME/panerorc"
fi

L="$TW_HOME/Data/L"; R="$TW_HOME/Data/R"
rm -rf "$TW_HOME/Data"; mkdir -p "$L/sub" "$L/Existing" "$R/sub"
echo "new text" > "$L/a.txt"; echo "old" > "$R/a.txt"; touch -d '2026-01-01 10:00' "$R/a.txt"
echo "bee" > "$L/b.txt"
echo "secret" > "$L/locked.txt"; chmod 000 "$L/locked.txt"
echo x > "$L/sub/x.txt"; echo y > "$R/sub/y.txt"

has() { grep -q -- "$1" "$TW_LOG"; }
popup() { # wait until a pop-up whose heading contains the text has opened (N-th time)
  local want="$1" n="${2:-1}" i
  for ((i = 0; i < 40; i++)); do
    [ "$(grep -c -- "ui: popup tone=.*heading=\"$want" "$TW_LOG")" -ge "$n" ] && break
    sleep 0.25
  done
  sleep 0.4
  "$TW_ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3
}
key() { xdotool key --delay 80 "$@"; sleep 0.4; }
toTop() { "$TW_ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3; }
# the cursor on an item of the left panel: Home, then type its name (quick search) and Esc
cursorTo() { toTop; xdotool mousemove "$((MX + 300))" "$((MY + 300))"; key Home; xdotool type --delay 60 "$1"; sleep 0.6; key Escape; }

tw_start --left="$L" --right="$R"
main=$(tw_main_window 20)
tw_check "Panero started" test -n "$main"
eval "$(xdotool getwindowgeometry --shell "$main" | sed 's/^/M/')"
sleep 2
xdotool mousemove "$((MX + 300))" "$((MY + 300))" click 1; sleep 0.5

# ---- F7: New folder
key F7; popup "New folder"
tw_check "F7 opens the New folder pop-up" has 'heading="New folder"'
xdotool type --delay 40 "Existing"; sleep 0.6
tw_check "a name that is here shows a problem" has 'ui: popup problem "A folder named “Existing” is already here."'
tw_shot "$THEME-01-new-folder-exists" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key ctrl+a; xdotool type --delay 40 "Fresh"; sleep 0.4; key Return; sleep 1.5
tw_check "Create makes the folder" test -d "$L/Fresh"

# ---- F5 with two panels: the Copy pop-up
cursorTo b.txt
key F5; popup 'Copy “b.txt”'
tw_check "F5 opens the Copy pop-up" has 'heading="Copy “b.txt”"'
tw_shot "$THEME-02-copy" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; sleep 2
tw_check "Enter copies to the other panel's folder" cmp -s "$L/b.txt" "$R/b.txt"

# ---- already there: Enter is Keep Both
cursorTo a.txt
key F5; popup 'Copy “a.txt”'; key Return
popup 'Replace “a.txt”?'
tw_check "a file that is there asks with Panero's pop-up" has 'heading="Replace “a.txt”?'
tw_check "… Keep Both is the default" bash -c "grep 'heading=\"Replace “a.txt”?' '$TW_LOG' | tail -1 | grep -q 'Keep Both\*'"
tw_shot "$THEME-03-file-exists" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; sleep 2
tw_check "Enter keeps both: a (1).txt" cmp -s "$L/a.txt" "$R/a (1).txt"
tw_check "… and the old one stays" grep -qx old "$R/a.txt"

# ---- Replace
cursorTo a.txt
key F5; popup 'Copy “a.txt”' 2; key Return
popup 'Replace “a.txt”?' 2
key alt+r; sleep 2
tw_check "Replace replaces" cmp -s "$L/a.txt" "$R/a.txt"

# ---- a folder onto a folder: merged
cursorTo sub
key F5; popup 'Copy “sub”'; key Return; sleep 2.5
tw_check "a folder onto a folder is merged" bash -c "test -f '$R/sub/x.txt' && test -f '$R/sub/y.txt'"
tw_check "… without a question" has 'ui: ask exists folder merged sub'

# ---- cannot be read: the warning pop-up, Enter skips
cursorTo locked.txt
key F5; popup 'Copy “locked.txt”'; key Return
popup 'Something could not be copied'
tw_check "a file that cannot be read: Panero's warning pop-up" has 'heading="Something could not be copied"'
tw_shot "$THEME-04-cannot-read" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; sleep 1.5
tw_check "Enter skips it" has 'ui: ask skip answer=2'
tw_check "Panero keeps running" tw_alive "$TW_PID"

# ---- a typed folder (the completion list is open while typing)
cursorTo b.txt
key F5; popup 'Copy “b.txt”' 2
key ctrl+a; xdotool type --delay 40 "$R/sub/"; sleep 1
tw_shot "$THEME-05-copy-typed" "$(xdotool getactivewindow 2>/dev/null || echo root)"
key Return; sleep 2
tw_check "a typed folder: copied there" cmp -s "$L/b.txt" "$R/sub/b.txt"

# ---- Esc on the Copy pop-up copies nothing
cursorTo Fresh
key F5; popup 'Copy “Fresh”'; key Escape; sleep 1.5
tw_check "Esc copies nothing" test ! -e "$R/Fresh"

chmod 600 "$L/locked.txt"
tw_finish
