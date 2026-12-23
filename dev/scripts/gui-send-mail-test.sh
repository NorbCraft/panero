#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Send by E-mail… (FM-10) and the file type's new actions (FM-1) in a
# private Xvfb session with a temporary HOME: one "Send by E-mail…" in a
# file's menu (the type's section or the general entry), the files handed to
# the desktop's mail program (Thunderbird: a stub that only writes down what
# it got, "-compose subject=…,attachment=…"), photos over 10 MB offered as
# smaller copies (1600 px JPEGs in Panero's cache), folders refused; a mail
# program that ends at once with an error (Evolution on the owner's computer,
# p30-dev1 X6): Panero says so and offers Thunderbird, and makes it the
# desktop's mail program; a web mail as the desktop's mail program: Panero
# offers Thunderbird or shows the files marked in the panel; a PDF's
# "Extract Pages…" opens it in Pages; Quick View's footer has the same
# actions. No real mail program is ever started (the desktop's Evolution is
# hidden behind a stub of the same name).
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DATA="$(mktemp -d /tmp/panero-send-mail.XXXXXX)"
export PANERO_DEV_HOME="$DATA/home"
DEVHOME="$PANERO_DEV_HOME"
SHOTS="$ROOT/build/send-mail-shots"
rm -rf "$SHOTS"; mkdir -p "$SHOTS"
PASS=0; FAIL=0
check() { # name, command...
  local name="$1"; shift
  if "$@"; then echo "PASS  $name"; PASS=$((PASS+1))
  else echo "FAIL  $name"; FAIL=$((FAIL+1)); import -window root "$SHOTS/fail-${name//[^A-Za-z0-9]/_}.png" 2>/dev/null; fi
}
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }

"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
kwriteconfig5 --file "$DEVHOME/config/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false
L="$DATA/L"; R="$DATA/R"
mkdir -p "$L/sub" "$R"
# three photos of about 4 MB each (noise does not compress), a small one, a PDF, a text file
for n in 1 2 3; do convert -size 2600x1900 xc: +noise Random -quality 97 "$L/big$n.jpg"; done
convert -size 320x240 gradient:'#2563eb'-'#f59e0b' -quality 92 "$L/small.jpg"
FIX="$ROOT/build/fixtures"
[ -f "$FIX/pdf/twelve-pages.pdf" ] || "$ROOT/dev/scripts/make-fixtures.sh" >/dev/null
cp "$FIX/pdf/twelve-pages.pdf" "$L/doc.pdf"
printf 'some notes\n' > "$L/notes.txt"
printf 'x\n' > "$L/sub/inside.txt"

# no program is ever started: the mail programs are stubs (Thunderbird writes down what it
# got; Evolution breaks off at its start, as on the owner's computer)
STUBS="$DATA/stubs"; SENT="$DATA/sent.txt"; EVO="$DATA/evolution.txt"; mkdir -p "$STUBS"; : > "$SENT"; : > "$EVO"
printf '#!/bin/sh\nfor a in "$@"; do printf "%%s\\n" "$a"; done >> "%s"\necho ---- >> "%s"\n' "$SENT" "$SENT" > "$STUBS/thunderbird"
printf '#!/bin/sh\necho "$@" >> "%s"\nkill -ABRT $$\n' "$EVO" > "$STUBS/evolution"
printf '#!/bin/sh\nexit 0\n' > "$STUBS/browser"
chmod +x "$STUBS/thunderbird" "$STUBS/evolution" "$STUBS/browser"
# the desktop's mail programs: Thunderbird and Evolution (stubs; the same name as the
# desktop's Evolution hides it), a web mail; the mailto: handler chosen by mailto()
mkdir -p "$DEVHOME/data/applications" "$DEVHOME/config"
cat > "$DEVHOME/data/applications/thunderbird.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Thunderbird
Exec=$STUBS/thunderbird %u
MimeType=x-scheme-handler/mailto;
EOF
cat > "$DEVHOME/data/applications/org.gnome.Evolution.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Evolution
Exec=$STUBS/evolution %U
MimeType=x-scheme-handler/mailto;
EOF
cat > "$DEVHOME/data/applications/webmail.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Web Browser
Exec=$STUBS/browser %u
MimeType=x-scheme-handler/mailto;
EOF
mailto() {
  printf '[Default Applications]\nx-scheme-handler/mailto=%s\n\n[Added Associations]\nx-scheme-handler/mailto=%s;thunderbird.desktop;org.gnome.Evolution.desktop;webmail.desktop;\n' \
    "$1" "$1" > "$DEVHOME/config/mimeapps.list"
}
mailto thunderbird.desktop

STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
RUNTIME="$DATA/run"; mkdir -p "$RUNTIME"; chmod 700 "$RUNTIME"
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$RUNTIME" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 \
       PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_PLAYER_AUDIO_OUTPUT=null
unset WAYLAND_DISPLAY SESSION_MANAGER XDG_CURRENT_DESKTOP DESKTOP_SESSION KDE_FULL_SESSION
Xvfb -displayfd 3 -screen 0 1400x900x24 -nolisten tcp 3>"$RUNTIME/display" >/dev/null 2>&1 & XPID=$!
for _ in $(seq 1 20); do [ -s "$RUNTIME/display" ] && break; sleep 0.2; done
[ -s "$RUNTIME/display" ] || { echo "FAIL  Xvfb could not start" >&2; kill "$XPID"; rm -rf "$DATA"; exit 1; }
export DISPLAY=":$(cat "$RUNTIME/display")"
RUNLOG="$DATA/run.log"
PIDFILE="$RUNTIME/panero.pid"
APID=
k() { xdotool key --clearmodifiers "$@"; sleep 0.5; }
lastline() { grep "ui: $1" "$RUNLOG" | tail -1; }
count() { grep -c "ui: $1" "$RUNLOG"; }
wait_more() { # pattern before-count [tries]
  for _ in $(seq 1 "${3:-40}"); do [ "$(grep -c "$1" "$RUNLOG")" -gt "$2" ] && return 0; sleep 0.25; done; return 1
}
sends() { grep -c '^----$' "$SENT"; }
wait_sent() { for _ in $(seq 1 60); do [ "$(sends)" -gt "$1" ] && return 0; sleep 0.25; done; return 1; }
last_sent() { awk 'BEGIN{RS="----\n"} {last=$0} END{printf "%s", last}' "$SENT"; }
# the files of the last e-mail: Thunderbird's "attachment='file:///a,file:///b'"
attachments() { last_sent | sed -n "s/.*attachment='\([^']*\)'.*/\1/p" | tr ',' '\n' | sed 's|^file://||; s|%2C|,|g; s|%20| |g'; }
menu_entries() { lastline "menu file" | sed 's/^.*ui: menu file: //' | tr '|' '\n' | grep -v -e '^---$' -e '^Marked:'; }
menu_choose() { # entry text: opens the file menu and picks it
  local before index
  before=$(count "menu file")
  k shift+F10
  wait_more "ui: menu file" "$before" >/dev/null
  index=$(menu_entries | grep -nx "$1" | head -1 | cut -d: -f1)
  [ -n "$index" ] || { k Escape; return 1; }
  for _ in $(seq 1 "$index"); do xdotool key Down; sleep 0.08; done
  k Return
}
row() { # n: the cursor to that row; the panel gets the focus back first (Xvfb has no window manager to return it after a popup)
  xdotool windowfocus --sync "$win" 2>/dev/null; sleep 0.2
  k Home
  local i
  for i in $(seq 1 "$1"); do xdotool key Down; sleep 0.08; done
  sleep 0.3
}
stop() {
  [ -n "$APID" ] || return 0
  local p; p=$(cat "$PIDFILE" 2>/dev/null)
  [ -n "$p" ] && kill "$p" 2>/dev/null
  sleep 2
  [ -n "$p" ] && kill -9 "$p" 2>/dev/null
  kill "$APID" 2>/dev/null; sleep 0.5; kill -9 "$APID" 2>/dev/null; wait "$APID" 2>/dev/null
  APID=
}
test_on_exit 'stop; cp "$RUNLOG" "$ROOT/build/send-mail-test.log" 2>/dev/null; kill "$XPID" 2>/dev/null; test_remove "$DATA"'

