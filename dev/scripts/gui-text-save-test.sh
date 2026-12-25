#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: saving in Panero Text (review 3-1, 3-3, 3-4, 7-4, 7-7, 7-13, 7-14, 7-16).
#
#   bytes    a save changes what was typed and nothing else: no line break added, spaces at
#            the end of a line kept, a byte-order mark, UTF-16, old encodings, line ends
#            (a file that has several kinds says so); the file's links stay links; a pipe
#            is refused, a long line opens in full or read only, never cut.
#   full     the disk is full (lib/shims/fulldisk.c): the file on the disk stays as it was,
#            the popup says so, Save a Copy… saves the text elsewhere; also for a file that
#            must be written in place (it has a second name).
#   outside  another program changes, replaces or deletes the open file: read again while
#            nothing was typed, else asked before Save, and that version goes to the Trash.
#   crash    Panero ends unexpectedly after a save: what was typed since is offered again.
#
#   dev/scripts/gui-text-save-test.sh bytes|full|outside|crash   (pictures: build/text-save-*-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
PART=${1:-bytes}
tw_setup "text-save-$PART"
unset SESSION_MANAGER
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1
F="$TW_HOME/files"; rm -rf "$F" "$TW_HOME/FULLDISK"; mkdir -p "$F"
TRASH="$XDG_DATA_HOME/Trash/files"
k() { xdotool key --clearmodifiers "$@"; sleep "${KS:-0.3}"; }
ty() { xdotool type --delay 20 "$1"; sleep 0.4; }
seen() { grep -ac -- "$1" "$TW_LOG"; }
wait_more() { # pattern before-count [tenths of a second]
  local i
  for ((i = 0; i < ${3:-60}; i++)); do [ "$(seen "$1")" -gt "$2" ] && return 0; sleep 0.1; done; return 1
}
wait_file() { # file text: the file has the text within 5 seconds
  local i
  for ((i = 0; i < 50; i++)); do grep -aq -- "$2" "$1" 2>/dev/null && return 0; sleep 0.1; done; return 1
}
front() { # title: this text window gets the keys
  W=$(tw_wait_window "$1" 10); [ -n "$W" ] || return 1
  xdotool windowraise "$W" 2>/dev/null; xdotool mousemove 500 400; sleep 0.2; xdotool windowfocus "$W" 2>/dev/null; sleep 0.3
}
save() { # name: Ctrl+S, waits for the trace
  local before; before=$(seen "ui: text saved $1"); k ctrl+s; wait_more "ui: text saved $1" "$before"
}

if [ "$PART" = bytes ]; then
  python3 -I - "$F" <<'P'
import sys
d = sys.argv[1] + "/"
def w(n, b): open(d + n, "wb").write(b)
w("t01-no-newline.txt", b"one\ntwo\nthree")
w("t02-mixed.txt", b"one\r\ntwo\nthree\r\nfour\n")
w("t03-crlf.txt", b"one\r\ntwo\r\n")
w("t04-bom.txt", b"\xef\xbb\xbfone\ntwo\n")
w("t05-latin.txt", "Gr\xfc\xdfe aus Wien\nsch\xf6n\n".encode("latin-1"))
w("t06-spaces.md", b"line with break  \nnext\t \nend\n")
w("t07-cr.txt", b"one\rtwo\rthree\r")
w("t08-utf16.txt", "\ufeffGr\xfc\xdfe\r\nzwei\r\n".encode("utf-16-le"))
w("t09-long.json", b'{"list": [' + b", ".join(b'"entry number %05d"' % i for i in range(9000)) + b"]}\n")
w("t10-link-target.txt", b"one\ntwo\n")
P
  chmod 640 "$F/t01-no-newline.txt"
  ln -s t10-link-target.txt "$F/t11-link.txt"
  cp -a "$F" "$TW_HOME/orig"
  mkfifo "$F/t12-pipe.txt"
  tw_start --tool text "$F/t01-no-newline.txt"
  tw_wait_window '^t01' 20 >/dev/null; sleep 1
  for f in "$F"/t0[1-8]* "$F/t11-link.txt"; do
    n=$(basename "$f"); [ "$n" = t11-link.txt ] && n=t10-link-target.txt
    "$TW_STAGE/usr/bin/panero" --tool text "$f" >/dev/null 2>&1; front "^$n"
    k ctrl+Home; ty Q; save "$n" || echo "NOTE  $n: no trace of a save"
  done
  tw_shot last "$W"
  python3 -I - "$TW_HOME" > "$TW_HOME/compare.txt" <<'P'
