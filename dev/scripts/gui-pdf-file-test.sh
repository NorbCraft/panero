#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# A PDF that is open while something happens to its file (review 3-5, 3-10), and other
# cases about the file itself (review part 5):
#   changed   another program writes a new version: Pages, Fill & Sign and Print read it
#             again first, so Save never puts the old pages over it. The file is gone:
#             the window says so.
#   readonly  a file whose permissions say "no changes" is not replaced.
#   print     the window is closed at once after Print: the printer still gets the PDF, a
#             protected one as an opened copy that is deleted afterwards; a refusal is said
#             (6-4). lp is a stub, nothing is printed.
#   recent    a recent file on a drive that does not answer holds up nothing (6-5).
#   slow      Print and Pages on a drive that answers late: the window works meanwhile (3-16).
#   signed    a digitally signed PDF: asked before it is changed; a copy is the way on (6-9).
#   shared    form fields of one name hold one value (6-7).
#   open      why a file does not open; a PDF that comes while another asks for its password
#             has its own tab; an e-mail link asks about an e-mail (6-16).
#   extract   Extract Pages leaves the bookmarks and the attached files of the whole PDF out,
#             and says so (6-16).
#
#   dev/scripts/gui-pdf-file-test.sh [changed|readonly|print|recent|slow|signed|shared|open|extract]   (default: all)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
CASES=${1:-changed readonly print recent slow signed shared open extract}
tw_setup "pdffile-${1:-all}"
command -v qpdf >/dev/null || { echo "qpdf is needed (Pages saves with it)"; tw_finish; exit 1; }
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_PRINT_NO_PRINTERS=1
F="$TW_HOME/files"; rm -rf "$F"; mkdir -p "$F"; T="$XDG_DATA_HOME/Trash/files"
python3 -I - "$TW_HOME" <<'PY'
import sys
from PIL import Image
for count in (5, 12):
    pages = [Image.new('L', (420, 594), 255 - 5 * i) for i in range(count)]
    pages[0].save(f'{sys.argv[1]}/pages-{count}.pdf', save_all=True, append_images=pages[1:])
PY

key() { xdotool key --clearmodifiers "$@"; sleep 0.4; }
soon() { local n=$(( $1 * 5 )); shift; while (( n-- > 0 )); do "$@" 2>/dev/null && return 0; sleep 0.2; done; return 1; }
seen() { grep -aq "ui: $1" "$TW_LOG"; }
times() { grep -ac "ui: $1" "$TW_LOG"; }
more() { [ "$(times "$1")" -gt "$2" ]; }
pages() { qpdf --show-npages "$1" 2>/dev/null; }
have() { [ "$(pages "$1")" = "$2" ]; }
last() { grep -aoP "ui: $1" "$TW_LOG" | tail -1; }
click() { xdotool mousemove "${1%,*}" "${1#*,}" click 1; sleep "${2:-0.4}"; }
focus() { W=$(tw_wait_window "$1" 10); [ -n "$W" ] || return 1; xdotool windowraise "$W"; sleep 0.3; xdotool windowfocus "$W"; sleep 0.4; }
doc() { tw_start --tool pdf "$1"; focus "^$(basename "$1")" && soon 8 seen "pdf header fill="; sleep 0.8; }
# another program's new version: written beside the file, then renamed over it
replace() { cp "$1" "$2.new"; mv "$2.new" "$2"; }
pages_mode() { "$TW_STAGE/usr/bin/panero" --tool pdf --position pages "$1" >/dev/null 2>&1; }
window() { [ -n "$(tw_wait_window "$1" "${2:-6}")" ]; }
stop() { kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 8 || kill -9 "$TW_PID" 2>/dev/null; }

