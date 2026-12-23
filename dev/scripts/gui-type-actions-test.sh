#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Actions for the file type (FM-1, TOOLS-SPEC §5.1) in a private Xvfb session
# with a temporary HOME: the file menu's "Photos" section for marked photos
# (none for a text file), Rotate Right on two photos from the panel, one
# Undo (Ctrl+Z) that turns both back, Quick View's footer with the same
# actions (a text file's: Open in Text), Slideshow (PH-6) and Edit from the
# menu; a video's "Open in Player" and "Trim…" (in the menu and Quick View's
# footer), Trim… opening the Player in Trim; an archive's Extract Here and
# Extract To… in the menu and in Quick View; Extract Here puts an archive's
# files into a folder named like the archive (one folder inside with that
# name is not doubled; a second extraction goes to "z (2)").
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DATA="$(mktemp -d /tmp/panero-type-actions.XXXXXX)"
export PANERO_DEV_HOME="$DATA/home"
DEVHOME="$PANERO_DEV_HOME"
SHOTS="$ROOT/build/type-actions-shots"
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
mkdir -p "$L" "$R"
convert -size 320x240 gradient:'#2563eb'-'#f59e0b' -quality 92 "$L/a.jpg"
convert -size 160x96 gradient:'#16a34a'-'#facc15' -quality 92 "$L/b.jpg"
printf 'not a photo\n' > "$L/note.txt"
FIX="$ROOT/build/fixtures"
[ -f "$FIX/player/keyframes.mp4" ] || "$ROOT/dev/scripts/make-fixtures.sh" >/dev/null
cp "$FIX/player/keyframes.mp4" "$L/c-clip.mp4"
mkdir -p "$DATA/zip"; printf 'hi\n' > "$DATA/zip/inside.txt"
(cd "$DATA/zip" && zip -q "$L/c.zip" inside.txt) # rows: .., a.jpg, b.jpg, c-clip.mp4, c.zip, note.txt
shown() { convert "$1" -auto-orient -format '%wx%h' info: 2>/dev/null; } # size as displayed

STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
RUNTIME="$DATA/run"; mkdir -p "$RUNTIME"; chmod 700 "$RUNTIME"
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$RUNTIME" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 \
       PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_PLAYER_AUDIO_OUTPUT=null
unset WAYLAND_DISPLAY SESSION_MANAGER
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
wait_for() { # pattern [tries]
  for _ in $(seq 1 "${2:-40}"); do grep -q "$1" "$RUNLOG" && return 0; sleep 0.25; done; return 1
}
wait_more() { # pattern before-count
  for _ in $(seq 1 40); do [ "$(grep -c "$1" "$RUNLOG")" -gt "$2" ] && return 0; sleep 0.25; done; return 1
}
menu_entries() { lastline "menu file" | sed 's/^.*ui: menu file: //' | tr '|' '\n' | grep -v -e '^---$' -e '^Marked:'; }
stop() {
  [ -n "$APID" ] || return 0
  local p; p=$(cat "$PIDFILE" 2>/dev/null)
  [ -n "$p" ] && kill "$p" 2>/dev/null
  sleep 2
  [ -n "$p" ] && kill -9 "$p" 2>/dev/null
  kill "$APID" 2>/dev/null; sleep 0.5; kill -9 "$APID" 2>/dev/null; wait "$APID" 2>/dev/null
  APID=
}
test_on_exit 'stop; kill "$XPID" 2>/dev/null; test_remove "$DATA"'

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

# --- the file menu: a text file has no Photos actions --------------------------
k End
before=$(count "menu file")
k shift+F10
wait_more "ui: menu file" "$before"
entries=$(menu_entries)
check "file menu of a text file has no Photos actions" bash -c "! grep -qx -e 'Rotate Right' -e 'Open in Photos' <<<'$entries'"
k Escape

# --- two marked photos: Rotate Right, then Undo ---------------------------------
a_before=$(shown "$L/a.jpg"); b_before=$(shown "$L/b.jpg")
k Home; k Down; k Insert; k Insert
before=$(count "menu file")
k shift+F10
wait_more "ui: menu file" "$before"
shot "menu-photos"
entries=$(menu_entries)
check "file menu of marked photos has Open in Photos, Rotate, Create PDF, Print and Photo Sheet (no Edit for two)" \
  bash -c "! grep -qx 'Edit' <<<'$entries' && grep -qx 'Open in Photos' <<<'$entries' && grep -qx 'Rotate Left' <<<'$entries' && grep -qx 'Rotate Right' <<<'$entries' && grep -qx 'Create PDF…' <<<'$entries' && grep -qx 'Print…' <<<'$entries' && grep -qx 'Photo Sheet…' <<<'$entries'"