import os, sys
h = sys.argv[1]
def r(p): return open(p, "rb").read()
for n in sorted(os.listdir(h + "/orig")):
    a, b = r(h + "/orig/" + n), r(h + "/files/" + n)
    q = "Q".encode("utf-16-le") if "utf16" in n else b"Q"
    if "mixed" in n: a = a.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
    print(n, "same" if a == b else "typed" if b.replace(q, b"", 1) == a else "OTHER %r" % b[:80])
P
  sed 's/^/      /' "$TW_HOME/compare.txt"
  is() { grep -qx -- "$1 $2" "$TW_HOME/compare.txt"; }
  tw_check "no line break is added at the end of the file" is t01-no-newline.txt typed
  tw_check "the file keeps its permissions" test "$(stat -c %a "$F/t01-no-newline.txt")" = 640
  tw_check "several kinds of line ends: said when it opens" grep -aq "ui: text mixed line ends t02-mixed.txt" "$TW_LOG"
  tw_check "… and one kind after saving, the first line's" is t02-mixed.txt typed
  tw_check "CRLF stays" is t03-crlf.txt typed
  tw_check "a byte-order mark stays" is t04-bom.txt typed
  tw_check "an old encoding stays" is t05-latin.txt typed
  tw_check "spaces at the end of a line stay (a line break in Markdown)" is t06-spaces.md typed
  tw_check "CR stays" is t07-cr.txt typed
  tw_check "UTF-16 opens as text and stays UTF-16" is t08-utf16.txt typed
  tw_check "a link stays a link, its file has the change" bash -c "[ -L '$F/t11-link.txt' ] && grep -qx 't10-link-target.txt typed' '$TW_HOME/compare.txt'"
  # the content is replaced as a whole, never written over
  tw_check "the file is replaced as a whole" test "$(stat -c %i "$F/t03-crlf.txt")" != "$(stat -c %i "$TW_HOME/orig/t03-crlf.txt")" -a -z "$(ls -A "$F" | grep '^\.')"
  # 3-4: a line of 190,000 characters
  "$TW_STAGE/usr/bin/panero" --tool text "$F/t09-long.json" >/dev/null 2>&1; front '^t09-long'; sleep 0.8
  tw_shot long-line "$W"
  k ctrl+Home; ty Q; k ctrl+s; sleep 1.5
  tw_check "a very long line is never cut: read only until the user decides" is t09-long.json same
  tw_check "… the file is as it was" cmp -s "$F/t09-long.json" "$TW_HOME/orig/t09-long.json"
  # 7-13: a pipe
  timeout 5 "$TW_STAGE/usr/bin/panero" --tool text "$F/t12-pipe.txt" >/dev/null 2>&1
  tw_check "a pipe is refused" bash -c "for _ in \$(seq 1 20); do grep -aq 'ui: text not a file t12-pipe.txt' '$TW_LOG' && exit 0; sleep 0.2; done; exit 1"
  tw_check "… and Panero still answers" bash -c "timeout 4 gdbus call --session --dest io.github.norbcraft.panero --object-path /Tools --method io.github.norbcraft.panero.Tools.available >/dev/null 2>&1"

