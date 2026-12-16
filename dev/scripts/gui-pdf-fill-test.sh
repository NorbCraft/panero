#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Panero PDF's Fill & Sign (Phase 29, DOC-5/6/7, TOOLS-SPEC §2.2) in a private
# Xvfb session with a temporary HOME (lib/tool-window-test.sh). The form comes
# from panero-fixture-pdf --form (build the tests first).
#
# Fill: a line, a check box, a radio button, a list and a combo box. Sign: a
# drawn signature (kept readable by the user only), placed, moved and resized
# with its proportions kept; one from a photo through Panero's file chooser and
# the threshold slider, then removed with Delete. Notes: rectangle, arrow, a
# highlight over text, text and a note. The mode's Undo and Redo; Esc asks
# before leaving. Save: the values (qpdf --json), the notes as standard
# annotations, the signature drawn into the page (pdftoppm), the original in
# the Trash, Panero's Undo bringing it back. Nothing is printed and no other
# program is opened.
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup pdf-fill
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
FIXTURE="$TW_ROOT/build/bin/panero-fixture-pdf"
[ -x "$FIXTURE" ] || { echo "build the tests first: $FIXTURE"; tw_finish; exit 1; }
command -v qpdf >/dev/null || { echo "qpdf is needed (Fill & Sign signs with it)"; tw_finish; exit 1; }
F="$TW_HOME/files"
rm -rf "${F:?}" "${TW_HOME:?}/data/panero/signatures" "${TW_HOME:?}/data/Trash"
mkdir -p "$F" "$TW_HOME/originals"
QT_QPA_PLATFORM=offscreen "$FIXTURE" "$F/form.pdf" --form
cp "$F/form.pdf" "$TW_HOME/originals/form.pdf"
# a signature on paper, photographed: shaded paper, dark blue ink
convert -size 900x400 xc:'#e6e2da' -fill '#1a2a6c' -draw 'rectangle 150,190 700,215' -draw 'rectangle 300,120 325,280' \
  "$F/signature-photo.jpg"

