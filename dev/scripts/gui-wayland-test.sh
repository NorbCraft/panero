#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test on Wayland, in a private GNOME Shell (lib/gnome-session.sh). The
# other window tests run on Xvfb (X11), where these problems of 0.8.0~dev.1 did
# not show (owner's test, 2026-12-19):
# - the tools' windows have their own icon in the taskbar: each window belongs to
#   its launcher, and the icon loads (GdkPixbuf did not recognise the SVGs);
# - a video drawn in memory (Photos, Quick View, the Player without OpenGL) is
#   opaque: the padding byte of mpv's frames was taken for transparency;
# - a turned phone video has its colours in the right places in the Player
#   (libmpv 0.37's chroma scaling turned the colour of hardware-decoded video
#   differently from its brightness).
# The test video has four coloured quarters and is turned by its metadata, like a
# phone's; each picture's quarters must be where ffmpeg puts them.
#
# Needs gnome-shell with --headless (GNOME 42 or later), ffmpeg and Python's PIL;
# skips without them. Nothing reaches the user's session.
#
#   dev/scripts/gui-wayland-test.sh
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
source "$ROOT/dev/scripts/lib/gnome-session.sh"
STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
SHOTS="$ROOT/build/wayland-shots"
PASS=0; FAIL=0
check() { local what="$1"; shift; if "$@"; then echo "PASS  $what"; PASS=$((PASS + 1)); else echo "FAIL  $what"; FAIL=$((FAIL + 1)); fi; }

if ! gs_available || ! command -v ffmpeg >/dev/null || ! python3 -c 'import PIL' 2>/dev/null; then
  echo "SKIP  needs gnome-shell with --headless, ffmpeg and Python's PIL"; exit 0
fi
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
if ! ls "$STAGE/usr/lib/$LIBDIR/plugins/tools/panero_player."* >/dev/null 2>&1; then
  echo "SKIP  Panero Player is not staged"; exit 0
fi

# a short folder: the session's sockets live in it
GS=$(mktemp -d /tmp/panero-wl.XXXXXX)
APP="$ROOT/build/wayland-home"
PANERO_DEV_HOME="$APP" "$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
rm -rf "$SHOTS"; mkdir -p "$SHOTS"
finish() { gs_stop; rm -rf "$GS"; }
test_on_exit finish

# ---- the test files
M="$APP/Media"; mkdir -p "$M"
ff() { ffmpeg -nostdin -loglevel error -y "$@"; }
vcodec=(-c:v libx265 -x265-params log-level=error -tag:v hvc1)
ffmpeg -hide_banner -encoders 2>/dev/null | grep -q libx265 || vcodec=(-c:v libx264)
ff -f lavfi -i color=c=0xe02020:s=960x540:r=30:d=6 -f lavfi -i color=c=0x20b020:s=960x540:r=30:d=6 \
   -f lavfi -i color=c=0x2040e0:s=960x540:r=30:d=6 -f lavfi -i color=c=0xf0e020:s=960x540:r=30:d=6 \
   -f lavfi -i sine=frequency=440:duration=6 -filter_complex '[0][1][2][3]xstack=inputs=4:layout=0_0|w0_0|0_h0|w0_h0[v]' \
   -map '[v]' -map 4 "${vcodec[@]}" -preset ultrafast -pix_fmt yuv420p -color_range tv -colorspace bt709 -color_primaries bt709 -color_trc bt709 -c:a aac -shortest "$APP/flat.mp4"
ff -display_rotation 90 -i "$APP/flat.mp4" -c copy "$M/z-turned.mp4"
ff -i "$M/z-turned.mp4" -frames:v 1 "$APP/reference.png" # ffmpeg turns it as the metadata says
convert -size 800x500 gradient:'#0f766e'-'#fde68a' "$M/a-photo.jpg"
python3 -I "$ROOT/dev/scripts/make-test-pdfs.py" "$APP/pdf" >/dev/null