elif [ "$PART" = full ]; then
  D="$TW_HOME/FULLDISK"; mkdir -p "$D"
  export FULLDISK_FLAG="$TW_HOME/full"; rm -f "$FULLDISK_FLAG"
  LIB=$(tw_shim fulldisk); tw_check "the full disk's library builds" test -s "$LIB"
  seq 1 3000 | sed 's/^/line /' > "$D/novel.txt"; cp "$D/novel.txt" "$TW_HOME/novel.orig"
  seq 1 500 | sed 's/^/pair /' > "$D/pair.txt"; ln "$D/pair.txt" "$D/second-name.txt"; cp "$D/pair.txt" "$TW_HOME/pair.orig"
  LD_PRELOAD="$LIB" tw_start --tool text "$D/novel.txt"
  front '^novel'; sleep 0.5; ty "typed "
  touch "$FULLDISK_FLAG"
  k ctrl+s
  tw_check "Save on a full disk fails and says so" wait_more "ui: text save failed novel.txt" 0
  sleep 0.6; tw_shot full
  tw_check "… the file on the disk is as it was" cmp -s "$D/novel.txt" "$TW_HOME/novel.orig"
  tw_check "… nothing else is left in the folder" test "$(ls -A "$D" | wc -l)" = 3
  # the popup's main button: Save a Copy…, into a folder with room
  before=$(seen "ui: text copy saved"); k Return; sleep 1.2; tw_shot copy
  k ctrl+a; ty "novel rescued"; tw_shot copy-name
  rm -f "$FULLDISK_FLAG"; k Return
  tw_check "Save a Copy… saves the whole text" wait_more "ui: text copy saved .*novel rescued.txt" "$before"
  copy=$(grep -a "ui: text copy saved" "$TW_LOG" | tail -1 | sed 's/.*copy saved //')
  tw_check "… with what was typed" bash -c "[ \"\$(sed 's/^typed //' '$copy' | cmp - '$TW_HOME/novel.orig' && echo same)\" = same ] && head -1 '$copy' | grep -q '^typed '"
  tw_check "… readable like any other new file" test "$(stat -c %a "$copy" 2>/dev/null)" = "$(printf '%o' $((0666 & ~$(umask))))"
  tw_check "the open file still has its changes" bash -c "[ -n \"\$(grep -a 'titles=novel.txt •' '$TW_LOG' | tail -1)\" ]"
  front '^novel'; tw_check "with room again it saves" save novel.txt
  tw_check "… to its place" grep -q '^typed line 1$' "$D/novel.txt"
  # a file with a second name is written in place, so both keep the content
  "$TW_STAGE/usr/bin/panero" --tool text "$D/pair.txt" >/dev/null 2>&1; front '^pair'; ty "typed "
  touch "$FULLDISK_FLAG"; k ctrl+s
  tw_check "a file with two names on a full disk: fails too" wait_more "ui: text save failed pair.txt" 0
  tw_check "… and is as it was" cmp -s "$D/pair.txt" "$TW_HOME/pair.orig"
  sleep 0.4; k Escape; rm -f "$FULLDISK_FLAG"
  front '^pair'; tw_check "with room it saves" save pair.txt
  tw_check "… under both names" bash -c "grep -q '^typed pair 1$' '$D/second-name.txt' && [ \$(stat -c %h '$D/pair.txt') = 2 ]"

