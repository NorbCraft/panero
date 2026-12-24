#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: archives keep what is there (review 1-1 to 1-4, 1-10 to 1-12, 1-14). What
# the packers do with every kind of name and archive is in autotests/paneropacktest.
#
#   compress   a folder whose file names are options of tar runs nothing; Replace makes a
#              new 7z; a file that cannot be read is said
#   extract    files that are there are asked about as Copy does (Keep Both, Replace, Skip);
#              a gzip file without an ending in its own folder
#   side       two packages extracted at the same time; the panel changes its folder while
#              an archive is packed; Combine keeps to the folder that was chosen
#
#   password   a protected archive opens without a question; reading a file asks once, with
#              Panero's own pop-up; Cancel is one Cancel, a wrong password asks again; an
#              archive that hides its names asks when it is opened (review 10-9)
#
#   dev/scripts/gui-archive-test.sh compress|extract|side|password     (pictures: build/archive-*-shots)
set -uo pipefail
source "$(dirname "$0")/lib/files-window-test.sh"
PART=${1:-extract}
fw_setup "archive-$PART"
answer_all() { # key: to this question and to the ones that follow it
  local _; for _ in 1 2 3 4; do
    pop "Replace “" || return 1; mark; keys "$1"; settle "ui: popup answered" 40; sleep 0.8
    since "ui: popup (tone=|answered)" | tail -1 | grep -q tone= || break
  done; xdotool windowfocus "$W" 2>/dev/null
}
packer() { kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group Archives --key lastUsedPacker "$1"; }

if [ "$PART" = compress ]; then
  mkdir -p "$L/odd" "$L/seven" "$L/half/d"
  ( cd "$L/odd"; printf 'touch EXECUTED\n' > x.sh; : > ./--checkpoint=1; : > './--checkpoint-action=exec=sh x.sh'; echo hi > n.txt )
  ( cd "$L/seven"; echo old > old-secret.txt; 7z -y a "$R/box.7z" old-secret.txt >/dev/null; rm old-secret.txt; echo new > new.txt )
  ( cd "$L/half"; echo ok > d/ok.txt; echo no > d/no.txt; chmod 000 d/no.txt )
  packer tar.gz; fw_start "$L/odd"
  keys ctrl+a alt+shift+p; pop Compress; keys ctrl+a; ty all; answer Return
  tw_check "a folder with odd names is packed" until_ok 60 test -s "$R/all.tar.gz"
  sleep 0.5; tw_shot odd
  tw_check "… and no file name ran a program" test ! -e "$L/odd/EXECUTED"
  tw_check "… all of them are in the archive" test "$(tar -tzf "$R/all.tar.gz" 2>/dev/null | grep -c .)" = 4
  fw_stop; packer 7z; fw_start "$L/seven"
  sel new; keys alt+shift+p; pop Compress; keys ctrl+a; ty box; sleep 0.4; tw_shot replace
  before=$(stat -c %i "$R/box.7z"); answer Return
  until_ok 60 bash -c "[ \$(stat -c %i '$R/box.7z') != $before ]"
  tw_check "Replace makes a new 7z: only the new file is in it" test "$(7z l -ba "$R/box.7z" | awk '{print $NF}' | tr '\n' ' ')" = "new.txt "
  fw_stop; fw_start "$L/half"
  sel d; keys alt+shift+p; pop Compress; keys ctrl+a; ty half; answer Return
  tw_check "a file that cannot be read is said" pop "“half.7z” is there, but not with everything"
  tw_shot half; answer Return
  tw_check "… the archive has the others" bash -c "7z l -ba '$R/half.7z' | grep -q ok.txt"
  chmod 644 "$L/half/d/no.txt"

elif [ "$PART" = extract ]; then
  mkdir -p "$TW_HOME/z/Docs"; ( cd "$TW_HOME/z"; echo fromzip > report.txt; echo fromzip > Docs/inside.txt; echo fromzip > Docs/other.txt; echo fresh > fresh.txt; zip -qr "$L/zzz.zip" . )
  mkdir -p "$R/Docs"; echo precious > "$R/report.txt"; echo precious > "$R/Docs/inside.txt"
  seq 1 20000 > "$L/backup"; cp "$L/backup" "$TW_HOME/backup.orig"; gzip "$L/backup"; mv "$L/backup.gz" "$L/backup"; cp "$L/backup" "$TW_HOME/backup.gz"
  fw_start
  sel zzz; keys alt+shift+u; pop Extract; mark; keys Return
  tw_check "Extract asks before it replaces a file (a folder is merged)" pop "Replace “"
  tw_shot asks; before=$(cat "$R/report.txt" "$R/Docs/inside.txt")
  tw_check "… until then nothing is replaced" test "$before" = "precious