: > "$RUNLOG"
dbus-run-session -- bash -c '"$1/usr/bin/panero" --left="$2" --right="$3" & p=$!; echo $p > "$4"; wait $p' \
  bash "$STAGE" "$L" "$R" "$PIDFILE" >>"$RUNLOG" 2>&1 & APID=$!
win=
for _ in $(seq 1 60); do win=$(xdotool search --onlyvisible --class panero 2>/dev/null | head -1); [ -n "$win" ] && break; sleep 0.25; done
check "Panero starts" test -n "$win"
sleep 2
xdotool windowactivate --sync "$win" 2>/dev/null; sleep 0.3
eval "$("$ROOT/dev/scripts/xwin.sh")"
xdotool mousemove $((X+300)) $((Y+174)) click 1; sleep 0.5

# rows: 1 sub, 2 big1.jpg, 3 big2.jpg, 4 big3.jpg, 5 doc.pdf, 6 notes.txt, 7 small.jpg

# --- a text file: the general entry ------------------------------------------------
row 6
before=$(count "menu file")
k shift+F10
wait_more "ui: menu file" "$before" >/dev/null
entries=$(menu_entries)
k Escape
check "a text file's menu has Send by E-mail… once" test "$(grep -cx 'Send by E-mail…' <<<"$entries")" -eq 1
sent=$(sends)
menu_choose 'Send by E-mail…'
check "it hands the file to the mail program" wait_sent "$sent"
last_sent | sed 's/^/      /'
check "as an attachment, with its name as the subject" \
  test "$(last_sent | head -2 | paste -sd' ')" = "-compose subject='notes.txt',attachment='file://$L/notes.txt'"

