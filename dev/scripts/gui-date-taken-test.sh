#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# Verify camera-clock order, the Rating sort (PH-7) and asynchronous directory
# metadata with disposable images.
set -euo pipefail
source "$(dirname "$0")/lib/test-env.sh"
root=$(cd "$(dirname "$0")/../.." && pwd)
stage="${PANERO_TEST_STAGE:-$root/build/stage}"
profile=$(mktemp -d /tmp/panero-dates.XXXXXX)
test_on_exit 'test_remove "$profile"'
PANERO_DEV_HOME="$profile" "$root/dev/scripts/dev-seed-config.sh" >/dev/null
mkdir -p "$profile"/{photos,many,right,cache,data,run}
chmod 700 "$profile/run"
convert -size 40x24 xc:blue "$profile/base.jpg"
python3 -I - "$profile" <<'PY'
import os
from pathlib import Path
import struct
import sys

root = Path(sys.argv[1])
jpeg = (root / "base.jpg").read_bytes()

def dated(date, fraction, timezone):
    date = date.encode("ascii") + b"\0"
    fraction = fraction.encode("ascii") + b"\0"
    timezone = timezone.encode("ascii") + b"\0"
    tiff = b"II" + struct.pack("<HI", 42, 8)
    tiff += struct.pack("<HHHIII", 1, 0x8769, 4, 1, 26, 0)
    tiff += struct.pack("<H", 3)
    tiff += struct.pack("<HHII", 0x9003, 2, len(date), 68)
    tiff += struct.pack("<HHI", 0x9291, 2, len(fraction)) + fraction.ljust(4, b"\0")
    tiff += struct.pack("<HHII", 0x9011, 2, len(timezone), 68 + len(date))
    tiff += struct.pack("<I", 0) + date + timezone
    exif = b"Exif\0\0" + tiff
    return jpeg[:2] + b"\xff\xe1" + struct.pack(">H", len(exif) + 2) + exif + jpeg[2:]

def rated(data, stars):
    # XMP Rating in an APP1 segment, as photo programs write it (PH-7)
    xmp = (b"http://ns.adobe.com/xap/1.0/\0<?xpacket begin='' id='W5M0MpCehiHzreSzNTczkc9d'?>"
           b"<x:xmpmeta xmlns:x='adobe:ns:meta/'><rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'>"
           b"<rdf:Description rdf:about='' xmlns:xmp='http://ns.adobe.com/xap/1.0/' xmp:Rating='" + str(stars).encode() + b"'/>"
           b"</rdf:RDF></x:xmpmeta><?xpacket end='w'?>")
    return data[:2] + b"\xff\xe1" + struct.pack(">H", len(xmp) + 2) + xmp + data[2:]

day = "2025:01:02 12:00:00"
photos = root / "photos"
(photos / "z-earlier.jpg").write_bytes(rated(dated(day, "005", "-06:00"), 2))
(photos / "a-later.jpg").write_bytes(dated(day, "01", "+12:00"))
(photos / "c-other-camera.jpg").write_bytes(rated(dated(day, "010", "+02:00"), 5))
for name, modified in (("b-undated.jpg", 1600000000), ("aa-undated.jpg", 1650000000)):
    photo = photos / name
    photo.write_bytes(jpeg)
    os.utime(photo, (modified, modified))
for i in range(2000):
    (root / "many" / f"photo-{i:04}.jpg").write_bytes(dated(day, "005", "+00:00"))
PY

export HOME="$profile" XDG_CONFIG_HOME="$profile/config" XDG_DATA_HOME="$profile/data"
export XDG_CACHE_HOME="$profile/cache" XDG_RUNTIME_DIR="$profile/run"
export XDG_DATA_DIRS="$stage/usr/share:/usr/local/share:/usr/share"
export PANERO_PLUGIN_DIR
PANERO_PLUGIN_DIR=$(find "$stage/usr/lib" -type d -path '*/panero/plugins' -print -quit)
export QT_QPA_PLATFORM=xcb PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1 PANERO_UI_TRACE=1
unset WAYLAND_DISPLAY SESSION_MANAGER

xvfb-run -a -s '-screen 0 1400x960x24' dbus-run-session -- bash -euo pipefail -c '
    root=$1; stage=$2; profile=$3
    "$stage/usr/bin/panero" --left="$profile/photos" --right="$profile/right" >"$profile/app.log" 2>&1 &
    pid=$!
    cleanup() { kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; }
    trap cleanup EXIT
    key() { xdotool key --clearmodifiers "$@" >/dev/null; sleep .22; }
    wait_match() {
        for _ in $(seq 1 80); do
            grep -q "$1" "$profile/app.log" && return 0
            sleep .15
        done
        tail -18 "$profile/app.log" >&2
        return 1
    }
    photo() {
        local window
        for _ in $(seq 1 55); do
            window=$(xdotool search --onlyvisible --name "^$1\.jpg( .*Panero)?$" 2>/dev/null | tail -1 || true)
            if [[ -n "$window" ]]; then printf "%s\n" "$window"; return 0; fi
            sleep .12
        done
        xwininfo -root -tree | head -22 >&2
        tail -12 "$profile/app.log" >&2
        return 1
    }
    wait_match "ui: sort-button left"
    main=$(xdotool search --onlyvisible --class "^panero$" | tail -1)
    xdotool windowfocus "$main" >/dev/null
    sort_click() {
        read -r _ _ _ sx sy < <(grep "ui: sort-button left" "$profile/app.log" | tail -1)
        xdotool mousemove "$sx" "$sy" click 1 >/dev/null
        sleep .25
    }
    sort_click
    key Down Down Down Down Down Return
    wait_match "ui: date taken ready rows=6 dated=3"
    key Home Down F3
    viewer=$(photo z-earlier)
    xdotool windowfocus "$viewer" >/dev/null
    for next in a-later c-other-camera b-undated aa-undated; do
        key Right
        photo "$next" >/dev/null
    done
    key Escape
    echo "PASS  Date Taken uses camera clock, subseconds, name ties and Modified for undated photos"

    xdotool windowfocus "$main" >/dev/null
    sort_click
    key Down Down Down Down Down Down Down Down Down Return # Descending, after the six columns
    key Home Down F3
    viewer=$(photo a-later)
    xdotool windowfocus "$viewer" >/dev/null
    for next in c-other-camera z-earlier aa-undated b-undated; do
        key Right
        photo "$next" >/dev/null
    done
    key Escape
    echo "PASS  Descending Date Taken keeps ties by name and undated photos at the end"

    xdotool windowfocus "$main" >/dev/null
    sort_click
    key Down Down Down Down Down Down Return
    wait_match "ui: date taken ready rows=6 dated=3 rated=2"
    sleep .3
    key Home Down F3
    viewer=$(photo c-other-camera)
    xdotool windowfocus "$viewer" >/dev/null
    key Right
    photo z-earlier >/dev/null
    key Escape
    echo "PASS  Sorting by Rating (descending) puts the five-star photo first, then the two-star one"

    xdotool windowfocus "$main" >/dev/null
    key ctrl+l
    xdotool type --clearmodifiers "$profile/many" >/dev/null
    key Return
    xdotool key --repeat 35 --delay 35 Down >/dev/null
    wait_match "ui: date taken ready rows=2001 dated=2000"
    key Home Down F3
    viewer=$(photo photo-0000)
    xdotool windowfocus "$viewer" >/dev/null
    key Right
    photo photo-0001 >/dev/null
    key Escape
    echo "PASS  The panel scans and browses a folder of 2,000 dated photos"
' bash "$root" "$stage" "$profile"