precious"
  answer_all Return
  tw_check "Keep Both keeps what was there" test "$(cat "$R/report.txt" "$R/Docs/inside.txt" | sort -u)" = precious
  tw_check "… and has the new ones beside them" test "$(cat "$R"/report*.txt "$R"/Docs/inside*.txt | grep -c fromzip)" = 2
  tw_check "… and the files nobody had" test "$(cat "$R/fresh.txt" "$R/Docs/other.txt" 2>/dev/null | tr '\n' ' ')" = "fresh fromzip "
  tw_check "no working folder stays" test -z "$(ls -A "$R" | grep '^\.')"
  sel zzz; keys alt+shift+u; pop Extract; mark; keys Return
  answer_all alt+r
  tw_check "Replace replaces" test "$(cat "$R/report.txt" "$R/Docs/inside.txt" | sort -u)" = fromzip
  # 1-2: into the folder the archive is in
  sel backup; keys alt+shift+u; pop Extract; keys ctrl+a; ty "$L"; mark; keys Return
  tw_check "a compressed file without an ending is extracted beside itself" until_ok 60 cmp -s "$L/backup (extracted)" "$TW_HOME/backup.orig"
  tw_check "… and stays as it is" cmp -s "$L/backup" "$TW_HOME/backup.gz"
  sleep 0.5; tw_shot beside

elif [ "$PART" = side ]; then
  export TMPDIR="$TW_HOME/tmp"; mkdir -p "$TMPDIR" "$L/debs" "$L/x" "$L/split" "$TW_HOME/secret"
  for n in one two; do
    p="$TW_HOME/pkg-$n"; mkdir -p "$p/DEBIAN" "$p/usr/share/$n"
    printf 'Package: %s\nVersion: 1.0\nArchitecture: all\nMaintainer: T <t@example.invalid>\nDescription: d\n' $n > "$p/DEBIAN/control"
    for i in 1 2 3; do head -c 40M /dev/urandom > "$p/usr/share/$n/$n-$i.bin"; done
    dpkg-deb -Znone --build "$p" "$L/debs/$n.deb" >/dev/null
  done
  echo "the marked one" > "$L/x/data.txt"; echo "the one of the folder above" > "$L/data.txt"
  head -c 900M /dev/urandom > "$TW_HOME/big"; ( cd "$TW_HOME"; zip -q0 "$R/box.zip" big; rm big )
  printf 'evil ' > "$L/split/photo.001"; printf 'content\n' > "$L/split/photo.002"
  python3 -I - "$L/split" <<'P'
import sys, zlib
d = b"evil content\n"
open(sys.argv[1] + "/photo.crc", "w").write("filename=../secret/autostart.desktop\nsize=%d\ncrc32=%08X\n" % (len(d), zlib.crc32(d)))
P
  packer zip; fw_start "$L/x"
  sel data; keys alt+shift+p; pop Compress; keys ctrl+a; ty box; sleep 0.4; mark
  KS=0.05 keys Return; sleep 0.15; xdotool windowfocus "$W"; KS=0.1 keys BackSpace
  until_ok 150 bash -c "unzip -l '$R/box.zip' | grep -q data.txt"
  tw_check "the marked file is packed, although the panel went on" test "$(unzip -p "$R/box.zip" data.txt)" = "the marked one"
  fw_stop; rm -f "$R/box.zip"; fw_start "$L/debs"
  keys ctrl+a; keys Menu; settle "ui: menu file" 30; sleep 0.4; tw_shot menu
  down=$(since "ui: menu file:" | tail -1 | sed 's/.*ui: menu file: //; s/>\[[^]]*\]//g' | tr '|' '\n' | sed 's/^ *//; s/ *$//' | grep -v -e '^-*$' -e '^Marked' | grep -nm1 '^Extract Here' | cut -d: -f1)
  for ((i = 1; i < ${down:-1}; i++)); do xdotool key Down; sleep 0.05; done
  keys Down Return; settle "ui: extract here" 20 || { keys Escape; tw_shot no-extract; }
  until_ok 200 bash -c "[ \$(grep -ac 'ui: extract here done' '$TW_LOG') -ge 2 ]"
  for n in one two; do tw_check "package $n has its own files" diff -rq "$TW_HOME/pkg-$n/usr" "$L/debs/$n/usr"; done
  tw_check "nothing is left in the temporary folder" test -z "$(ls -A "$TMPDIR" | grep -i 'contents\|panero-extract')"
  fw_stop; fw_start "$L/split"
  sel photo.001; act combine; pop Combine; answer Return; sleep 1; tw_shot combined
  tw_check "Combine keeps to the chosen folder" bash -c "[ -z \"\$(ls '$TW_HOME/secret')\" ] && [ \"\$(cat '$R/autostart.desktop')\" = 'evil content' ]"
  rm -rf "$TW_HOME"/pkg-* "$L/debs"

