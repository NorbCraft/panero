#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# MOCKUP ONLY (branch mockup/fm11): shoots the FM-11 prototypes (PANERO_FM11_MOCKUP)
# in light and dark: build/fm11-mockups/<theme>/<name>.png (the pop-up) and
# <name>-context.png (over the main window). Xvfb, throwaway HOME, build/stage.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; OUT="$ROOT/build/fm11-mockups"; STAGE="$ROOT/build/stage"
NAMES="${NAMES:-new-folder new-folder-exists new-file password copy file-exists pack pack-more split properties}"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
for theme in light dark; do
  H="$OUT/home-$theme"; PANERO_DEV_HOME="$H" "$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
  printf '\n[Panero Appearance]\nTheme=%s\n' "$([ $theme = dark ] && echo 2 || echo 1)" >> "$H/config/panerorc"
  mkdir -p "$H/Sample/Holiday" "$H/Sample/Target" "$OUT/$theme"; echo hi > "$H/Sample/notes.txt"
  DISP=":$((60 + RANDOM % 9))"; Xvfb "$DISP" -screen 0 1600x1000x24 -nolisten tcp >/dev/null 2>&1 & XPID=$!; sleep 1
  for n in $NAMES; do
    env HOME="$H" XDG_CONFIG_HOME="$H/config" XDG_DATA_HOME="$H/data" XDG_CACHE_HOME="$H/cache" XDG_RUNTIME_DIR="$H/runtime" \
        XDG_DATA_DIRS="$STAGE/usr/share:/usr/share" PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb \
        GIO_USE_VFS=local DISPLAY="$DISP" WAYLAND_DISPLAY= LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8 LANGUAGE=en PANERO_FM11_MOCKUP="$n" \
        bash -c 'mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"; exec dbus-run-session -- "$0" --left="$HOME/Sample" --right="$HOME/Sample/Target"' \
        "$STAGE/usr/bin/panero" >"$OUT/$theme-$n.log" 2>&1 & APID=$!
    W=""; for _ in $(seq 1 40); do W=$(DISPLAY=$DISP xdotool search --onlyvisible --name "^FM11 $n\$" 2>/dev/null | head -1); [ -n "$W" ] && break; sleep 0.25; done
    sleep 1
    if [ -n "$W" ]; then
      DISPLAY=$DISP timeout 5 import -window "$W" "$OUT/$theme/$n.png"
      M=$(DISPLAY=$DISP xdotool search --onlyvisible --name ' — Panero$' 2>/dev/null | head -1)
      eval "$(DISPLAY=$DISP xdotool getwindowgeometry --shell "${M:-$W}" | sed 's/^/M_/')"
      DISPLAY=$DISP timeout 5 import -window root -crop "${M_WIDTH}x${M_HEIGHT}+${M_X}+${M_Y}" "$OUT/$theme/$n-context.png"
      echo "$theme $n ok"
    else echo "$theme $n: no pop-up"; fi
    kill $APID 2>/dev/null; wait $APID 2>/dev/null
  done
  kill $XPID
done
