#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Starts the Windows build of dev/windows/cross-check.sh on Linux, in Wine in a container:
# a first look before the build goes to a real Windows. Wine is not Windows (Explorer's
# menu, OneDrive, printers and the look of the title bar are not there), so what passes here
# still has to be tested there.
#
#   dev/windows/wine-check.sh tests [name…]    the unit tests; the list of what fails
#   dev/windows/wine-check.sh pictures         the main window and each tool with a file
#
# First: dev/windows/cross-check.sh -DPANERO_QUICKVIEW_PDF=ON -DPANERO_PLAYER=ON -DPANERO_TEXT=ON
# Results: build/windows-check/wine/ (NAME.log, pictures/*.png). Needs Docker.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; W="$ROOT/build/windows-check"; OUT="$W/wine"
[ -e "$W/build/bin/panero.exe" ] || { echo "no Windows build: run dev/windows/cross-check.sh first" >&2; exit 2; }
docker image inspect panero-wine-check >/dev/null 2>&1 || docker build -q -t panero-wine-check - <<'D'
FROM debian:trixie
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
  wine wine64 xvfb xauth x11-apps imagemagick xdotool fonts-dejavu-core >/dev/null
D
mkdir -p "$OUT/pictures" "$OUT/files"
# the tests' pictures, videos and PDFs, when the Linux build made them (dev/scripts/make-fixtures.sh)
[ ! -d "$ROOT/build/fixtures" ] || cp -ru "$ROOT/build/fixtures" "$W/build/"
docker run --rm --network none -u "$(id -u):$(id -g)" -v "$ROOT:/src:ro" -v "$W:/w" panero-windows-check \
  sh -c 'export HOME=/w/home; rm -rf /w/stage; cd /w/build && cmake --install . --prefix /w/stage >/w/install.log 2>&1' || { tail -5 "$W/install.log"; exit 1; }
cat > "$OUT/inside.sh" <<'I'
export LC_ALL=C.UTF-8 HOME=/tmp/home WINEDEBUG=err+all WINEPREFIX=/tmp/home/wine DISPLAY=:7; mkdir -p $HOME
S=/w/sysroot/ucrt64; P=$S/share/qt5/plugins; R=/w/runtime/ucrt64/bin; what=$1; shift
Xvfb :7 -screen 0 1400x900x24 >/dev/null 2>&1 & wineboot -i >/dev/null 2>&1
if [ "$what" = tests ]; then
  F="$WINEPREFIX/drive_c/windows/Fonts"; mkdir -p "$F"; cp /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf "$F/arial.ttf" # (Poppler embeds Windows' Arial)
  printf 'REGEDIT4\n\n[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows NT\\CurrentVersion\\Fonts]\n"Arial (TrueType)"="arial.ttf"\n' > /tmp/f.reg; wine regedit /tmp/f.reg >/dev/null 2>&1
  export WINEPATH="Z:${R//\//\\};Z:${S//\//\\}\\bin;Z:\\w\\build\\bin;Z:\\w\\7zip\\7-Zip" WINEQT_QPA_PLATFORM=offscreen WINEQT_QPA_FONTDIR="Z:/usr/share/fonts/truetype/dejavu" QT_PLUGIN_PATH="Z:${P//\//\\}"
  cp -r /w/build/bin /tmp/bin; cd /tmp/bin # (some write beside the program)
  [ $# -gt 0 ] || set -- $(ls *test.exe | sed 's/\.exe//')
  printf '%s\n' "$@" | xargs -P 8 -I{} sh -c \
    'timeout 150 wine {}.exe -o "Z:\\w\\wine\\{}.log,txt" >/dev/null 2>&1; echo "{} $? $(tr -d "\r" < /w/wine/{}.log | grep -a ^Totals)"' | sort
  exit
fi
A=/tmp/panero; mkdir -p $A/plugins/kf5 $A/lib; cp -r /w/stage/bin/. $A/; cp $R/*.dll $S/bin/kio*.exe $S/bin/qpdf.exe $A/; cp -n $S/bin/*.dll $A/ 2>/dev/null
cp $S/bin/data/icontheme.rcc $A/data/; cp $S/bin/data/icons/breeze-dark/breeze-icons-dark.rcc $A/data/icontheme-dark.rcc; cp -r $P/platforms $P/styles $P/imageformats $P/iconengines $A/plugins/
cp -r $P/kf5/kio $P/kf5/kiod $P/kf5/parts $A/plugins/kf5/ 2>/dev/null; cp -r /w/stage/lib/panero/plugins/. $A/plugins/
printf '[Paths]\nPrefix=.\nPlugins=plugins\nData=data\n' > $A/qt.conf
D="$WINEPREFIX/drive_c/Data"; mkdir -p "$D/Photos" "$D/Letters"; cp /w/wine/files/* "$D/"; cd $A
shot() { import -window root "/w/wine/pictures/$1.png"; echo "$1: $(xdotool search --name . getwindowname %@ 2>/dev/null | grep Panero | tr '\n' ';')"; }
for t in "pdf form.pdf" "text notes.md" "photos photo.jpg" "player tone.wav"; do set -- $t
  timeout 22 wine panero.exe --tool $1 "C:\\Data\\$2" > /w/wine/$1.log 2>&1 &
  for i in $(seq 15); do sleep 1; xdotool search --name "$2 - Panero" >/dev/null 2>&1 && break; done; sleep 5; shot $1; wait $!; sleep 1
done
timeout 45 wine panero.exe 'C:\Data' > /w/wine/main.log 2>&1 &
for i in $(seq 25); do sleep 1; xdotool search --name 'Welcome to Panero' >/dev/null 2>&1 && break; done; sleep 2; shot welcome
at=$(xdotool search --name 'Welcome to Panero' getwindowgeometry --shell | grep -E '^(X|Y|HEIGHT)=' | tr '\n' ';'); eval "$at"
xdotool mousemove $((X + 65)) $((Y + HEIGHT - 28)) click 1; sleep 11; xdotool mousemove 700 420; sleep 1; shot main
I
python3 - "$OUT/files" <<'P'
import math, struct, sys, wave
out = sys.argv[1]
with wave.open(out + "/tone.wav", "wb") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(22050)
    w.writeframes(b"".join(struct.pack("<h", int(8000 * math.sin(i / 9))) for i in range(22050 * 20)))
with open(out + "/notes.md", "w") as f:
    f.write("# Garden\n\n- [x] roses\n- [ ] tulips\n\nThe **first** bed gets *sun* all day.\n\n| Bed | Plants |\n|---|---|\n| 1 | 12 |\n| 2 | 8 |\n")
P
convert -size 1200x800 gradient:'#ffb000-#2050c0' "$OUT/files/photo.jpg"; [ -e "$OUT/files/form.pdf" ] || cp "$ROOT/build/windows-check/form.pdf" "$OUT/files/" 2>/dev/null || convert -size 1240x1754 xc:white -pointsize 60 -annotate +120+200 "A letter" "$OUT/files/form.pdf"
docker run --rm --network none -u "$(id -u):$(id -g)" -v "$W:/w" -v "$ROOT:/src:ro" panero-wine-check bash /w/wine/inside.sh "${1:-tests}" "${@:2}"