index=$(grep -nx 'Rotate Right' <<<"$entries" | cut -d: -f1)
before=$(count "panel rotated")
for _ in $(seq 1 "${index:-1}"); do xdotool key Down; sleep 0.1; done
k Return
check "Rotate Right turns both photos" wait_more "ui: panel rotated 2 photos, 0 left unchanged" "$before"
sleep 0.5
check "both photos are turned on disk ($a_before → $(shown "$L/a.jpg"), $b_before → $(shown "$L/b.jpg"))" \
  bash -c "[ '$(shown "$L/a.jpg")' = '240x320' ] && [ '$(shown "$L/b.jpg")' = '96x160' ]"
k ctrl+z
for _ in $(seq 1 40); do [ "$(shown "$L/a.jpg")" = "$a_before" ] && [ "$(shown "$L/b.jpg")" = "$b_before" ] && break; sleep 0.25; done
check "one Undo turns both back" bash -c "[ '$(shown "$L/a.jpg")' = '$a_before' ] && [ '$(shown "$L/b.jpg")' = '$b_before' ]"

# --- Quick View's footer: the same actions --------------------------------------
k Home; k Down
before=$(count "quick view actions")
k ctrl+q
check "Quick View's footer has the photo's actions" \
  bash -c "for _ in \$(seq 1 40); do grep 'ui: quick view actions' '$RUNLOG' | tail -1 | grep -q 'open-photos,edit-photo,rotate-left,rotate-right,create-pdf,print,photo-sheet,send-mail,slideshow' && exit 0; sleep 0.25; done; exit 1"
sleep 1; shot "quickview-photo"
k End
check "Quick View's footer has Open in Text for a text file" \
  bash -c "for _ in \$(seq 1 40); do grep 'ui: quick view actions' '$RUNLOG' | tail -1 | grep -q 'actions open-text\$' && exit 0; sleep 0.25; done; exit 1"
k Up; k Up # past c.zip to c-clip.mp4
check "Quick View's footer has the video's actions" \
  bash -c "for _ in \$(seq 1 40); do grep 'ui: quick view actions' '$RUNLOG' | tail -1 | grep -q 'open-player,trim-video' && exit 0; sleep 0.25; done; exit 1"
k ctrl+q

# --- Slideshow: Photos in full screen with the two marked photos (PH-6) --------
k Home; k Down
before=$(count "menu file")
k shift+F10
wait_more "ui: menu file" "$before"
entries=$(menu_entries)
index=$(grep -nx 'Slideshow' <<<"$entries" | cut -d: -f1)
check "file menu of marked photos has Slideshow" test -n "$index"
for _ in $(seq 1 "${index:-1}"); do xdotool key Down; sleep 0.1; done
k Return
check "Slideshow opens Photos in full screen with the two marked photos" \
  bash -c "for _ in \$(seq 1 40); do grep -q 'ui: slideshow on interval=5 order=shown photos=2' '$RUNLOG' && grep -q 'ui: full screen on' '$RUNLOG' && exit 0; sleep 0.25; done; exit 1"
sleep 0.5; shot "slideshow"
viewer=$(xdotool search --onlyvisible --name '^a\.jpg' 2>/dev/null | tail -1)
[ -n "$viewer" ] && xdotool windowfocus "$viewer" 2>/dev/null
k Escape
check "Esc ends the slideshow and full screen" bash -c "grep -q 'ui: slideshow off' '$RUNLOG' && grep -q 'ui: full screen off' '$RUNLOG'"
k Escape

# --- one photo: Edit opens Photos in Edit ---------------------------------------
sleep 0.5; xdotool windowfocus --sync "$win" 2>/dev/null; sleep 0.3
k Home; k Down; k Insert; k Insert   # the two photos unmarked again
k Home; k Down
before=$(count "menu file")
k shift+F10
wait_more "ui: menu file" "$before"
entries=$(menu_entries)
check "file menu of one photo has Edit" bash -c "grep -qx 'Edit' <<<'$entries'"
index=$(grep -nx 'Edit' <<<"$entries" | cut -d: -f1)
before=$(count "image edit started")
for _ in $(seq 1 "${index:-1}"); do xdotool key Down; sleep 0.1; done
k Return
check "Edit opens the photo in Photos' Edit" wait_more "ui: image edit started" "$before"
sleep 1; shot "photo-edit"

# --- a video: Open in Player and Trim… (MED-3) ------------------------------------
xdotool windowfocus --sync "$win" 2>/dev/null; sleep 0.3
k Home; k Down; k Down; k Down # the cursor on the video (the photos were unmarked above)
before=$(count "menu file")
k shift+F10
wait_more "ui: menu file" "$before"
shot "menu-video"
entries=$(menu_entries)
check "file menu of a video has Open in Player and Trim…" bash -c "grep -qx 'Open in Player' <<<'$entries' && grep -qx 'Trim…' <<<'$entries'"
index=$(grep -nx 'Trim…' <<<"$entries" | cut -d: -f1)
for _ in $(seq 1 "${index:-1}"); do xdotool key Down; sleep 0.1; done
k Return
check "Trim… opens the video in the Player's Trim" wait_for "ui: player trim on duration=" 80
sleep 1; shot "trim-from-menu"