case_changed() {
  cp "$TW_HOME/pages-5.pdf" "$F/report.pdf"
  doc "$F/report.pdf"
  replace "$TW_HOME/pages-12.pdf" "$F/report.pdf"
  pages_mode "$F/report.pdf"; focus '^report'
  tw_check "changed: Pages shows the new version's 12 pages" soon 8 seen "pdf pages on pages=12"
  tw_shot changed-1 "$W"
  key Home; key Delete; key ctrl+s; soon 10 seen "pdf pages saved"
  tw_check "changed: one page out of 12, not of the old 5" have "$F/report.pdf" 11
  soon 5 more "pdf opened" 2; sleep 0.6
  # Fill & Sign
  replace "$TW_HOME/pages-5.pdf" "$F/report.pdf"
  click "$(last 'pdf header fill=\K[0-9]+,[0-9]+')" 1
  tw_check "changed: Fill & Sign reads the new version, too" soon 8 seen "pdf fill on pages=5"
  tw_shot changed-2 "$W"
  key Escape; sleep 0.6
  # Print
  replace "$TW_HOME/pages-12.pdf" "$F/report.pdf"
  local n; n=$(times "pdf opened")
  key ctrl+p
  tw_check "changed: Print, too" soon 8 more "pdf opened" "$n"
  tw_check "changed: … all 12 pages" soon 5 bash -c "grep -a 'ui: pdf print state' '$TW_LOG' | tail -1 | grep -q 'pages=12'"
  key Escape; sleep 0.6
  # nothing changed: nothing is read again
  n=$(times "pdf opened"); click "$(last 'pdf header fill=\K[0-9]+,[0-9]+')" 1; soon 5 more "pdf fill on" 1
  tw_check "changed: the same version is not read again" [ "$(times "pdf opened")" = "$n" ]
  key Escape; sleep 0.6
  rm "$F/report.pdf"; click "$(last 'pdf header fill=\K[0-9]+,[0-9]+')" 1
  tw_check "changed: the file is gone: the window says so" soon 5 seen "pdf file gone report.pdf"
  tw_check "changed: … and starts nothing" [ "$(times "pdf fill on")" = 2 ]
  tw_shot changed-3
  stop
}

case_readonly() {
  cp "$TW_HOME/pages-5.pdf" "$F/ro.pdf"; chmod 444 "$F/ro.pdf"
  doc "$F/ro.pdf"
  pages_mode "$F/ro.pdf"; focus '^ro'; soon 8 seen "pdf pages on pages=5"
  key Home; key Delete; key ctrl+s; sleep 2
  tw_shot readonly-1
  tw_check "readonly: Pages says why it cannot save" seen "pdf pages error .*read-only"
  tw_check "readonly: … it does not change the file" have "$F/ro.pdf" 5
  tw_check "readonly: … nothing went to the Trash" [ ! -e "$T/ro.pdf" ]
  stop
}

# lp takes 3 seconds and then keeps what it got (lp-fail: it refuses)
stub_lp() {
  mkdir -p "$TW_HOME/stubs" "$TW_HOME/tmp"
  cat > "$TW_HOME/stubs/lp" <<STUB
#!/bin/sh
printf '%s\n' "\$*" >> "$TW_HOME/lp-calls.txt"
sleep 3
for last; do :; done
cp "\$last" "$TW_HOME/lp-last.pdf" 2>/dev/null || { echo "lp: the file is gone" >&2; exit 1; }
if [ -e "$TW_HOME/lp-fail" ]; then echo "lp: The printer is locked in the cellar." >&2; exit 1; fi
echo "request id is Office-42 (1 file(s))"
STUB
  chmod +x "$TW_HOME/stubs/lp"; : > "$TW_HOME/lp-calls.txt"; rm -f "$TW_HOME/lp-last.pdf" "$TW_HOME/lp-fail"
  export PATH="$TW_HOME/stubs:$PATH" PANERO_PRINT_TEST_PRINTERS="Office|duplex|A4,Letter" TMPDIR="$TW_HOME/tmp"
  unset PANERO_PRINT_NO_PRINTERS
}

# prints the open PDF and closes its window at once
print_and_close() {
  key ctrl+p; soon 8 bash -c "grep -a 'ui: pdf print state' '$TW_LOG' | tail -1 | grep -q ' ok=1'"
  xdotool key ctrl+p; sleep "${1:-0.1}"; xdotool key ctrl+w
}

