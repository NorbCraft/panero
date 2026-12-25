#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The Thumbnails view with Panero's own thumbnails, as on Windows, where KDE's thumbnail
# programs do not exist (PANERO_OWN_THUMBNAILS=1): a photo, a video and a PDF are drawn;
# a folder and a text keep their icons.
#
#   dev/scripts/gui-thumbnails-test.sh
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup "thumbnails"
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_OWN_THUMBNAILS=1
FILES="$(cd "$(dirname "$0")/../windows/test-files" && pwd)"
F="$TW_HOME/files"; rm -rf "$F"; mkdir -p "$F/a folder" "$TW_HOME/empty"
# four quarters: red, green, blue, yellow (as in dev/windows/test-files)
convert \( -size 300x200 xc:'rgb(224,32,32)' xc:'rgb(32,176,32)' +append \) \( xc:'rgb(32,64,224)' xc:'rgb(240,224,32)' +append \) -append "$F/photo.png"
convert "$F/photo.png" "$F/paper.pdf"; cp "$FILES/film.mp4" "$F/film.mp4"; echo text > "$F/words.txt"
reds() { # the number of red areas in the window, each at least 100 pixels
  import -window "$main" "$TW_HOME/now.png" 2>/dev/null
  python3 -I - "$TW_HOME/now.png" <<'PY'
import sys
from PIL import Image
p = Image.open(sys.argv[1]).convert('RGB')
w, h = p.size
px = p.load()
red = {(x, y) for y in range(h) for x in range(w) if abs(px[x, y][0] - 224) < 30 and abs(px[x, y][1] - 32) < 30 and abs(px[x, y][2] - 32) < 30}
areas = 0
while red:
    todo, size = [red.pop()], 1
    while todo:
        x, y = todo.pop()
        for n in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if n in red:
                red.remove(n)
                todo.append(n)
                size += 1
    areas += size >= 100
print(areas)
PY
}
shown() { local i n; for i in $(seq 1 20); do n=$(reds); [ "$n" = "$1" ] && return 0; sleep 0.5; done; echo "      red areas: $n, not $1"; return 1; }

tw_start --left="$TW_HOME/empty" --right="$F" # (the right one is active)
main=$(tw_main_window); xdotool windowfocus "$main"; sleep 1.5
tw_check "the list shows icons" shown 0
xdotool key --clearmodifiers alt+shift+t
tw_check "the Thumbnails view shows the photo, the video and the PDF" shown 3
tw_check "… drawn by Panero" bash -c 'for f in photo.png film.mp4 paper.pdf; do grep -aq "ui: own thumbnail made $f" "$1" || exit 1; done' - "$TW_LOG"
tw_shot 1-thumbnails "$main"
cp "$F/photo.png" "$F/second.png"
tw_check "… and a photo that comes later" shown 4
tw_shot 2-later "$main"
tw_finish
