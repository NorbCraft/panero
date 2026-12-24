#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Panero Text (Phase 31, TOOLS-SPEC §8.1) in a private Xvfb session with a
# throwaway HOME. From the file manager: F4 on a text file opens it ready to
# edit (the tool loaded on first use, the file within the budget), a changed
# file's tab has a dot, the recovery file sits in Panero's data folder (never
# beside the file), Save (Ctrl+S) puts the version from before into the Trash
# once and Panero's Undo (Ctrl+Z in the file manager) brings it back into the
# open tab; a second file is a tab, Ctrl+W on a changed file asks (Cancel keeps
# it, Don't Save closes it and leaves the file as it was); the place in a file
# is remembered; a link opens the file it points to (saving keeps the link);
# F3 on Markdown shows the preview beside the text, which follows typing, and
# the header's Preview turns it off; a file without an extension (README)
# opens by its content; a file the user cannot change opens read only with
# "Edit as Administrator…"; a file over 50 MB opens at once as lines to read, a
# file that is not text as bytes, both with Find (text, or bytes: 0x4D 5A), and
# View > Show as Bytes turns a text into bytes and back; the file menu's "Text" section and
# Quick View's "Open in Text", which continues at the line Quick View showed;
# View › Word Wrap is kept for the next file; the start page lists the recent
# files. The text tool's menu entry lists the text types.
#
#   dev/scripts/gui-text-test.sh [light|dark]   (pictures: build/text-shots, build/text-dark-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
THEME="${1:-light}"
if [ "$THEME" = dark ]; then tw_setup text-dark; else tw_setup text; fi
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false
[ "$THEME" = dark ] && printf '\n[Panero Appearance]\nTheme=2\n' >> "$XDG_CONFIG_HOME/panerorc"
F="$TW_HOME/files"; R="$TW_HOME/right"
rm -rf "$F" "$R"; mkdir -p "$F" "$R"
seq 1 400 | sed 's/^/line /' > "$F/long.txt"
cp "$F/long.txt" "$TW_HOME/long.orig"
{
  printf '# Holiday notes\n\nA *short* list for the trip, with a [link](https://example.invalid).\n\n'
  for i in $(seq 1 30); do printf '## Day %d\n\n- pack the **bag**\n- water the plants\n\n' "$i"; done
} > "$F/notes.md"
printf 'This file is read only.\n' > "$F/locked.txt"; chmod 444 "$F/locked.txt"
printf 'A readme without an extension.\n' > "$F/README"
printf 'one\ntwo\n' > "$F/target.txt"; ln -s target.txt "$F/link.txt"
python3 -I -c 'import sys; open(sys.argv[1], "wb").write(b"\x7fELF\x02\x01\x01\x00" + bytes(range(256)) * 8)' "$F/data.bin"
python3 -I -c '
import sys
line = b"2026-12-22 12:00:00 INFO a line of a large log file, to see that it opens read only\n"
with open(sys.argv[1], "wb") as f:
    f.write(line * (52 * 1024 * 1024 // len(line) + 1))' "$F/big.log"
RECOVERY="$XDG_DATA_HOME/panero/text-recovery"

LOG=""
wait_log() { # pattern [tries]
  for _ in $(seq 1 "${2:-40}"); do grep -q -- "$1" "$LOG" && return 0; sleep 0.25; done; return 1
}
count() { grep -c -- "$1" "$LOG"; }
wait_more() { # pattern before-count [tries]
  for _ in $(seq 1 "${3:-40}"); do [ "$(grep -c -- "$1" "$LOG")" -gt "$2" ] && return 0; sleep 0.25; done; return 1
}
last() { grep -- "$1" "$LOG" | tail -1; }
k() { xdotool key --clearmodifiers "$@"; sleep 0.4; }
field() { last "$1" | grep -o " $2=[^ ]*" | cut -d= -f2-; } # pattern key
click_at() { xdotool mousemove "$1" "$2" click 1; sleep 0.6; }
# the panel's cursor on a file: Home, type its name (the quick search), Esc
pick() { focus_panel; k Home; xdotool type --delay 40 "$1"; sleep 0.6; k Escape; }
# No window manager runs: every window sits at 0,0 and keys go where the pointer is,
# so the window that gets keys is raised first and the pointer put on it.
focus_panel() {
  xdotool windowraise "$MAIN" 2>/dev/null; sleep 0.3
  xdotool mousemove "$((MX + 300))" "$((MY + 260))" click 1; sleep 0.4
  xdotool windowfocus "$MAIN" 2>/dev/null; sleep 0.2
}
text_window() { xdotool search --onlyvisible --name "$1" 2>/dev/null | head -1; }
focus_text() { # the text window with this title, keys to the editor
  TEXTW=$(text_window "$1")
  [ -n "$TEXTW" ] || return 1
  xdotool windowraise "$TEXTW" 2>/dev/null; sleep 0.3
  eval "$(xdotool getwindowgeometry --shell "$TEXTW" | sed 's/^/T/')"
  xdotool mousemove "$((TX + 300))" "$((TY + 300))"; sleep 0.2
  xdotool windowfocus "$TEXTW" 2>/dev/null; sleep 0.3
}

# --- the menu entry ------------------------------------------------------------------
ENTRY="$TW_STAGE/usr/share/applications/io.github.norbcraft.panero.text.desktop"
tw_check "the menu entry is shown and lists the text types (text/plain, Markdown, JSON …)" \
  bash -c "! grep -q '^NoDisplay=true' '$ENTRY' && grep -q '^MimeType=text/plain;text/markdown;' '$ENTRY' && grep -q 'application/json;' '$ENTRY'"

# --- F4 from the file manager ------------------------------------------------------------
tw_start --left="$F" --right="$R"
LOG="$TW_LOG"
MAIN=$(tw_main_window 20)
tw_check "the file manager opens" test -n "$MAIN"
sleep 1.5
eval "$(xdotool getwindowgeometry --shell "$MAIN" | sed 's/^/M/')"
pick long.txt
k F4
tw_check "F4 on a text file opens Panero Text" wait_log "ui: open text long.txt at=-"
tw_check "the tool is loaded on first use" wait_log "ui: tool text loaded in"
tw_check "the file is shown (400 lines)" wait_log "ui: text opened long.txt lines=400 "
ms=$(last "ui: text opened long.txt" | grep -o 'ms=[0-9]*' | cut -d= -f2)
echo "      long.txt shown in ${ms:-?} ms (the budget: 1 MB within 300 ms)"
tw_check "within the budget" test "${ms:-999}" -le 300
w=$(tw_wait_window '^long.txt' 10)
tw_check "its window is titled with the file's name" test -n "$w"
sleep 1
tw_shot 01-opened "$w"
tw_check "a plain text file has no Preview command" bash -c "for _ in \$(seq 1 20); do grep -q 'ui: text header .* preview=- ' '$LOG' && exit 0; sleep 0.25; done; exit 1"
tw_check "no recovery file before a change" bash -c "! ls '$RECOVERY' 2>/dev/null | grep -q ."

# --- Find: what is typed can be read while the field is green (found) or red (not found) --------
find_ratio() { # the contrast of the look's text on the Find field's colour, in tenths
  timeout 5 import -window "$w" "$TW_HOME/find.png"
  python3 -I - "$TW_HOME/find.png" "$THEME" <<'PY'
import collections, sys
from PIL import Image
im = Image.open(sys.argv[1]).convert('RGB'); w, h = im.size
strip = im.crop((40, h - 70, w - 300, h - 20))
coloured = [c for c in strip.getdata() if max(c) - min(c) > 12 and abs(c[2] - (c[0] + c[1]) / 2) < 40]
if len(coloured) < 2000: sys.exit(print(0))
def lum(c):
    return sum(f * (v / 12.92 if v <= .03928 else ((v + .055) / 1.055) ** 2.4) for f, v in zip((.2126, .7152, .0722), (x / 255 for x in c)))
a, b = lum(collections.Counter(coloured).most_common(1)[0][0]), lum((0xe4, 0xe7, 0xeb) if sys.argv[2] == 'dark' else (0x1f, 0x23, 0x28))
print(int(10 * (max(a, b) + .05) / (min(a, b) + .05)))
PY
}
focus_text '^long.txt'
k ctrl+Home; k ctrl+f; xdotool type --delay 20 "line"; sleep 0.6
found=$(find_ratio); xdotool type --delay 20 "zzz"; sleep 0.6; none=$(find_ratio)
echo "      contrast in the Find field: found $found/10, not found $none/10"
tw_check "Find: a word that is found can be read" test "$found" -ge 45
tw_check "Find: … and one that is not" test "$none" -ge 45
tw_shot 01-find "$w"
k Escape

# --- a change: the dot, the recovery file -------------------------------------------------------
focus_text '^long.txt'
k ctrl+End
xdotool type --delay 20 "added line"; sleep 0.8
tw_check "a changed file's tab has a dot" wait_log "ui: tabs text window=1 tabs=1 current=0 bar=0 titles=long.txt •"
tw_check "the recovery file is in Panero's data folder" bash -c "for _ in \$(seq 1 20); do ls '$RECOVERY' | grep -q 'kate-swp' && exit 0; sleep 0.25; done; exit 1"
tw_check "… readable by the user only" bash -c "[ \"\$(stat -c %a '$RECOVERY')\" = 700 ]"
tw_check "… and nothing beside the file" bash -c "! ls -a '$F' | grep -q 'swp'"
tw_shot 02-changed "$w"

# --- Save: the version from before into the Trash, once ------------------------------------------
k ctrl+s
tw_check "Ctrl+S saves (the version from before kept in the Trash)" wait_log "ui: text saved long.txt kept=1"
tw_check "the file has the change" bash -c "tail -2 '$F/long.txt' | tr '\n' '|' | grep -q '^line 400|added line'"
tw_check "the version from before is in the Trash" cmp -s "$XDG_DATA_HOME/Trash/files/long.txt" "$TW_HOME/long.orig"
tw_check "the dot goes" wait_log "titles=long.txt at="
sleep 0.5; tw_shot 03-saved "$w"
xdotool type --delay 20 " again"; sleep 0.3
k ctrl+s
tw_check "a second save adds no copy to the Trash" \
  bash -c "for _ in \$(seq 1 20); do [ \$(grep -c 'ui: text saved long.txt' '$LOG') -ge 2 ] && break; sleep 0.25; done; [ \$(ls '$XDG_DATA_HOME/Trash/files' | wc -l) -eq 1 ]"

# --- Panero's Undo in the file manager ----------------------------------------------------------
focus_panel
k ctrl+z
tw_check "Panero's Undo brings the version from before back" wait_log "ui: text undo restored long.txt"
tw_check "… on disk" cmp -s "$F/long.txt" "$TW_HOME/long.orig"
tw_check "… and the open tab reads it again" wait_log "ui: text reloaded long.txt"

# --- the file menu's Text section, a second file as a tab -------------------------------------------
pick README
before=$(count "ui: menu file")
k shift+F10
wait_more "ui: menu file" "$before"
entries=$(last "ui: menu file" | sed 's/^.*ui: menu file: //' | tr '|' '\n')
tw_check "the file menu has a Text section with Open in Text" bash -c "grep -qx 'Open in Text' <<<'$entries'"
tw_shot 04-file-menu
k Escape
k F4
tw_check "a file without an extension (README) opens by its content" wait_log "ui: open text README at=-"
tw_check "… as a second tab" wait_log "ui: tabs text window=1 tabs=2 current=1 bar=1 titles=long.txt|README"
sleep 0.8
tw_shot 05-two-tabs "$(text_window '^README')"

# --- Ctrl+W on a changed file asks -------------------------------------------------------------------
focus_text '^README'
xdotool type --delay 20 "changed "; sleep 0.4
before=$(count "ui: text close asked")
k ctrl+w
sleep 1
tw_shot 06-close-asks
k Escape
tw_check "Ctrl+W on a changed file asks; Cancel keeps the tab" \
  bash -c "for _ in \$(seq 1 20); do [ \$(grep -c 'ui: text close asked README answer=3' '$LOG') -ge 1 ] && exit 0; sleep 0.25; done; exit 1"
focus_text '^README'
k ctrl+w
sleep 1
k alt+d
tw_check "Don't Save closes the tab" wait_log "ui: text close asked README answer=2"
tw_check "… one tab is left" wait_log "ui: tabs text window=1 tabs=1 current=0 bar=0 titles=long.txt"
tw_check "… and the file is as it was" bash -c "[ \"\$(cat '$F/README')\" = 'A readme without an extension.' ]"

# --- the place is remembered -----------------------------------------------------------------------------
focus_text '^long.txt'
k ctrl+Home
for _ in $(seq 1 6); do xdotool key Page_Down; sleep 0.1; done
sleep 0.4
k ctrl+w
tw_check "the last tab closed: the window closes" tw_gone '^long.txt' 5
pick long.txt
before=$(count "ui: text cursor long.txt")
k F4
wait_more "ui: text cursor long.txt" "$before"
line=$(last "ui: text cursor long.txt" | grep -o 'line=[0-9]*' | cut -d= -f2)
tw_check "the file opens again where it was left (line ${line:-?})" test "${line:-0}" -gt 100

# --- View › Word Wrap is kept ---------------------------------------------------------------------------
w=$(tw_wait_window '^long.txt' 10)
sleep 1.2
focus_text '^long.txt'
view=$(field "ui: text header" view)
before=$(count "ui: text view ")
click_at "${view%,*}" "${view#*,}"
sleep 0.5
tw_shot 07-view-menu
k Down; k Return   # the first entry: Word Wrap
tw_check "View › Word Wrap is taken" wait_more "ui: text view view_dynamic_word_wrap" "$before"
tw_check "… and kept in Panero's settings" bash -c "grep -A20 '^\[Text\]' '$XDG_CONFIG_HOME/panerorc' | grep -q '^Word Wrap='"
click_at "${view%,*}" "${view#*,}"
sleep 0.4
for _ in 1 2 3 4 5 6 7; do k Down; done; k Return   # past the three sizes: Show as Bytes
tw_check "View > Show as Bytes shows a text's bytes" wait_log "ui: text show as bytes=1 long.txt"
sleep 0.6; tw_shot 07b-as-bytes "$w"
click_at "${view%,*}" "${view#*,}"
sleep 0.4
k Down; k Return   # the only entry that is on
tw_check "… and again its text" wait_log "ui: text show as bytes=0 long.txt"
focus_text '^long.txt'
k ctrl+w

# --- a link opens the file it points to ------------------------------------------------------------------
pick link.txt
k F4
tw_check "a link opens the file it points to" wait_log "ui: text opened target.txt"
focus_text '^target.txt'
k ctrl+End
xdotool type --delay 20 "three"; sleep 0.3
k ctrl+s
tw_check "… saving it writes that file" wait_log "ui: text saved target.txt"
tw_check "… and the link stays a link" bash -c "[ -L '$F/link.txt' ] && grep -q three '$F/target.txt'"
k ctrl+w

# --- Markdown with its preview (F3) ------------------------------------------------------------------------
pick notes.md
k F3
tw_check "F3 on Markdown opens Panero Text" wait_log "ui: open text notes.md at=-"
tw_check "… with the formatted text beside it" wait_log "ui: text preview on"
w=$(tw_wait_window '^notes.md' 10)
sleep 1.2
tw_shot 08-markdown "$w"
focus_text '^notes.md'
k ctrl+Home
before=$(count "ui: text preview shows")
xdotool type --delay 20 "Typed here. "; sleep 0.3
tw_check "the preview follows typing" wait_more "ui: text preview shows" "$before"
preview=$(field "ui: text header" preview)
click_at "${preview%,*}" "${preview#*,}"
tw_check "the header's Preview turns it off" wait_log "ui: text preview off"
tw_shot 09-preview-off "$w"
click_at "${preview%,*}" "${preview#*,}"
focus_text '^notes.md'
k ctrl+z
sleep 0.4
k ctrl+w

# --- read only: a file the user cannot change, a large file ----------------------------------------------------
pick locked.txt
k F4
tw_check "a file the user cannot change opens read only" wait_log "ui: text read only locked.txt large=0"
w=$(tw_wait_window '^locked.txt' 10)
sleep 0.8
tw_shot 10-read-only "$w"
focus_text '^locked.txt'
xdotool type --delay 20 "no"; sleep 0.5
tw_check "… typing changes nothing" bash -c "[ \"\$(cat '$F/locked.txt')\" = 'This file is read only.' ] && ! grep -q 'titles=locked.txt •' '$LOG'"
k ctrl+w
pick big.log
k F4
tw_check "a file over 50 MB opens at once, as lines to read" wait_log "ui: text raw big.log mode=lines" 40
ms=$(last "ui: text raw big.log" | grep -o 'ms=[0-9]*' | cut -d= -f2)
echo "      big.log (52 MB) shown in ${ms:-?} ms"
tw_check "… within the budget" test "${ms:-999}" -le 300
w=$(tw_wait_window '^big.log' 10)
sleep 0.8
focus_text '^big.log'
k ctrl+End
k End
k ctrl+f
xdotool type --delay 20 "LARGE LOG"; sleep 0.2; k Return
tw_check "… Find works in it (capital and small letters alike)" wait_log "ui: text raw found at="
sleep 0.5
tw_shot 11-large "$w"
k Escape
focus_text '^big.log'
k ctrl+w

# --- Quick View's Open in Text continues at its line ------------------------------------------------------------
pick long.txt
before=$(count "ui: quick view footer")
k ctrl+q
tw_check "Quick View offers Open in Text for a text file" \
  bash -c "for _ in \$(seq 1 40); do grep 'ui: quick view actions' '$LOG' | tail -1 | grep -q 'actions open-text' && exit 0; sleep 0.25; done; exit 1"
wait_more "ui: quick view footer" "$before"
sleep 0.5
xdotool mousemove "$((MX + MWIDTH * 3 / 4))" "$((MY + MHEIGHT / 2))"; sleep 0.2
for _ in $(seq 1 12); do xdotool click 5; sleep 0.05; done
sleep 0.6
tw_shot 12-quick-view
open=$(last "ui: quick view footer" | grep -o 'open-text=[0-9,]*' | cut -d= -f2)
click_at "${open%,*}" "${open#*,}"
tw_check "Open in Text from Quick View" wait_log "ui: type action open-text on 1 files"
at=$(last "ui: open text long.txt at=" | grep -o 'at=[0-9-]*' | cut -d= -f2)
tw_check "… at the line Quick View showed (line ${at:-?})" test "${at:-0}" -gt 10 2>/dev/null
tw_check "… and the text continues there" wait_log "ui: text cursor long.txt line=${at:-x}$"
sleep 0.8
tw_shot 13-from-quick-view "$(text_window '^long.txt')"
focus_panel
k ctrl+q

# --- a binary file and the start page (panero --tool text) ------------------------------------------------------
tw_run --tool text "$F/data.bin"
tw_check "a file that is not text is shown as bytes" wait_log "ui: text raw data.bin mode=bytes"
sleep 0.8
focus_text '^data.bin'
before=$(count "ui: text raw found at=73")
k ctrl+f
xdotool type --delay 20 "0x 41 42"; sleep 0.2; k Return
tw_check "… Find takes bytes" wait_more "ui: text raw found at=73" "$before"
sleep 0.5
tw_shot 14-not-text "$(text_window 'data.bin')"
k Escape
k ctrl+w
tw_run --tool text
tw_check "without a file: the start page" wait_log "ui: text start open="
sleep 1
tw_shot 15-start-page "$(text_window 'Panero Text')"
tw_check "… lists the recent files" bash -c "grep -A3 '^\[Text\]' '$XDG_CONFIG_HOME/panerorc' >/dev/null; kreadconfig5 --file '$XDG_CONFIG_HOME/panerorc' --group Text --key 'Recent Files' | grep -q 'long.txt'"

tw_check "Panero is still running" tw_alive "$TW_PID"

# --- an editor program of the user's own takes F4 (Settings › General › Editor) ----------------
kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 10
printf '#!/bin/sh\nprintf "%%s\\n" "$@" > "$HOME/my-editor.args"\n' > "$TW_HOME/my-editor"
chmod +x "$TW_HOME/my-editor"
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group General --key Editor "$TW_HOME/my-editor"
tw_start --left="$F" --right="$R"
LOG="$TW_LOG"
MAIN=$(tw_main_window 20)
sleep 1.5
eval "$(xdotool getwindowgeometry --shell "$MAIN" | sed 's/^/M/')"
pick long.txt
k F4
tw_check "an editor program set in Settings takes F4" \
  bash -c "for _ in \$(seq 1 20); do grep -qx '$F/long.txt' '$TW_HOME/my-editor.args' 2>/dev/null && exit 0; sleep 0.25; done; exit 1"
tw_check "… and Panero Text is not opened" bash -c "! grep -q 'ui: open text' '$LOG'"
tw_finish