case_print() {
  stub_lp
  qpdf --allow-weak-crypto --encrypt Schlüssel owner 128 --use-aes=y -- "$TW_HOME/pages-5.pdf" "$F/locked.pdf"
  tw_start --tool pdf "$F/locked.pdf"
  tw_wait_window 'locked.* is protected' 8 >/dev/null; "$TW_ROOT/dev/scripts/xfocus-top.sh" 'is protected'; sleep 0.4
  xdotool type --delay 30 Schl; xdotool key udiaeresis; xdotool type --delay 30 ssel; key Return
  tw_check "print: a password with ü opens the older kind of protection" soon 8 seen "pdf opened locked.pdf status=0"
  if ! focus '^locked'; then stop; return; fi
  sleep 0.8
  print_and_close
  sleep 1; tw_shot print-1
  tw_check "print: the window is closed, Panero still sends the PDF" kill -0 "$TW_PID"
  tw_check "print: lp got the opened copy" soon 10 bash -c "qpdf --show-encryption '$TW_HOME/lp-last.pdf' | grep -q 'not encrypted'"
  tw_check "print: … all of it" have "$TW_HOME/lp-last.pdf" 5
  tw_check "print: then Panero ends by itself" tw_wait_exit "$TW_PID" 10
  tw_check "print: no copy stays behind" bash -c "[ -z \"\$(ls '$TW_HOME/tmp' | grep panero-print)\" ]"
  # lp refuses when nobody is there any more
  touch "$TW_HOME/lp-fail"; cp "$TW_HOME/pages-5.pdf" "$F/refused.pdf"
  doc "$F/refused.pdf"
  print_and_close 0.5
  tw_check "print: a refusal is said although the window is closed" test -n "$(tw_wait_window 'refused.* was not printed' 12)"
  tw_shot print-2
  "$TW_ROOT/dev/scripts/xfocus-top.sh" 'was not printed'; key Return
  tw_check "print: … and Panero ends when it is read" tw_wait_exit "$TW_PID" 10
  kill -0 "$TW_PID" 2>/dev/null && stop
}

case_recent() {
  local slow lib took start; slow=$(mktemp -d /tmp/panero-recent.XXXXXX); mkdir -p "$slow/panero-slow"
  cp "$TW_HOME/pages-5.pdf" "$slow/panero-slow/old.pdf"; cp "$TW_HOME/pages-12.pdf" "$F/new.pdf"
  kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group PDF --key "Recent Files" "$slow/panero-slow/old.pdf,$slow/panero-slow/gone.pdf,$F/new.pdf"
  lib=$(tw_shim slowstat); PANERO_SLOWSTAT_MS=4000
  export PANERO_SLOWSTAT_MS
  start=$(date +%s%N)
  LD_PRELOAD="$lib" tw_start --tool pdf "$F/new.pdf"
  tw_check "recent: the PDF opens" soon 25 seen "pdf opened new.pdf status=0"
  took=$(( ($(date +%s%N) - start) / 1000000 ))
  tw_check "recent: … without waiting for a drive that does not answer (${took} ms)" [ "$took" -lt 3500 ]
  stop
  start=$(date +%s%N)
  LD_PRELOAD="$lib" tw_start --tool pdf
  tw_check "recent: the start page" soon 25 seen "pdf recent"
  took=$(( ($(date +%s%N) - start) / 1000000 ))
  tw_check "recent: … is there at once (${took} ms)" [ "$took" -lt 3500 ]
  focus '^Panero PDF'; tw_shot recent-1 "$W"
  tw_check "recent: a file that is gone leaves the list when Panero knows" soon 15 seen "pdf recent 2"
  tw_shot recent-2 "$W"
  stop; rm -rf "$slow"
}

