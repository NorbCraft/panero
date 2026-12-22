#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Panero PDF's tabs (the owner's wish on 0.10.0~dev.1, D-066; the kit's
# PaneroTabbedWindow) in a private Xvfb session with a throwaway HOME:
# a second PDF opened from outside comes into the window as a tab (the tab bar
# shows from two PDFs on), the same file again shows its tab, Ctrl+Tab and
# Ctrl+Shift+Tab, a tab dragged off the bar becomes a window of its own, a tab
# dragged onto another window's bar becomes a tab there (the emptied window
# closes), the tab's menu (Move to New Window), Ctrl+W and a middle click close
# one, and closing a window with several tabs asks first (Cancel keeps it).
# Fill & Sign is an accent button beside Pages (D-066 Q2).
#
#   dev/scripts/gui-pdf-tabs-test.sh [light|dark]   (pictures: build/pdf-tabs-shots, build/pdf-tabs-dark-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
THEME="${1:-light}"
# its own HOME and pictures in dark (build/pdf-tabs-dark-shots), so the light ones stay
if [ "$THEME" = dark ]; then tw_setup pdf-tabs-dark; else tw_setup pdf-tabs; fi
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
[ "$THEME" = dark ] && printf '\n[Panero Appearance]\nTheme=2\n' >> "$XDG_CONFIG_HOME/panerorc"
F="$TW_HOME/files"
rm -rf "$F"; mkdir -p "$F"
python3 -I "$TW_ROOT/dev/scripts/make-test-pdfs.py" "$F" >/dev/null
cp "$F/text.pdf" "$F/Annual report 2026.pdf"
cp "$F/text.pdf" "$F/Tax form.pdf"

LOG=""
last() { grep "ui: tabs pdf window=$1 " "$LOG" | tail -1; }
field() { last "$1" | grep -o " $2=[^ ]*" | cut -d= -f2-; }
tab_at() { # window index: the centre of a tab, x y
  field "$1" at | tr ';' '\n' | sed -n "$(( $2 + 1 ))p" | tr ',' ' '
}
wait_for() { # window pattern [tries]
  for _ in $(seq 1 "${3:-40}"); do last "$1" | grep -q -- "$2" && return 0; sleep 0.25; done; return 1
}
wait_log() { # pattern [tries]
  for _ in $(seq 1 "${2:-40}"); do grep -q -- "$1" "$LOG" && return 0; sleep 0.25; done; return 1
}
visible() { xdotool search --onlyvisible --name "$1" 2>/dev/null | wc -l; }
k() { xdotool key --clearmodifiers "$@"; sleep 0.5; }
drag() { # x1 y1 x2 y2: press, move in steps, let go
  local x1=$1 y1=$2 x2=$3 y2=$4 i
  xdotool mousemove "$x1" "$y1"; sleep 0.3
  xdotool mousedown 1; sleep 0.3
  for i in 1 2 3 4 5 6 7 8 9 10; do
    xdotool mousemove $(( x1 + (x2 - x1) * i / 10 )) $(( y1 + (y2 - y1) * i / 10 )); sleep 0.12
  done
  sleep 0.4; xdotool mouseup 1; sleep 1
}

# --- one PDF: no tab bar -------------------------------------------------------------
tw_start --tool pdf "$F/text.pdf"
LOG="$TW_LOG"
w1=$(tw_wait_window '^text.pdf$' 15)
tw_check "the PDF opens in a window" test -n "$w1"
tw_check "one PDF: no tab bar" wait_for 1 "tabs=1 current=0 bar=0"
tw_check "Fill & Sign is an accent button beside Pages; every command fits" wait_log "ui: pdf header fill=.* overflow=0"

# --- a second PDF from outside: a tab of the same window ----------------------------------
tw_run --tool pdf "$F/Annual report 2026.pdf"
tw_check "a second PDF comes in as a tab and the bar shows" wait_for 1 "tabs=2 current=1 bar=1 titles=text.pdf|Annual report 2026.pdf"
tw_check "still one window" bash -c "[ \$(xdotool search --onlyvisible --class panero | wc -l) -eq 1 ]"
tw_check "the window is named after the tab shown" test "$(visible '^Annual report 2026.pdf$')" -eq 1
tw_run --tool pdf "$F/text.pdf"
tw_check "the same file again shows its tab (no third tab)" wait_for 1 "tabs=2 current=0 bar=1"
tw_run --tool pdf "$F/Tax form.pdf"
tw_check "a third PDF: a third tab" wait_for 1 "tabs=3 current=2 bar=1"
sleep 0.8
tw_shot 01-tabs "$w1"
xdotool windowfocus "$w1"; sleep 0.3
k ctrl+Tab
tw_check "Ctrl+Tab: the next tab (round to the first)" wait_for 1 "tabs=3 current=0"
k ctrl+shift+Tab
tw_check "Ctrl+Shift+Tab: the one before" wait_for 1 "tabs=3 current=2"