last() { grep -oP "$1" "$TW_LOG" | tail -1; }
count() { grep -c "$1" "$TW_LOG"; }
wait_for() { # pattern [seconds]
  local i
  for ((i = 0; i < ${2:-10} * 4; i++)); do grep -q "$1" "$TW_LOG" && return 0; sleep 0.25; done
  return 1
}
wait_more() { # pattern count-before [seconds]
  local i
  for ((i = 0; i < ${3:-10} * 4; i++)); do [ "$(grep -c "$1" "$TW_LOG")" -gt "$2" ] && return 0; sleep 0.25; done
  return 1
}
click() { xdotool mousemove "${1%,*}" "${1#*,}" click 1; sleep "${2:-0.4}"; }
drag() { # from to, in steps as a hand would
  local x0=${1%,*} y0=${1#*,} x1=${2%,*} y1=${2#*,} i
  xdotool mousemove "$x0" "$y0" mousedown 1; sleep 0.2
  for i in 1 2 3 4 5 6 7 8; do xdotool mousemove $((x0 + (x1 - x0) * i / 8)) $((y0 + (y1 - y0) * i / 8)); sleep 0.04; done
  xdotool mouseup 1; sleep 0.4
}
key() { xdotool key --clearmodifiers "$@"; sleep 0.35; }
top() { "$TW_ROOT/dev/scripts/xfocus-top.sh" "${1:-}"; sleep 0.3; }
field() { last "pdf fill field $1 at=\K[0-9]+,[0-9]+"; }
tile() { last "pdf fill notes (.* )?$1=\K[0-9]+,[0-9]+"; }
segment() { last "pdf fill bar .*$1=\K[0-9]+,[0-9]+"; }
# a point on page 1 (normalized x y), from the last trace of its place on the screen
on_page() {
  local r; r=$(last 'pdf fill page 1=\K[0-9,]+'); IFS=, read -r px py pw ph <<<"$r"
  python3 -c "print('%d,%d' % ($px + $1 * $pw, $py + $2 * $ph))"
}

tw_start --tool pdf "$F/form.pdf"
w=$(tw_wait_window 'form.pdf' 15)
tw_check "the PDF window opens the form" test -n "$w"
wait_for "pdf header fill=" 10
click "$(last 'pdf header fill=\K[0-9]+,[0-9]+')" 1
tw_check "Fill & Sign opens with the form's 8 fields" wait_for "pdf fill fields 8"
sleep 0.5
tw_shot 01-fill "$w"

# ---- Fill
click "$(field name)"; key ctrl+a; xdotool type --delay 15 "Grace Hopper"; sleep 0.3
tw_check "typing into a line field" wait_for "pdf fill field name=Grace Hopper changed=1"
click "$(field agree)"
tw_check "a check box is ticked" wait_for "pdf fill field agree=on changed=2"
medium=$(grep -oP "pdf fill field size at=\K[0-9]+,[0-9]+" "$TW_LOG" | tail -1)
click "$medium"
tw_check "a radio button is chosen" wait_for "pdf fill field size=on changed=3"
c=$(field colours); click "$((${c%,*} - 50)),$((${c#*,} - 14))"
tw_check "a choice in a list" wait_for "pdf fill field colours=1 changed=4"
click "$(field country)" 0.8; key Down Return
tw_check "a choice in a combo box" wait_for "pdf fill field country=2 changed=5"
tw_shot 02-filled "$w"

# ---- Sign: draw one
click "$(segment sign)" 0.8
tw_check "the Sign tool" wait_for "pdf fill tool sign"
tw_shot 03-sign "$w"
wait_for "pdf fill sign draw=" 5
click "$(last 'pdf fill sign draw=\K[0-9]+,[0-9]+')" 1
tw_check "Draw… opens the signature pad" wait_for "pdf fill pad=" 5
IFS=, read -r px py pw ph <<<"$(last 'pdf fill pad=\K[0-9,]+')"
top
xdotool mousemove $((px + 60)) $((py + 110)) mousedown 1
for i in $(seq 0 30); do xdotool mousemove $((px + 60 + i * 11)) $((py + 110 - (i % 6) * 12)); sleep 0.02; done
xdotool mouseup 1; sleep 0.3
tw_shot 04-pad
click "$(last 'pdf fill pad=[0-9,]+ use=\K[0-9]+,[0-9]+')" 1
tw_check "the drawn signature is kept and put on the page" wait_for "pdf fill signature placed page=1"
sig_dir="$TW_HOME/data/panero/signatures"
tw_check "the signatures' folder is the user's only (700)" test "$(stat -c %a "$sig_dir")" = 700
tw_check "a signature file is the user's only (600)" bash -c "[ \"\$(stat -c %a '$sig_dir'/signature-*.png | sort -u)\" = 600 ]"
placed=$(grep "pdf fill signature placed" "$TW_LOG" | tail -1)
ctr=$(echo "$placed" | grep -oP 'centre=\K[0-9]+,[0-9]+'); cor=$(echo "$placed" | grep -oP 'corner=\K[0-9]+,[0-9]+')
drag "$ctr" "$((${ctr%,*} + 40)),$((${ctr#*,} + 200))"
tw_check "the signature is moved with the mouse" wait_for "pdf fill moved page=1"
cor="$((${cor%,*} + 40)),$((${cor#*,} + 200))"
drag "$cor" "$((${cor%,*} - 50)),${cor#*,}"
tw_check "it is resized by its corner" wait_for "pdf fill resized page=1"
ratio() { echo "$1" | grep -oP 'area=\K[0-9.,]+' | awk -F, '{ printf "%.3f", $3 / $4 }'; }
before=$(ratio "$placed"); after=$(ratio "$(grep 'pdf fill resized' "$TW_LOG" | tail -1)")
tw_check "resizing keeps its proportions ($before, $after)" python3 -c "import sys; sys.exit(abs($before - $after) > 0.03 * $before)"
tw_shot 05-signed "$w"

# ---- Sign: from a photo, then Delete takes it off the page
n=$(count "pdf fill signature placed")
click "$(last 'pdf fill sign .*photo=\K[0-9]+,[0-9]+')" 1
tw_check "From a Photo… opens Panero's file chooser" wait_for "ui: chooser open title=Signature From a Photo" 5
key ctrl+l; xdotool type --delay 10 "$F/signature-photo.jpg"; key Return
tw_check "the photo is shown with the threshold slider" wait_for "pdf fill threshold slider=" 8
sleep 0.4; tw_shot 06-photo
click "$(last 'pdf fill threshold slider=[0-9,]+ width=[0-9]+ use=\K[0-9]+,[0-9]+')" 1.5
tw_check "the signature from the photo is kept and put on the page" wait_more "pdf fill signature placed" "$n" 8
tw_check "two signatures are kept" test "$(ls "$sig_dir" | wc -l)" = 2
xdotool windowfocus "$w" 2>/dev/null; sleep 0.2
key Delete
tw_check "Delete takes the selected signature off the page" wait_for "pdf fill removed items=1"

# ---- Notes
click "$(segment notes)" 0.8
wait_for "pdf fill notes " 5
click "$(tile 3)"; drag "$(on_page 0.58 0.12)" "$(on_page 0.9 0.22)"
tw_check "a rectangle" wait_for "pdf fill note rectangle page=1"
click "$(tile 2)"; drag "$(on_page 0.58 0.55)" "$(on_page 0.9 0.6)"
tw_check "an arrow" wait_for "pdf fill note arrow page=1"
# "Name" sits at 72 pt from the left, its baseline 82 pt from the top
click "$(tile 0)"; drag "$(on_page 0.115 0.095)" "$(on_page 0.2 0.095)"
tw_check "a highlight over the selected text" wait_for "pdf fill note highlight page=1 lines=1"
click "$(tile 5)"; click "$(on_page 0.6 0.7)" 0.6
xdotool type --delay 15 "Approved"; key Return
tw_check "text on the page" wait_for "pdf fill note text page=1 text=Approved"
click "$(tile 1)"; click "$(on_page 0.85 0.3)" 1
tw_check "a note asks for its text" wait_for "pdf fill note text field=" 5
top; xdotool type --delay 15 "Please check"
click "$(last 'pdf fill note text field=[0-9,]+ done=\K[0-9]+,[0-9]+')" 0.6
tw_check "a note" wait_for "pdf fill note note page=1"
tw_shot 07-notes "$w"

# ---- the mode's Undo and Redo, and Esc
click "$(tile -1)"; click "$(on_page 0.5 0.95)"
key ctrl+z
tw_check "Undo takes the last note away" wait_for "pdf fill undo items=5"
key ctrl+shift+z
tw_check "Redo puts it back" wait_for "pdf fill redo items=6"
key Escape; sleep 0.5; top; key Escape; sleep 0.5
tw_check "Esc asks before leaving unsaved work; Keep Working stays" bash -c "! grep -q 'pdf fill off' '$TW_LOG'"

# ---- Save
xdotool windowfocus "$w" 2>/dev/null; sleep 0.2
click "$(segment save)" 0.5
tw_check "Save writes, checks and replaces the file" wait_for "pdf fill saved" 15
tw_check "the original is in the Trash" cmp -s "$TW_HOME/data/Trash/files/form.pdf" "$TW_HOME/originals/form.pdf"
sleep 1; tw_shot 08-saved "$w"
values=$(qpdf --json --json-key=acroform "$F/form.pdf" | python3 -I -c '
import json, sys
for f in json.load(sys.stdin)["acroform"]["fields"]:
    print(f["fullname"], f.get("value"))')
echo "$values" | sed 's/^/      /'
tw_check "the values are in the file" bash -c "echo '$values' | grep -qx 'name u:Grace Hopper' && echo '$values' | grep -qx 'agree /Yes' \
  && echo '$values' | grep -qx 'size /M' && echo '$values' | grep -qx 'country u:Slovenia' && echo '$values' | grep -qx 'colours u:Green'"
kinds=$(qpdf --qdf --object-streams=disable "$F/form.pdf" - | grep -aoP '/Subtype /(Square|Line|Highlight|FreeText|Text)\b' | sort | uniq -c | tr -s ' ')
echo "$kinds" | sed 's/^/      /'
tw_check "the notes are standard annotations (square, line, highlight, free text, text)" bash -c \
  "for k in Square Line Highlight FreeText Text; do echo '$kinds' | grep -q \"1 /Subtype /\$k\$\" || exit 1; done"
# the signature is drawn into the page: dark ink where it was put, none there before
area=$(grep 'pdf fill resized' "$TW_LOG" | tail -1 | grep -oP 'area=\K[0-9.,]+')
dark() { # pdf: the darkest grey (0-1) in the signature's place on page 1
  pdftoppm -r 72 -f 1 -l 1 -png "$1" "$TW_HOME/page" && python3 -I - "$TW_HOME/page-1.png" "$area" <<'PY'
import subprocess, sys
x, y, w, h = (float(v) for v in sys.argv[2].split(","))
crop = "%dx%d+%d+%d" % (w * 612, h * 792, x * 612, y * 792)
print(subprocess.run(["convert", sys.argv[1], "-crop", crop, "-colorspace", "gray", "-format", "%[fx:minima]", "info:"],
                     capture_output=True, text=True).stdout.strip())
PY
}
now=$(dark "$F/form.pdf"); then=$(dark "$TW_HOME/originals/form.pdf")
tw_check "the signature is part of the page ($then before, $now after)" python3 -c "import sys; sys.exit(not ($now < 0.5 and $then > 0.9))"

# ---- Panero's Undo brings the original back
xdotool windowfocus "$w" 2>/dev/null; sleep 0.2
key ctrl+z
tw_check "Panero's Undo puts the original back" bash -c "for _ in \$(seq 1 20); do cmp -s '$F/form.pdf' '$TW_HOME/originals/form.pdf' && exit 0; sleep 0.25; done; exit 1"

# ---- leaving without changes asks nothing
click "$(last 'pdf header fill=\K[0-9]+,[0-9]+')" 1
n=$(count "pdf fill off")
key Escape
tw_check "Esc leaves Fill & Sign at once when nothing changed" wait_more "pdf fill off" "$n" 3

tw_close "$w"
tw_finish