elif [ "$PART" = password ]; then
  others() { # the windows beside Panero's own, by name
    local x n=0 t; for x in $(xdotool search --onlyvisible --name . 2>/dev/null); do
      [ "$x" = "$W" ] || { t=$(xdotool getwindowname "$x" 2>/dev/null); [ -n "$t" ] && { n=$((n + 1)); echo "NOTE  window “$t”" >&2; }; }; done; echo $n; }
  popups() { since "ui: popup tone=" | grep -c .; }
  ( cd "$TW_HOME"; echo "hello from inside" > notes.txt; 7z a -tzip -psecret "$L/secret.zip" notes.txt >/dev/null; 7z a -psecret -mhe=on "$L/names.7z" notes.txt >/dev/null )
  fw_start; mark
  sel secret; keys Return
  tw_check "a protected archive opens" settle "panel left shows krarc:.*secret.zip.* ok=1" 80; sleep 1.5
  tw_check "… without a question" test "$(popups) $(others)" = "0 0"
  mark; sel notes; keys F3
  tw_check "reading a file asks for the password, naming the archive" pop "“secret.zip” is protected"
  tw_shot asks; answer Escape; sleep 2
  tw_check "Esc ends it: no other question, no message" test "$(since "ui: popup tone=" | grep -c .) $(others)" = "0 0"
  fw_left; sel notes; keys F3; pop "“secret.zip” is protected"; ty nope; answer Return
  tw_check "a wrong password is said and asked again" pop "That is not the password of “secret.zip”"
  tw_shot wrong; ty secret; answer Return
  tw_check "the right one shows the file" until_ok 100 bash -c "xdotool search --onlyvisible --name 'notes.txt'"
  sleep 1; tw_shot shown; xdotool search --onlyvisible --name 'notes.txt' windowclose; sleep 1
  fw_left; mark; sel notes; keys F5; settle "ui: popup tone=" 30; "$TW_ROOT/dev/scripts/xfocus-top.sh"; answer Return
  tw_check "Copy does not ask for it again" until_ok 60 grep -qs "hello from inside" "$R/notes.txt"
  fw_left; keys BackSpace; settle "panel left shows file:" 40; sleep 0.6; mark
  sel names; keys Return
  tw_check "an archive that hides its names asks when it is opened" pop "“names.7z” is protected"
  answer Escape; sleep 2; tw_shot stays
  tw_check "Esc: the panel stays, nothing else is asked" test "$(since "ui: popup tone=" | grep -c .) $(others)" = "0 0"
  tw_check "… on the folder with the archive" test "$(since "ui: panel left shows" | tail -1 | grep -c "file:.*/L ok=1")" = 1
  fw_left; mark; sel names; keys Return; pop "“names.7z” is protected"; ty secret; answer Return
  tw_check "… and with the password it opens" settle "panel left shows krarc:.*names.7z.* ok=1" 80
  sleep 1; tw_shot opened
  fw_left; keys BackSpace; sleep 1; mark
  rm -f "$R/notes.txt"; sel secret; keys alt+shift+u; pop Extract; answer Return
  tw_check "Extract asks too" pop "“secret.zip” is protected"
  answer Escape; sleep 2; tw_shot extract
  tw_check "… and Esc is no error" test "$(since "ui: popup tone=" | grep -c .) $(others) $(ls "$R" | wc -l)" = "0 0 0"
fi
tw_finish