# --- a photo: in the Photos section, only there ------------------------------------
row 7
before=$(count "menu file")
k shift+F10
wait_more "ui: menu file" "$before" >/dev/null
entries=$(menu_entries)
shot menu-photo
k Escape
check "a photo's menu has Send by E-mail… once (in its section)" test "$(grep -cx 'Send by E-mail…' <<<"$entries")" -eq 1
check "after Photo Sheet…, before Slideshow (TOOLS-SPEC §5.1)" bash -c "e=\$(cat <<'EOT'
$entries
EOT
); a=\$(grep -nx 'Photo Sheet…' <<<\"\$e\" | cut -d: -f1); b=\$(grep -nx 'Send by E-mail…' <<<\"\$e\" | cut -d: -f1); c=\$(grep -nx 'Slideshow' <<<\"\$e\" | cut -d: -f1); [ \$a -lt \$b ] && [ \$b -lt \$c ]"
sent=$(sends)
menu_choose 'Send by E-mail…'
check "a small photo is sent as it is (no question)" wait_sent "$sent"
check "the photo itself" grep -qx "$L/small.jpg" <<<"$(attachments)"

# --- three large photos: smaller copies --------------------------------------------
row 2; k Insert; k Insert; k Insert
row 2
before=$(count "mail ask smaller")
sent=$(sends)
menu_choose 'Send by E-mail…'
check "over 10 MB, Panero offers smaller copies" wait_more "ui: mail ask smaller" "$before"
sleep 0.5
shot ask-smaller
k Return
check "the smaller copies go to the mail program" wait_sent "$sent"
attached=$(attachments)
echo "$attached" | sed 's/^/      /'
check "three copies in Panero's cache" bash -c "[ \$(grep -c '$DEVHOME/cache/panero/e-mail/' <<<'$attached') -eq 3 ]"
first=$(echo "$attached" | head -1)
check "1600 pixels on the long side, JPEG" bash -c "identify -format '%m %w %h' '$first' | awk '{exit !(\$1==\"JPEG\" && (\$2==1600 || \$3==1600))}'"
check "the originals stay as they are" bash -c "identify -format '%w' '$L/big1.jpg' | grep -qx 2600"

# --- as they are ---------------------------------------------------------------------
row 2
before=$(count "mail ask smaller")
sent=$(sends)
menu_choose 'Send by E-mail…'
wait_more "ui: mail ask smaller" "$before" >/dev/null
sleep 0.4
k alt+a
wait_sent "$sent"
check "Send as They Are sends the originals" grep -qx "$L/big1.jpg" <<<"$(attachments)"
k Home; k Down; k Down; k Insert; k Insert; k Insert # unmarked again

# --- a folder ---------------------------------------------------------------------------
row 1
k Insert
row 6; k Insert # the folder and the text file
row 6
before=$(count "popup tone=question heading=\"1 folder cannot be attached\"")
sent=$(sends)
menu_choose 'Send by E-mail…'
check "with a folder, Panero asks to send the files without it" wait_more "ui: popup tone=question heading=\"1 folder cannot be attached\"" "$before"
k Return
wait_sent "$sent"
check "then the text file goes alone" test "$(attachments)" = "$L/notes.txt"
row 1; k Insert; row 6; k Insert # unmarked

# --- the desktop's mail program ends at once (Evolution on the owner's computer) ---------------
mailto org.gnome.Evolution.desktop
row 6
before=$(count "popup tone=warning heading=\"Evolution did not start\"")
sent=$(sends)
menu_choose 'Send by E-mail…'
check "a mail program that breaks off at its start: Panero says so" \
  wait_more "ui: popup tone=warning heading=\"Evolution did not start\"" "$before"
check "… it was asked for the e-mail with the file" grep -qF "mailto:?subject=notes.txt&attach=file%3A%2F%2F${L//\//%2F}%2Fnotes.txt" "$EVO"
check "… the reason is written down" grep -q "ui: mail failed org.gnome.Evolution.desktop (crash)" "$RUNLOG"
sleep 0.4
shot mailer-failed
k Return
check "Send with Thunderbird sends it there" wait_sent "$sent"
check "… the file" test "$(attachments)" = "$L/notes.txt"
check "… and Thunderbird is the desktop's mail program from now on (ticked by default)" \
  grep -q '^x-scheme-handler/mailto=thunderbird.desktop' "$DEVHOME/config/mimeapps.list"

# --- a web mail as the desktop's mail program --------------------------------------------
mailto webmail.desktop
row 5
before=$(count "popup tone=question heading=\"The desktop's mail program cannot attach files\"")
sent=$(sends)
menu_choose 'Send by E-mail…'
check "a web mail cannot attach files: Panero says so" wait_more "ui: mail no mailer installed=2" 0
check "… and offers a mail program that is installed" \
  wait_more "ui: popup tone=question heading=\"The desktop's mail program cannot attach files\"" "$before"
sleep 0.4
shot no-mailer
k Return
check "Send with Thunderbird sends the PDF there" wait_sent "$sent"
check "… the PDF" test "$(attachments)" = "$L/doc.pdf"
before=$(count "reveal folder=")
sent=$(sends)
row 5
menu_choose 'Send by E-mail…'
wait_more "ui: mail no mailer installed=2" 1 >/dev/null
sleep 0.6
k alt+s
check "Show the Files marks them in the panel" wait_more "ui: reveal folder=$L current=doc.pdf selected=1" "$before"
check "… and no mail program was asked" test "$(sends)" -eq "$sent"
mailto thunderbird.desktop

# --- a PDF: Extract Pages… and Quick View's footer ---------------------------------------
row 5
before=$(count "menu file")
k shift+F10
wait_more "ui: menu file" "$before" >/dev/null
entries=$(menu_entries)
k Escape
check "a PDF's menu has Extract Pages… and Send by E-mail…" bash -c "grep -qx 'Extract Pages…' <<<'$entries' && [ \$(grep -cx 'Send by E-mail…' <<<'$entries') -eq 1 ]"
menu_choose 'Extract Pages…'
check "Extract Pages… opens the PDF in Pages" wait_more "ui: pdf pages on pages=12" 0 80
sleep 1; shot extract-pages
xdotool windowactivate --sync "$win" 2>/dev/null; sleep 0.5
row 5
k ctrl+q
check "Quick View's footer has the PDF's actions" \
  bash -c "for _ in \$(seq 1 40); do grep 'ui: quick view actions' '$RUNLOG' | tail -1 | grep -q 'open-pdf,print-pdf,extract-pdf,send-mail' && exit 0; sleep 0.25; done; exit 1"
k ctrl+q

stop
echo "send by e-mail: $PASS passed, $FAIL failed (screenshots: $SHOTS)"
[ "$FAIL" -eq 0 ]