# --- a tab dragged off the bar: a window of its own ---------------------------------------
read -r x y < <(tab_at 1 1)
read -r bx by < <(field 1 below | tr ',' ' ')
drag "$x" "$y" "$bx" "$by"
tw_check "the tab dragged off the bar becomes a window" wait_log "ui: tabs pdf moved to a new window 2"
tw_check "the new window has that PDF" wait_for 2 "tabs=1 current=0 bar=1 titles=Annual report 2026.pdf"
tw_check "the first window keeps the other two" wait_for 1 "tabs=2 .*titles=text.pdf|Tax form.pdf"
tw_check "two windows now" bash -c "[ \$(xdotool search --onlyvisible --class panero | wc -l) -eq 2 ]"
w2=$(tw_wait_window '^Annual report 2026.pdf$' 5)
sleep 0.5
tw_shot 02-two-windows

# --- dragged onto the other window's bar: a tab there, its window closes --------------------
sleep 0.5
read -r x y < <(tab_at 2 0)
read -r tx ty < <(tab_at 1 0)
drag "$x" "$y" "$(( tx + 20 ))" "$ty"
tw_check "dropped on the first window's bar it is a tab there again" wait_log "ui: tabs pdf dropped into window 1"
tw_check "it sits where it was let go (after text.pdf)" wait_for 1 "tabs=3 .*titles=text.pdf|Annual report 2026.pdf|Tax form.pdf"
tw_check "the emptied window closed" wait_log "ui: tabs pdf window 2 closed"
tw_check "one window again" bash -c "sleep 0.5; [ \$(xdotool search --onlyvisible --class panero | wc -l) -eq 1 ]"

# --- the tab's menu: Move to New Window; Ctrl+W closes a tab and its window with it ----------
read -r x y < <(tab_at 1 2)
xdotool mousemove "$x" "$y" click 3; sleep 0.8
tw_shot 03-tab-menu
k Down
k Return
tw_check "Move to New Window from the tab's menu" wait_log "ui: tabs pdf moved to a new window 3"
tw_check "the first window has two tabs left" wait_for 1 "tabs=2 .*titles=text.pdf|Annual report 2026.pdf"
w3=$(tw_wait_window '^Tax form.pdf$' 5)
xdotool windowfocus "$w3"; sleep 0.3
k ctrl+w
tw_check "Ctrl+W closes the last tab, and its window" wait_log "ui: tabs pdf window 3 closed"

# --- a middle click closes a tab; the bar goes with the second PDF ----------------------
read -r x y < <(tab_at 1 1)
xdotool mousemove "$x" "$y" click 2; sleep 0.8
tw_check "a middle click closes that tab; one PDF left: no bar" wait_for 1 "tabs=1 current=0 bar=0 titles=text.pdf"

# --- closing with several tabs asks first ------------------------------------------------
tw_run --tool pdf "$F/Annual report 2026.pdf"
tw_run --tool pdf "$F/Tax form.pdf"
tw_check "three tabs again" wait_for 1 "tabs=3 current=2 bar=1"
xdotool windowfocus "$w1"; sleep 0.3
k Escape
tw_check "Esc asks before closing three PDFs" wait_log "ui: tabs pdf close asks tabs=3"
q=$(tw_wait_window '^Close 3 PDFs' 5)
tw_check "the question names them" test -n "$q"
sleep 0.4
tw_shot 04-close-question "$q"
k Escape
tw_check "Cancel keeps the window and its tabs" bash -c "grep -q 'ui: tabs pdf close cancelled' '$LOG' && [ \$(xdotool search --onlyvisible --class panero | wc -l) -ge 1 ] && kill -0 $TW_PID"
xdotool windowfocus "$w1"; sleep 0.3
k Escape
wait_log "ui: tabs pdf close asks tabs=3" >/dev/null
sleep 0.5
k Return
tw_check "Close All closes the window, and the tool ends" bash -c "grep -q 'ui: tabs pdf window 1 closed' '$LOG' || exit 1; for _ in \$(seq 1 20); do kill -0 $TW_PID 2>/dev/null || exit 0; sleep 0.25; done; exit 1"

cp "$LOG" "$TW_ROOT/build/pdf-tabs-test.log" 2>/dev/null
tw_finish
