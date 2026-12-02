#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Screenshots of the image viewer's View mode (the header bar, D-037) from
# the real application: runs the staged build under Xvfb with a throw-away
# home, opens a folder of photos and saves one screenshot per theme, plus
# full screen.
#
#   dev/scripts/make-viewer-screenshots.sh OUTDIR PHOTO-DIR
#   PHOTO-DIR holds JPEG photos to show; they are copied, never changed.
#   Screenshots are named view-<light|dark>.png, fullscreen-<theme>.png and
#   save-<theme>.png (Edit with the save window open);
#   with ICONS=line in the environment Panero's line icon set is used and
#   the names end in -line.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$(readlink -m "${1:?outdir}")"
PHOTOS="$(readlink -m "${2:?photo dir}")"
STAGE="$ROOT/build/stage"
BIN="$STAGE/usr/bin/panero"
DEMO="$(mktemp -d /tmp/panero-viewer-shots.XXXXXX)"
mkdir -p "$DEMO/home/Pictures" "$OUT"
export HOME="$DEMO/home" XDG_CONFIG_HOME="$DEMO/home/.config" XDG_DATA_HOME="$DEMO/home/.local/share" \
       XDG_CACHE_HOME="$DEMO/home/.cache" XDG_RUNTIME_DIR="$DEMO/runtime" GIO_USE_VFS=local QT_QPA_PLATFORM=xcb \
       PANERO_NO_WHATS_NEW=1
mkdir -p "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME"
chmod 700 "$XDG_RUNTIME_DIR"
unset WAYLAND_DISPLAY
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
export XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins"

# Camera-style names, so the screenshots look like a real photo folder.
n=2041
for photo in $(find "$PHOTOS" -maxdepth 1 -iname '*.jpg' | sort | head -9); do
  cp "$photo" "$HOME/Pictures/IMG_$n.jpg"
  n=$((n + 1))
done
FIRST="$HOME/Pictures/IMG_2044.jpg"
[[ -f "$FIRST" ]] || { echo "Need at least four JPEG photos in $PHOTOS" >&2; exit 1; }

DISP=":$((70 + RANDOM % 9))"
Xvfb "$DISP" -screen 0 1600x1000x24 -nolisten tcp >/dev/null 2>&1 &
XPID=$!
trap 'kill $XPID 2>/dev/null || true; rm -rf "$DEMO"' EXIT
sleep 1
export DISPLAY="$DISP"

for theme in light dark; do
  {
    cat > "$XDG_CONFIG_HOME/panerorc" <<CFG
First Time=false
[Panero]
Krusader Import Offered=true
[Panero Appearance]
Theme=$([[ $theme == light ]] && echo 1 || echo 2)
Icon Set=${ICONS:-}
CFG
    dbus-run-session -- "$BIN" --image-viewer "$FIRST" >"$DEMO/$theme.log" 2>&1 &
    APID=$!
    window=""
    for _ in $(seq 1 40); do
      window=$(xdotool search --onlyvisible --name 'IMG_2044' 2>/dev/null | tail -1 || true)
      [[ -n "$window" ]] && break
      sleep 0.25
    done
    [[ -n "$window" ]] || { echo "no viewer window for $theme" >&2; cat "$DEMO/$theme.log" >&2; exit 1; }
    xdotool windowmove "$window" 0 0 windowsize "$window" 1440 900
    sleep 1.5
    xdotool windowfocus "$window"
    # Two marked photos: the previous one and the current one.
    xdotool key --clearmodifiers Left; sleep 0.6
    xdotool key --clearmodifiers Insert Right; sleep 0.6
    xdotool key --clearmodifiers Insert; sleep 1.5
    xdotool mousemove 1500 980
    sleep 0.5
    import -window root -crop 1440x900+0+0 +repage "$OUT/view-$theme${ICONS:+-$ICONS}.png"
    xdotool key --clearmodifiers f; sleep 1
    xdotool mousemove 800 500; sleep .5
    import -window root +repage "$OUT/fullscreen-$theme${ICONS:+-$ICONS}.png"
    # The save window: leave full screen, turn the photo in Edit, Ctrl+S.
    xdotool key --clearmodifiers f; sleep 1
    xdotool windowmove "$window" 0 0 windowsize "$window" 1440 900; sleep .5
    xdotool key --clearmodifiers e; sleep 1
    xdotool key --clearmodifiers ctrl+r; sleep 1
    xdotool key --clearmodifiers ctrl+s
    save=""
    for _ in $(seq 1 40); do
      save=$(xdotool search --onlyvisible --name '^Save Edited Photo$' 2>/dev/null | tail -1 || true)
      [[ -n "$save" ]] && break
      sleep 0.25
    done
    if [[ -n "$save" ]]; then
      eval "$(xdotool getwindowgeometry --shell "$save")"
      xdotool windowmove "$save" $(( (1440 - WIDTH) / 2 )) 300; sleep .6
      import -window root -crop 1440x900+0+0 +repage "$OUT/save-$theme${ICONS:+-$ICONS}.png"
    fi
    pkill -P "$APID" -x panero 2>/dev/null || true
    wait "$APID" 2>/dev/null || true
    echo "shot $theme${ICONS:+-$ICONS}"
  }
done