case_slow() {
  local slow lib n; slow=$(mktemp -d /tmp/panero-slow-pdf.XXXXXX); mkdir -p "$slow/panero-slow"
  cp "$TW_HOME/pages-12.pdf" "$slow/panero-slow/far.pdf"
  lib=$(tw_shim slowstat); export PANERO_SLOWSTAT_MS=600 PANERO_SLOWSTAT_WHEN="$slow/now" PANERO_SLOWSTAT_LOG="$slow/waited"
  waited() { local w; w=$(wc -l 2>/dev/null <"$slow/waited" || echo 0); rm -f "$slow/waited"; [ "$w" = 0 ] || { echo "  the window waited $w times"; false; }; }
  LD_PRELOAD="$lib" tw_start --tool pdf "$slow/panero-slow/far.pdf"; focus '^far' && soon 8 seen "pdf header fill="; sleep 0.8
  touch "$slow/now" # from here on the drive takes 0.6 s for each look at the file
  n=$(times "pdf page 12"); xdotool key ctrl+p; sleep 0.2; xdotool key End
  tw_check "slow: Print waits for the drive, the window goes on" bash -c "for _ in 1 2 3 4 5; do [ \$(grep -ac 'ui: pdf page 12' '$TW_LOG') -gt $n ] && exit 0; sleep 0.2; done; exit 1"
  tw_check "slow: … then Print is there" soon 15 seen "pdf print state"
  tw_check "slow: … and the window never waited for the drive" waited
  key Escape; sleep 0.8; click "$(last 'pdf header pages=\K[0-9]+,[0-9]+')" 0.2
  tw_check "slow: Pages opens on it" soon 15 seen "pdf pages on pages=12"
  tw_check "slow: … and the window never waited for that" waited
  key Home; key Delete; key ctrl+s; soon 40 seen "pdf pages saved"
  tw_check "slow: Pages saves on it" test "$(qpdf --show-npages "$slow/panero-slow/far.pdf")" = 11
  tw_check "slow: … and the window never waited" waited
  rm -f "$slow/now"; stop; rm -rf "$slow"; unset PANERO_SLOWSTAT_MS PANERO_SLOWSTAT_WHEN PANERO_SLOWSTAT_LOG
}

case_signed() {
  "$TW_ROOT/build/bin/panero-fixture-pdf" "$F/contract.pdf" --signature
  local sum before; sum=$(sha256sum < "$F/contract.pdf")
  doc "$F/contract.pdf"
  click "$(last 'pdf header fill=\K[0-9]+,[0-9]+')" 1; soon 8 seen "pdf fill fields 1"; sleep 0.5
  click "$(last 'pdf fill field remark at=\K[0-9]+,[0-9]+')"; xdotool type --delay 15 "seen"; key ctrl+s
  tw_check "signed: Save asks first" test -n "$(tw_wait_window 'contract.* is digitally signed' 6)" || { stop; return; }
  tw_shot signed-1
  "$TW_ROOT/dev/scripts/xfocus-top.sh" 'digitally signed'; key Escape
  sleep 0.5
  tw_check "signed: Cancel writes nothing" bash -c "[ '$sum' = \"\$(sha256sum < '$F/contract.pdf')\" ] && ! grep -aq 'pdf fill save ' '$TW_LOG'"
  focus '^contract'; key ctrl+s; tw_wait_window 'digitally signed' 6 >/dev/null
  "$TW_ROOT/dev/scripts/xfocus-top.sh" 'digitally signed'; key Return
  tw_wait_window 'Save a Copy' 6 >/dev/null; sleep 0.4; tw_shot signed-2
  "$TW_ROOT/dev/scripts/xfocus-top.sh" 'Save a Copy'; key Return
  tw_check "signed: Enter saves a copy" soon 8 seen "pdf fill saved a copy .*contract copy.pdf"
  tw_check "signed: … with the change" bash -c "qpdf --json '$F/contract copy.pdf' | grep -q '\"u:seen\"\|\"seen\"'"
  tw_check "signed: … the signed PDF is as it was" [ "$sum" = "$(sha256sum < "$F/contract.pdf")" ]
  tw_check "signed: … and the copy is shown" soon 8 seen "pdf opened contract copy.pdf status=0"
  sleep 0.8; tw_shot signed-3
  # Pages, and "Change This PDF"
  pages_mode "$F/contract.pdf"; focus '^contract'; soon 8 seen "pdf pages on pages=1"; sleep 0.4
  key Home; key ctrl+r; key ctrl+s
  tw_check "signed: Pages asks, too" test -n "$(tw_wait_window 'digitally signed' 6)"
  "$TW_ROOT/dev/scripts/xfocus-top.sh" 'digitally signed'; key shift+Tab; tw_shot signed-4; key Return
  tw_check "signed: Change This PDF changes it" soon 8 seen "pdf pages saved 1 pages"
  tw_check "signed: … the file is another one now" [ "$sum" != "$(sha256sum < "$F/contract.pdf")" ]
  stop
}

