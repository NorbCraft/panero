#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test on Wayland, in a private GNOME Shell (lib/gnome-session.sh): a file
# opened into a tool's window that is open already brings that window to the front
# (the owner's X4 on 0.12.0~dev.1). On X11 a program may raise its own windows; on
# Wayland only an activation token from the window that has the keyboard does it, so
# the tests on Xvfb cannot see it.
#
#   A  F4 and F3 in the panels on a second text file, on a second PDF.
#   B  A second `panero --tool text FILE` from outside (another program opens a file).
#   C  ☰ > File > New Window with the mouse, and "New Window" of the taskbar's icon: a
#      window in front of the others that does not cover them. On a desktop that centres
#      new windows (the owner's) it lay exactly over the first, with the same folders:
#      nothing seemed to happen (0.12.0~dev.3).
#
# Needs gnome-shell with --headless; skips without it.
#
#   dev/scripts/gui-wayland-front-test.sh
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
source "$ROOT/dev/scripts/lib/gnome-session.sh"
STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
SHOTS="$ROOT/build/wayland-front${PANERO_TEST_TAG:+-$PANERO_TEST_TAG}-shots"
gs_available || { echo "SKIP  needs gnome-shell with --headless"; exit 0; }

GS=$(mktemp -d /tmp/panero-wf.XXXXXX) # a short folder: the session's sockets live in it
rm -rf "$SHOTS"; mkdir -p "$SHOTS"
finish() { gs_stop; rm -rf "$GS"; }
test_on_exit finish
gs_start "$GS" || { echo "FAIL  the private GNOME Shell does not start"; tail -20 "$GS/shell.log"; exit 1; }
gs_client
export HOME="$GS/home" XDG_CONFIG_HOME="$GS/home/.config" XDG_DATA_HOME="$GS/home/.local/share" XDG_CACHE_HOME="$GS/home/.cache"
export PANERO_UI_TRACE=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1 LANG=en_US.UTF-8
export XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share"
export PANERO_PLUGIN_DIR; PANERO_PLUGIN_DIR=$(ls -d "$STAGE"/usr/lib/*/panero/plugins | head -1)
PANERO="$STAGE/usr/bin/panero"
D="$HOME/Files"; mkdir -p "$D"
printf 'first\n' > "$D/a1.txt"; printf 'second\n' > "$D/a2.txt"; printf 'third\n' > "$D/a3.txt"
python3 -I "$ROOT/dev/scripts/make-test-pdfs.py" "$GS/pdf" >/dev/null
cp "$GS/pdf/text.pdf" "$D/b1.pdf"; cp "$GS/pdf/text.pdf" "$D/b2.pdf"

focused() { # title part: the window that has the keyboard, within 8 s
  local i title
  for ((i = 0; i < 32; i++)); do
    title=$(gs_eval "const w = global.display.focus_window; w ? w.get_title() : ''")
    [[ $title == *"$1"* ]] && return 0
    sleep 0.25
  done
  echo "      in front: $title"; return 1
}
panels() { gs_eval "$(_gs_find 'Files — Panero').activate(global.get_current_time()); true" >/dev/null; sleep 0.6; }

"$PANERO" --left="$D" --right="$D" > "$GS/panero.log" 2>&1 &
check "Panero opens" focused "Files — Panero"
sleep 2 # "..", a1, a2, a3, b1, b2
gs_key Home Down F4
check "F4 on a text file: Panero Text in front" focused "a1.txt"
panels; gs_key Down F4
check "F4 on a second one: its window comes to the front" focused "a2.txt"
gs_shot "$SHOTS/1-second-text.png"
panels; gs_key Down F3
check "F3 on a third one too" focused "a3.txt"
panels; gs_key Down Return
check "Enter on a PDF: Panero PDF in front" focused "b1.pdf"
panels; gs_key Down Return
check "Enter on a second PDF: in front" focused "b2.pdf"
gs_shot "$SHOTS/2-second-pdf.png"
# another program: Enter in it opens a file with Panero, as a mail program its attachment
cat > "$GS/other.py" <<'PY'
import gi, sys
gi.require_version('Gtk', '4.0')
from gi.repository import Gtk, Gio
def activate(app):
    window = Gtk.ApplicationWindow(application=app, title='Other program'); window.set_default_size(700, 400)
    button = Gtk.Button(label='Open the file'); window.set_child(button)
    def clicked(_button):
        program = Gio.AppInfo.create_from_commandline(sys.argv[1], 'Panero Text', Gio.AppInfoCreateFlags.SUPPORTS_STARTUP_NOTIFICATION)
        program.launch([], window.get_display().get_app_launch_context())
    button.connect('clicked', clicked); window.present(); button.grab_focus()
app = Gtk.Application(application_id='org.example.PaneroFrontTest')
app.connect('activate', activate); app.run([])
PY
python3 -I "$GS/other.py" "$PANERO --tool text $D/a1.txt" >> "$GS/other.log" 2>&1 &
focused "Other program"; sleep 0.5; gs_key Return
check "a text file opened from another program: in front" focused "a1.txt"
gs_shot "$SHOTS/3-from-outside.png"
# C
rects() { # every main window, the oldest first: x,y,w,h
  gs_eval "global.get_window_actors().map(a => a.meta_window).filter(w => (w.get_title() || '').startsWith('Files — Panero')).sort((a, b) => a.get_id() - b.get_id())
    .map(w => { const r = w.get_frame_rect(); return [r.x, r.y, r.width, r.height].join(','); }).join(' ')"
}
windows() { # number: so many main windows within 10 s
  local i; for ((i = 0; i < 40; i++)); do [ "$(rects | wc -w)" = "$1" ] && return 0; sleep 0.25; done; echo "      windows: $(rects)"; return 1
}
inside() { # the last window leaves an edge of at least 20 pixels of each other one, on every side
  python3 -I - $(rects) <<'PY'
import sys
r = [tuple(map(int, a.split(','))) for a in sys.argv[1:]]; x, y, w, h = r[-1]
ok = len(r) > 1 and all(abs(x - a) >= 20 and abs(y - b) >= 20 and abs(x + w - a - c) >= 20 and abs(y + h - b - d) >= 20 for a, b, c, d in r[:-1])
print('' if ok else '      windows: ' + ' '.join(sys.argv[1:]), end='' if ok else '\n'); sys.exit(not ok)
PY
}
gsettings set org.gnome.mutter center-new-windows true
panels; read -r x y w h <<< "$(gs_window_rect 'Files — Panero')"; r=$((x + w)); echo "      window $x,$y ${w}x$h"
gs_click $((r - 26)) $((y + 65)); sleep 0.8; gs_shot "$SHOTS/4-menu.png"
gs_move $((r - 20)) $((y + 95)); sleep 0.8; gs_shot "$SHOTS/5-file-menu.png" # File, its first entry
gs_move $((r + 40)) $((y + 95)); gs_click $((r + 40)) $((y + 95))
check "New Window in the menu with the mouse: a second window" windows 2
sleep 1; gs_shot "$SHOTS/6-new-window.png"
check "… in front, and the first one is seen around it" inside
"$PANERO" --new-window --left="$D" --right="$D" > "$GS/panero3.log" 2>&1 & # as the taskbar starts it
check "New Window of the taskbar's icon: a third one" windows 3
sleep 1; gs_shot "$SHOTS/7-third-window.png"
check "… and all three are seen" inside
cp "$GS/panero.log" "$SHOTS/"
echo "wayland-front: $PASS passed, $FAIL failed (pictures: $SHOTS)"
[ "$FAIL" -eq 0 ]