# --- an archive: Extract Here and Extract To… (FM-1's Archive row) -------------
# the Player (Trim) stays open: the main window above it for the pictures (no window manager)
xdotool windowraise "$win" 2>/dev/null; xdotool windowfocus --sync "$win" 2>/dev/null; sleep 0.3
# the photos are unmarked by the Edit part above; the rows: .., a.jpg, b.jpg, c-clip.mp4, c.zip
k Home; k Down; k Down; k Down; k Down # the cursor on c.zip
before=$(count "menu file")
k shift+F10
wait_more "ui: menu file" "$before"
entries=$(menu_entries)
shot "menu-archive"
check "file menu of an archive has Extract Here and Extract To…" \
  bash -c "grep -qx 'Extract Here' <<<'$entries' && grep -qx 'Extract To…' <<<'$entries'"
index=$(grep -nx 'Extract To…' <<<"$entries" | cut -d: -f1)
before=$(grep -c 'heading="Extract “c.zip”"' "$RUNLOG")
for _ in $(seq 1 "${index:-1}"); do xdotool key Down; sleep 0.1; done
k Return
check "Extract To… asks for the folder" wait_more 'heading="Extract “c.zip”"' "$before"
sleep 0.4; "$ROOT/dev/scripts/xfocus-top.sh"; sleep 0.3
k ctrl+a; xdotool type --delay 30 "$R/unz"; sleep 0.5
k Return
check "… and extracts into it" bash -c "for _ in \$(seq 1 40); do grep -qx hi '$R/unz/inside.txt' 2>/dev/null && exit 0; sleep 0.25; done; exit 1"
xdotool windowfocus --sync "$win" 2>/dev/null; sleep 0.3
k Home; k Down; k Down; k Down; k Down # c.zip
before=$(count "quick view footer")
k ctrl+q
check "Quick View's footer has the archive's actions" \
  bash -c "for _ in \$(seq 1 40); do grep 'ui: quick view actions' '$RUNLOG' | tail -1 | grep -q 'actions extract-here,extract-to\$' && exit 0; sleep 0.25; done; exit 1"
wait_more "ui: quick view footer extract-here=" "$before"
sleep 0.5; shot "quickview-archive"
place=$(lastline "quick view footer" | grep -o 'extract-here=[0-9]*,[0-9]*' | cut -d= -f2)
xdotool mousemove "${place%,*}" "${place#*,}" click 1; sleep 0.3
check "its Extract Here extracts into a folder named like the archive (owner, p30-dev1 A1)" \
  bash -c "for _ in \$(seq 1 40); do grep -qx hi '$L/c/inside.txt' 2>/dev/null && exit 0; sleep 0.25; done; exit 1"
check "… not loose beside it" test ! -e "$L/inside.txt"
xdotool windowfocus --sync "$win" 2>/dev/null; sleep 0.3
k ctrl+q

# an archive with one folder of its name inside: that folder, not z/z; again: "z (2)"
mkdir -p "$DATA/zip/z"; printf 'deep\n' > "$DATA/zip/z/inside2.txt"
(cd "$DATA/zip" && zip -q -r "$L/z.zip" z)   # the last row
extract_here_last() {
  xdotool windowfocus --sync "$win" 2>/dev/null; sleep 0.3
  k ctrl+r; sleep 1; k End
  local before index
  before=$(count "menu file")
  k shift+F10
  wait_more "ui: menu file" "$before"
  index=$(menu_entries | grep -nx 'Extract Here' | cut -d: -f1)
  for _ in $(seq 1 "${index:-1}"); do xdotool key Down; sleep 0.1; done
  k Return
}
done_before=$(count "extract here done")
extract_here_last
wait_more "ui: extract here done error=0" "$done_before"
check "an archive with its own folder inside: that folder, not two levels" \
  bash -c "grep -qx deep '$L/z/inside2.txt' && [ ! -e '$L/z/z' ] && [ ! -e '$L/z.panero-extract' ]"
done_before=$(count "extract here done")
extract_here_last
wait_more "ui: extract here done error=0" "$done_before"
check "… extracted again: a folder of its own, z (2)" grep -qx deep "$L/z (2)/inside2.txt"
shot "extract-here-folders"

# a damaged archive (the new last row): the extraction fails and leaves no empty folder
head -c 4000 /dev/urandom > "$L/zz-damaged.zip"
done_before=$(count "extract here done")
extract_here_last
wait_more "ui: extract here done error=[1-9]" "$done_before"
check "a damaged archive: the extraction fails" test "$(count 'extract here done error=[1-9]')" -gt 0
check "… and leaves no empty folder" test ! -e "$L/zz-damaged"
xdotool key Escape; sleep 0.5   # the error message

stop
echo "type actions: $PASS passed, $FAIL failed (screenshots: $SHOTS)"
[ "$FAIL" -eq 0 ]