case_shared() {
  "$TW_ROOT/build/bin/panero-fixture-pdf" "$F/shared.pdf" --shared
  doc "$F/shared.pdf"
  click "$(last 'pdf header fill=\K[0-9]+,[0-9]+')" 1; soon 8 seen "pdf fill fields 7"; sleep 0.8
  local boxes yes no
  boxes=$(grep -aoP 'pdf fill field married at=\K[0-9]+,[0-9]+' "$TW_LOG" | sort -u -t, -k2,2n -k1,1n | head -2)
  yes=$(sed -n 1p <<<"$boxes"); no=$(sed -n 2p <<<"$boxes")
  click "$yes"; click "$no"
  tw_check "shared: No is ticked" soon 3 seen "pdf fill field married=on"
  tw_shot shared-1 "$W"
  click "$(grep -aoP 'pdf fill field name at=\K[0-9]+,[0-9]+' "$TW_LOG" | sort -u -t, -k2,2n | head -1)"
  xdotool type --delay 15 "Anna"; key ctrl+s
  tw_check "shared: Save writes it" soon 10 seen "pdf fill saved"
  qpdf --qdf --object-streams=disable "$F/shared.pdf" "$TW_HOME/shared-plain.pdf" 2>/dev/null
  tw_check "shared: married is No, Yes is off" bash -c "grep -a -A6 '/T (married)' '$TW_HOME/shared-plain.pdf' | grep -q '/V /No' || pdftotext -v 2>&1 | grep -q none"
  pdftoppm -r 72 -png "$F/shared.pdf" "$TW_HOME/shared"
  dark() { convert "$1" -crop "$2" -colorspace Gray -format '%[fx:minima<0.4]' info:; }
  tw_check "shared: the page shows No only" [ "$(dark "$TW_HOME/shared-1.png" 14x14+103+283)$(dark "$TW_HOME/shared-1.png" 14x14+203+283)$(dark "$TW_HOME/shared-2.png" 14x14+103+283)" = 010 ]
  tw_check "shared: the name typed on page 1 is on page 2 as well" [ "$(dark "$TW_HOME/shared-1.png" 60x16+101+82)$(dark "$TW_HOME/shared-2.png" 60x16+101+82)" = 11 ]
  stop
}

# a one-page PDF with a link over the whole page
link_pdf() { # file, address
  python3 -I - "$1" "$2" <<'PY'
import sys
parts = [b"<</Type/Catalog/Pages 2 0 R>>", b"<</Type/Pages/Kids[3 0 R]/Count 1>>",
         b"<</Type/Page/Parent 2 0 R/MediaBox[0 0 400 300]/Annots[4 0 R]>>",
         b"<</Type/Annot/Subtype/Link/Rect[0 0 400 300]/A<</S/URI/URI(" + sys.argv[2].encode() + b")>>>>"]
out, places = b"%PDF-1.4\n", []
for number, part in enumerate(parts, 1):
    places.append(len(out))
    out += b"%d 0 obj\n%s\nendobj\n" % (number, part)
start = len(out)
out += b"xref\n0 5\n0000000000 65535 f \n" + b"".join(b"%010d 00000 n \n" % p for p in places)
out += b"trailer\n<</Size 5/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n" % start
open(sys.argv[1], "wb").write(out)
PY
}