elif [ "$PART" = outside ]; then
  for n in quiet edited replaced; do seq 1 200 | sed "s/^/$n /" > "$F/$n.txt"; done
  tw_start --tool text "$F/quiet.txt"; front '^quiet'; sleep 0.8
  # nothing typed: the new version is shown
  sed -i 's/^quiet 1$/quiet from outside/' "$F/quiet.txt"
  tw_check "a file nobody typed in is read again" wait_more "ui: text outside read again quiet.txt" 0
  sleep 0.5; tw_shot read-again "$W"
  k ctrl+Home; ty "mine "; save quiet.txt
  tw_check "… and saving keeps the other program's change" grep -q '^mine quiet from outside$' "$F/quiet.txt"
  # only its date changed: nothing to say
  before=$(seen "ui: text outside"); touch "$F/quiet.txt"; sleep 1.5
  tw_check "… a new date alone is not a change" test "$(seen "ui: text outside")" -eq "$before"
  # typed, then changed outside: asked at Save
  "$TW_STAGE/usr/bin/panero" --tool text "$F/edited.txt" >/dev/null 2>&1; front '^edited'; ty "mine "
  save edited.txt; ty "more "
  sed -i 's/^edited 2$/edited 2 from outside/' "$F/edited.txt"; cp "$F/edited.txt" "$TW_HOME/other.txt"
  tw_check "a change from outside is said" wait_more "ui: text outside changed edited.txt" 0
  sleep 0.5; tw_shot changed "$W"
  before=$(seen "ui: text saved edited.txt")
  k ctrl+s
  tw_check "Save asks before it replaces that version" wait_more "ui: text save over another version edited.txt" 0
  sleep 0.6; tw_shot asks
  k Escape; sleep 0.8
  tw_check "… Cancel leaves it" bash -c "cmp -s '$F/edited.txt' '$TW_HOME/other.txt' && [ \$(grep -ac 'ui: text saved edited.txt' '$TW_LOG') -eq $before ]"
  front '^edited'; k ctrl+s; sleep 0.8; k Return
  tw_check "Save Anyway saves" wait_more "ui: text saved edited.txt" "$before"
  tw_check "… this window's text" grep -q '^mine more edited 1$' "$F/edited.txt"
  tw_check "… and the other version is in the Trash" bash -c "for f in '$TRASH'/edited*; do cmp -s \"\$f\" '$TW_HOME/other.txt' && exit 0; done; exit 1"
  # programs that save by renaming; then the file goes
  "$TW_STAGE/usr/bin/panero" --tool text "$F/replaced.txt" >/dev/null 2>&1; front '^replaced'; sleep 0.8
  sed 's/^replaced 1$/replaced by renaming/' "$F/replaced.txt" > "$F/.new"; mv "$F/.new" "$F/replaced.txt"
  tw_check "a file replaced by renaming is read again" wait_more "ui: text outside read again replaced.txt" 0
  sleep 0.6; rm "$F/replaced.txt"
  tw_check "a deleted file is said, the text stays" wait_more "ui: text outside missing replaced.txt" 0 80
  sleep 0.4; tw_shot missing "$W"
  front '^replaced'; tw_check "Save puts it back" save replaced.txt
  tw_check "… with its text" grep -q '^replaced by renaming$' "$F/replaced.txt"

elif [ "$PART" = crash ]; then
  seq 1 50 | sed 's/^/line /' > "$F/diary.txt"
  tw_start --tool text "$F/diary.txt"; front '^diary'; sleep 0.5
  k ctrl+Home; ty "first "; save diary.txt
  # what is typed after a save is its own undo step: Undo stops at the saved text
  ty "second "; k ctrl+z; sleep 0.3
  before=$(seen "titles=diary.txt at="); k ctrl+s; sleep 1
  tw_check "Undo after a save goes back to the saved text" bash -c "[ \"\$(head -1 '$F/diary.txt')\" = 'first line 1' ]"
  ty "third "
  # the recovery file is written a little later (KTextEditor: after 15 seconds, or at the next pause)
  for _ in $(seq 1 90); do find "$XDG_DATA_HOME/panero/text-recovery" -name '*.kate-swp' -size +120c 2>/dev/null | grep -q . && break; sleep 0.25; done
  sleep 1; ls -l "$XDG_DATA_HOME/panero/text-recovery" | sed 's/^/      /'
  kill -9 "$TW_PID"; wait "$TW_PID" 2>/dev/null
  tw_check "the saved text is on the disk" bash -c "[ \"\$(head -1 '$F/diary.txt')\" = 'first line 1' ]"
  tw_start --tool text "$F/diary.txt"; front '^diary'; sleep 1.5
  tw_shot recover "$W"
  k alt+r; sleep 1; tw_shot recovered "$W"
  # (the editor's message has no trace: the text says whether it was there)
  front '^diary'; before=$(seen "ui: text saved diary.txt"); k ctrl+s; wait_more "ui: text saved diary.txt" "$before" 30
  tw_check "what was typed after the save is recovered" bash -c "head -1 '$F/diary.txt' | grep -q 'third'"
fi
tw_finish