# where each coloured quarter is: "red=top-left green=top-right …" (medians, so a small
# copy of the picture elsewhere, a thumbnail, does not move them); a colour seen on
# fewer than 8000 pixels is "missing": a thumbnail alone does not count as the picture
layout() { # image [x y w h]
  python3 -I - "$@" <<'PY'
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert('RGB')
if len(sys.argv) > 2:
    x, y, w, h = map(int, sys.argv[2:6])
    im = im.crop((x, y, x + w, y + h))
im = im.reduce(2)
colours = {'red': (224, 32, 32), 'green': (32, 176, 32), 'blue': (32, 64, 224), 'yellow': (240, 224, 32)}
found = {name: ([], []) for name in colours}
width = im.size[0]
for i, (r, g, b) in enumerate(im.getdata()):
    for name, (cr, cg, cb) in colours.items():
        if abs(r - cr) < 60 and abs(g - cg) < 60 and abs(b - cb) < 60:
            found[name][0].append(i % width); found[name][1].append(i // width)
            break
median = lambda v: sorted(v)[len(v) // 2]
xs = [x for name in found for x in found[name][0]]
ys = [y for name in found for y in found[name][1]]
if not xs:
    print('no-colours'); sys.exit()
cx, cy = median(xs), median(ys)
out = []
for name, (fx, fy) in found.items():
    if len(fx) < 2000: # pixels of the halved picture
        out.append(name + '=missing'); continue
    out.append('%s=%s-%s' % (name, 'top' if median(fy) < cy else 'bottom', 'left' if median(fx) < cx else 'right'))
print(' '.join(out))
PY
}
REFERENCE=$(layout "$APP/reference.png")
echo "      the turned video's quarters (ffmpeg): $REFERENCE"

# ---- the session: the stage's launchers and icons come first, as installed ones would
GS_DESKTOP=zorin:GNOME
if ! gs_start "$GS" "$STAGE/usr/share:/usr/local/share:/usr/share"; then
  echo "FAIL  the private GNOME Shell did not start"; tail -20 "$GS/shell.log"; exit 1
fi
echo "      $(gnome-shell --version), desktop $GS_DESKTOP"
gs_client
export HOME="$APP" XDG_CONFIG_HOME="$APP/config" XDG_DATA_HOME="$APP/data" XDG_CACHE_HOME="$APP/cache" XDG_STATE_HOME="$APP/state" \
       XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 \
       LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8 LANGUAGE=en PANERO_UI_TRACE=1 PANERO_QUICKVIEW_TRACE=1 PANERO_PLAYER_AUDIO_OUTPUT=null \
       PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1

PID=""
start() { # name args… (the log: $APP/<name>.log)
  local name=$1; shift
  LOG="$APP/$name.log"
  "$STAGE/usr/bin/panero" "$@" > "$LOG" 2>&1 &
  PID=$!
}
stop() { # SIGTERM, as a session ends; the file manager saves and quits
  [ -n "$PID" ] || return 0
  kill "$PID" 2>/dev/null
  local i; for ((i = 0; i < 20; i++)); do kill -0 "$PID" 2>/dev/null || break; sleep 0.25; done
  kill -9 "$PID" 2>/dev/null; wait "$PID" 2>/dev/null; STATUS=$?; PID=""
}
wait_log() { local i; for ((i = 0; i < ${2:-10} * 4; i++)); do grep -q "$1" "$LOG" && return 0; sleep 0.25; done; return 1; }
wait_rect() { # title part -> RECT, within 15 s
  local i; RECT=""
  for ((i = 0; i < 60; i++)); do RECT=$(gs_window_rect "$1"); [ -n "$RECT" ] && return 0; sleep 0.25; done; return 1
}
picture() { # shot name, title part -> LAYOUT of the window's picture
  gs_shot "$SHOTS/$1.png"
  local rect; rect=$(gs_window_rect "$2")
  LAYOUT=$(layout "$SHOTS/$1.png" $rect)
  echo "      $1 (window $rect): $LAYOUT"
}
same_layout() { [ "$LAYOUT" = "$REFERENCE" ]; }
# F into full screen and back (owner, 0.8.0~dev.2: full screen was all black): the
# picture must be there in full screen and again in the window
full_screen() { # shot prefix, title part, what
  gs_key f
  local i; for ((i = 0; i < 20; i++)); do [ "$(gs_window_rect "$2" | cut -d' ' -f3,4)" = "1920 1080" ] && break; sleep 0.25; done
  check "$3: F makes it full screen" test "$(gs_window_rect "$2" | cut -d' ' -f3,4)" = "1920 1080"
  sleep 1.5; picture "$1-full" "$2"
  check "$3 in full screen: the picture is drawn, colours in the right places" same_layout
  gs_key f
  sleep 2; picture "$1-back" "$2"
  check "$3 after full screen: the picture is drawn again, colours in the right places" same_layout
}

# ---- 1. Panero PDF: its own launcher and icon in the taskbar
start pdf --tool pdf "$APP/pdf/text.pdf"
check "Panero PDF's window opens" wait_rect 'text.pdf'
app=$(gs_window_app 'text.pdf'); echo "      PDF window app: ${app:-none}"
check "the PDF window belongs to Panero PDF's launcher" test "$app" = io.github.norbcraft.panero.pdf.desktop
for icon in io.github.norbcraft.panero.pdf io.github.norbcraft.panero.player io.github.norbcraft.panero.imageviewer io.github.norbcraft.panero; do
  loaded=$(gs_icon_loads "$icon"); echo "      $icon: ${loaded:-not loaded}"
  check "the taskbar can load the icon $icon" test -n "$loaded"
done
gs_shot "$SHOTS/01-pdf.png"
stop

# ---- 2. Panero Player (OpenGL): the turned video
export PANERO_PLAYER_RENDER=opengl
start player-gl --tool player "$M/z-turned.mp4"
check "the Player's window opens" wait_rect 'z-turned.mp4'
app=$(gs_window_app 'z-turned.mp4'); echo "      Player window app: ${app:-none}"
check "the Player window belongs to Panero Player's launcher" test "$app" = io.github.norbcraft.panero.player.desktop
check "the Player draws with OpenGL" wait_log 'ui: player surface opengl' 10
check "the video starts" wait_log 'ui: player started' 10
sleep 1.5; picture 02-player-opengl 'z-turned.mp4'
check "Player (OpenGL): the turned video's colours are in the right places" same_layout
check "its size is given as shown: taller than wide" grep -q 'ui: player facts 1,080 × 1,920' "$LOG"
full_screen 02-player-opengl 'z-turned.mp4' "Player (OpenGL)"
grep -o 'hwdec [^ ]*$' "$LOG" | tail -1 | sed 's/^/      decoder: /'
stop

# ---- 3. Panero Player (in memory): the frames are opaque
export PANERO_PLAYER_RENDER=memory
start player-memory --tool player "$M/z-turned.mp4"
wait_rect 'z-turned.mp4'
check "the Player draws in memory" wait_log 'ui: player surface memory' 10
wait_log 'ui: player started' 10; sleep 1.5
picture 03-player-memory 'z-turned.mp4'
check "Player (in memory): the picture is drawn, colours in the right places" same_layout
full_screen 03-player-memory 'z-turned.mp4' "Player (in memory)"
stop
unset PANERO_PLAYER_RENDER

# ---- 4. Panero Photos: the video in the folder, paused at its first frame
start photos --tool photos "$M/a-photo.jpg"
check "Photos opens" wait_rect 'a-photo.jpg'
wait_log 'ui: photos strip video z-turned.mp4' 10; sleep 1
gs_key Right
wait_log 'ui: image viewer video z-turned.mp4' 3 || gs_key Right # the window may take the keyboard a moment later
check "Right shows the video" wait_log 'ui: image viewer video z-turned.mp4' 10
sleep 2; picture 04-photos-video 'z-turned.mp4'
check "Photos: the video's first frame is drawn, colours in the right places" same_layout
gs_key space
check "Space plays it" wait_log 'ui: image viewer video paused 0' 5
sleep 1.5; picture 04-photos-playing 'z-turned.mp4'
check "Photos: the playing video is drawn, colours in the right places" same_layout
full_screen 04-photos 'z-turned.mp4' "Photos' video"
stop

# ---- 5. Quick View in the file manager
start filemanager --left="$M" --right="$M"
check "the file manager opens" wait_rect 'Panero'
sleep 3; gs_key End Control_L+q
check "Quick View shows the video" wait_log 'quickview: page=media item=z-turned.mp4' 10
sleep 3; picture 05-quickview 'Panero'
check "Quick View: the video is drawn, colours in the right places" same_layout
stop
check "SIGTERM during the video: the file manager saves and quits without a crash" \
  bash -c "[ $STATUS = 241 ] && grep -q 'settings saved' '$LOG' && ! grep -q 'crashed' '$LOG'"

echo "screenshots: $SHOTS"
echo "passed: $PASS, failed: $FAIL"
[ "$FAIL" -eq 0 ]