case_open() {
  local other="$TW_STAGE/usr/bin/panero"
  cp "$TW_HOME/pages-5.pdf" "$F/good.pdf"; : > "$F/empty.pdf"; mkdir -p "$F/folder.pdf"; head -c 5000 /dev/urandom > "$F/broken.pdf"
  cp "$F/good.pdf" "$F/secret.pdf"; chmod 000 "$F/secret.pdf"
  doc "$F/good.pdf"
  why() { # file, the reason
    "$other" --tool pdf "$F/$1.pdf" >/dev/null 2>&1
    tw_check "open: $1: $2" soon 6 seen "pdf not opened: $2"
  }
  why empty "The file is empty."
  sleep 0.4; tw_shot open-empty
  why folder "It is a folder."
  why secret "You do not have permission to read it."
  why gone "It is not there any more."
  why broken "It is not a PDF file, or it is damaged."
  chmod 600 "$F/secret.pdf"; stop

  qpdf --encrypt pass pass 256 -- "$TW_HOME/pages-12.pdf" "$F/protected.pdf"
  tw_start --tool pdf "$F/protected.pdf"; window 'is protected'; sleep 0.5
  "$other" --tool pdf "$F/good.pdf" >/dev/null 2>&1; soon 5 seen "pdf opened good.pdf"; sleep 0.8
  tw_shot open-asked
  focus 'is protected'; xdotool type pass; key Return
  tw_check "open: the protected PDF opens after its password" soon 6 seen "pdf opened protected.pdf status=0 pages=12"
  sleep 0.8; tw_shot open-both
  tw_check "open: … and the PDF that came meanwhile has a tab of its own" \
    bash -c "grep -a 'ui: tabs pdf' '$TW_LOG' | tail -1 | grep 'tabs=2' | grep 'protected.pdf' | grep -q 'good.pdf'"
  stop

  link_pdf "$F/letter.pdf" "mailto:anna@example.org"
  doc "$F/letter.pdf"; click "$(xdotool getwindowgeometry --shell "$W" | awk -F= '{v[$1]=$2} END {print v["X"]+v["WIDTH"]/2 "," v["Y"]+v["HEIGHT"]/2}')"
  tw_check "open: an e-mail link asks about an e-mail" window '^Write an e-mail'
  sleep 0.3; tw_shot open-mail; focus '^Write an e-mail'; key Escape
  stop
}

case_extract() {
  mkdir -p "$TW_HOME/made"; python3 -I "$TW_ROOT/dev/scripts/make-test-pdfs.py" "$TW_HOME/made"
  echo "salaries" > "$TW_HOME/private.txt"
  qpdf "$TW_HOME/made/text.pdf" --add-attachment "$TW_HOME/private.txt" -- "$F/report.pdf"
  tw_check "extract: the PDF has bookmarks and a file" bash -c "qpdf --qdf --object-streams=disable '$F/report.pdf' - 2>/dev/null | grep -aq '/Outlines' && qpdf --list-attachments '$F/report.pdf' | grep -q private"
  doc "$F/report.pdf"; pages_mode "$F/report.pdf"; soon 8 seen "pdf pages on"; focus '^report'; sleep 0.6
  key Home; key ctrl+e; focus '^Extract 1 Page'
  tw_check "extract: the pop-up says what stays behind" soon 4 seen "pdf pages new files what=1 page, without the bookmarks and the attached files"
  tw_shot extract-1; key Return
  tw_check "extract: one page is written" soon 8 have "$F/report page 1.pdf" 1
  tw_check "extract: … without the bookmarks" bash -c "! qpdf --qdf --object-streams=disable '$F/report page 1.pdf' - 2>/dev/null | grep -aq '/Outlines'"
  tw_check "extract: … and without the attached file" bash -c "! qpdf --list-attachments '$F/report page 1.pdf' | grep -q private"
  tw_check "extract: the page is the one of the PDF" bash -c "[ \"\$(pdftotext -l 1 '$F/report.pdf' -)\" = \"\$(pdftotext '$F/report page 1.pdf' -)\" ]"
  stop
}

for c in $CASES; do "case_$c"; done
tw_finish
