#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# GUI check of Quick View (D-022) under Xvfb with an isolated profile:
#  1. Ctrl+Q turns the right panel into a viewer of the left panel's cursor;
#     the cursor moves over a folder, a photo, an animated GIF, code, Latin-1
#     text, a zip, a PDF, a WAV and a binary file; each must show its page.
#  2. Fast cursor movement loads only the item where the cursor stops.
#     Switching between syntax-highlighted HTML, an image and a short
#     log must also keep working after the HTML text blocks are replaced.
#  3. Tab moves the focus into the viewer, Esc back; Ctrl+Q again shows the
#     right panel exactly as before (screenshot comparison of that half).
#  4. Cloud rule: a "cloud drive" folder (Panero's mount base below
#     XDG_CACHE_HOME, a slow path) shows "Press Space to load"; strace checks
#     that the GUI thread never opens the file, Space loads it in a worker.
#  5. Audio and video (Panero Player's engine, libmpv; Phase 27): a video's first
#     frame, Space plays, "Open in Player" continues at the same time, an
#     album's cover, a damaged file, F3; the program links no libmpv or FFmpeg.
#     No sound is made (PANERO_PLAYER_AUDIO_OUTPUT=null).
# Screenshots: build/quickview-shots. Uses the staged build (build/stage).
# Extra libraries (e.g. a local sysroot) can
# be passed with LD_LIBRARY_PATH and QT_PLUGIN_PATH; they are kept.
#
#   dev/scripts/gui-quickview-test.sh
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
export PANERO_DEV_HOME="$ROOT/build/dev-quickview"
"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
DEVHOME="$PANERO_DEV_HOME"
DATA="$ROOT/build/dev-quickview-data"
SHOTS="$ROOT/build/quickview-shots"
LOG="$ROOT/build/quickview-test.log"
rm -rf "$DATA" "$SHOTS"; mkdir -p "$DATA/L/0-Project/src" "$DATA/R/right-side-folder" "$SHOTS"
: > "$LOG"
CHECK_LOG="$LOG" # (check: lib/test-env.sh)
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }

# ---- test files (sorted: folder first, then 1..8)
L="$DATA/L"
head -c 300000 /dev/urandom > "$L/0-Project/src/blob.bin"
head -c 20000 /dev/urandom > "$L/0-Project/readme.md"
convert -size 1600x1000 gradient:'#1e3a8a'-'#f59e0b' -fill white -pointsize 90 -gravity center \
  -annotate 0 'Quick View' "$L/1-photo.jpg"
convert -delay 25 -size 160x160 xc:'#dc2626' xc:'#16a34a' xc:'#2563eb' -loop 0 "$L/2-anim.gif"
cat > "$L/3-code.cpp" <<'EOF'
// Quick View syntax colours
#include <iostream>

int main(int argc, char **argv)
{
    for (int i = 0; i < argc; ++i)
        std::cout << "argument " << i << ": " << argv[i] << '\n';
    return 0; // done
}
EOF
printf 'Gr\xf6\xdfe und Gewicht: sch\xf6n, Stra\xdfe, \xc4rger, \xd6l, \xdcbung.\nCaf\xe9 cr\xe8me br\xfbl\xe9e.\n' > "$L/4-notes.txt"
python3 -I - "$L" <<'EOF'
import sys, zipfile, struct, wave, math, os
d = sys.argv[1]
with zipfile.ZipFile(os.path.join(d, "5-archive.zip"), "w") as z:
    z.writestr("docs/readme.txt", "hello from the zip\n")
    z.writestr("docs/manual.txt", "x" * 5000)
    z.writestr("image/data.bin", os.urandom(2048))
# a three-page PDF with distinguishable content and a landscape middle page
objs = []
objs.append(b"<< /Type /Catalog /Pages 2 0 R >>")
objs.append(b"<< /Type /Pages /Kids [3 0 R 5 0 R 7 0 R] /Count 3 >>")
def page(contents, width=595, height=842):
    return b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %d %d] /Contents %d 0 R /Resources << /Font << /F1 9 0 R >> >> >>" % (width, height, contents)
def stream(text):
    s = b"0.15 0.35 0.75 rg 50 200 495 180 re f BT /F1 40 Tf 1 1 1 rg 80 280 Td (" + text + b") Tj ET"
    return b"<< /Length %d >>\nstream\n" % len(s) + s + b"\nendstream"
objs.append(page(4)); objs.append(stream(b"Panero Quick View"))
objs.append(page(6, 842, 595)); objs.append(stream(b"Page two"))
objs.append(page(8)); objs.append(stream(b"Last page"))
objs.append(b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>")
out = b"%PDF-1.4\n"
offsets = []
for i, o in enumerate(objs, 1):
    offsets.append(len(out))
    out += b"%d 0 obj\n" % i + o + b"\nendobj\n"
xref = len(out)
out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1)
for off in offsets:
    out += b"%010d 00000 n \n" % off
out += b"trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n" % (len(objs) + 1, xref)
open(os.path.join(d, "6-doc.pdf"), "wb").write(out)
w = wave.open(os.path.join(d, "7-sound.wav"), "wb")
w.setnchannels(1); w.setsampwidth(2); w.setframerate(22050)
w.writeframes(b"".join(struct.pack("<h", int(8000 * math.sin(i / 10))) for i in range(22050)))
w.close()
EOF
head -c 5000 /dev/urandom > "$L/8-data.bin"
{
  printf '%s\n' '<!doctype html>' '<html><style>'
  for i in $(seq 1 400); do
    printf '.item-%s { color: #369; }\n' "$i"
  done
  printf '%s\n' '</style><body>' '<!-- Multi-line HTML comment' '     with a closing line. -->' '</body></html>'
} > "$L/9a-preview.html"
cp "$L/1-photo.jpg" "$L/9b-preview.jpg"
printf '%s\n' 'Short transfer log' 'Complete' > "$L/9c-preview.log"
# Markdown (TOOLS-SPEC §8): formatted by default; the local image loads, the web one never
printf '%s\n' '# Trip notes' '' 'Some **bold** text, *italic* and a [link](https://example.com).' '' \
  '- first item' '- second item' '' '| Day | Place |' '|---|---|' '| 1 | Lisbon |' '| 2 | Porto |' '' \
  '![the photo](1-photo.jpg)' '' '![from the web](https://example.com/never.png)' '' '```' 'code block' '```' > "$L/9d-readme.md"
for i in 1 2 3; do echo "right $i" > "$DATA/R/right file $i.txt"; done

STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
LIBS=$(ldd "$STAGE/usr/bin/panero")
PLAYER_PLUGIN=$(ls "$STAGE/usr/lib/"*/panero/plugins/tools/panero_player.so 2>/dev/null | head -1)
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$(mktemp -d /tmp/panero-qv-run.XXXXXX)" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 \
       PANERO_UI_TRACE=1 PANERO_QUICKVIEW_TRACE=1 PANERO_PLAYER_AUDIO_OUTPUT=null
mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"; unset WAYLAND_DISPLAY
# (a short runtime folder: socket paths below a deep build folder exceed 108 bytes)
# the "cloud drive": a folder below Panero's mount base is a slow path
CLOUD="$XDG_CACHE_HOME/panero/mounts/TestDrive"
mkdir -p "$CLOUD"
seq 1 20000 > "$CLOUD/a-cloud-notes.txt"
cp "$L/1-photo.jpg" "$CLOUD/b-cloud-photo.jpg"

source "$ROOT/dev/scripts/lib/xvfb.sh"; start_xvfb 1400x900x24
RUNLOG="$DEVHOME/quickview-run.log"
STRACE="$DEVHOME/quickview.strace"
k() { xdotool key "$@"; sleep 0.4; }
lines() { wc -l < "$RUNLOG"; }
# last page line of the trace
page_is() { # expected page, item
  grep 'quickview: page=' "$RUNLOG" | tail -1 | grep -q "page=$1 item=$2"
}
now() { # focus view|panel, open opened|closed: within 5 s it is so
  local i last; for ((i = 0; i < 25; i++)); do
    last=$(grep -aoE "quickview: $([ "$1" = focus ] && echo 'focus=(view|panel)' || echo '(opened|closed)')" "$RUNLOG" | tail -1)
    [[ $last == *[\ =]$2 ]] && return 0; sleep 0.2; done
  tail -n 12 "$RUNLOG"; return 1
}
wait_page() { # page item: up to 8 s
  for _ in $(seq 1 40); do page_is "$1" "$2" && return 0; sleep 0.2; done
  return 1
}
wait_rendered() {
  for _ in $(seq 1 40); do
    grep -q "quickview: pdf rendered page=$1 item=6-doc.pdf" "$RUNLOG" && return 0
    sleep 0.2
  done
  return 1
}
RUN=0 # (the log of each phase: run-1.log, …)
start() { # left folder, strace?
  : > "$RUNLOG"
  if [[ "${2:-}" == strace ]]; then
    dbus-run-session -- strace -f -qq -e trace=openat,open -o "$STRACE" "$STAGE/usr/bin/panero" --left="$1" --right="$DATA/R" >>"$RUNLOG" 2>&1 & APID=$!
  else
    dbus-run-session -- "$STAGE/usr/bin/panero" --left="$1" --right="$DATA/R" >>"$RUNLOG" 2>&1 & APID=$!
  fi
  # (strace on a computer that is busy: the start takes 15 s and more)
  local i; for ((i = 0; i < 240; i++)); do grep -aq 'ui: panel right shows' "$RUNLOG" && grep -aq 'ui: panel left shows' "$RUNLOG" && break; sleep 0.25; done
  sleep 3
  eval $("$ROOT/dev/scripts/xwin.sh")
  # focus the left panel: click its first file row
  # (there is no window manager: the window gets the keyboard when Panero has seen the click,
  # and keys sent before that are lost)
  echo "keyboard before the click: $(xdotool getwindowfocus getwindowname 2>&1)" >> "$LOG"
  xdotool mousemove $((X+500)) $((Y+174)) click 1
  for ((i = 0; i < 60; i++)); do [[ $(xdotool getwindowfocus getwindowname 2>/dev/null) == *Panero* ]] && break; sleep 0.25; done
  echo "keyboard after it: $(xdotool getwindowfocus getwindowname 2>&1) ($i)" >> "$LOG"; sleep 0.5
  k Home
}
# Stops the app, strace and the session's D-Bus daemon by PID (children first).
descendants() { local p; for p in $(pgrep -P "$1"); do descendants "$p"; echo "$p"; done; }
stop() { cp "$RUNLOG" "$SHOTS/run-$((++RUN)).log"; kill $(descendants $APID) 2>/dev/null; sleep 2; kill -9 $(descendants $APID) $APID 2>/dev/null; wait $APID 2>/dev/null; }
right_half() { # the right panel's file list
  convert "$1" -crop 480x540+$((X+775))+$((Y+100)) +repage "$2"; }

# ================= phase 1: file types
start "$L"
shot 00-panels
k ctrl+q; sleep 1
check "Quick View opens" grep -q 'quickview: opened' "$RUNLOG"
check "it opens on the right from the left file list" grep -q 'opened source=left preview=right' "$RUNLOG"
shot 01-parent
k Down; check "folder: size and largest items" wait_page folder 0-Project; sleep 1.5; shot 02-folder
check "folder: calculation finished" grep -q 'quickview: folder done item=0-Project files=2 folders=1' "$RUNLOG"
k Down; check "photo (JPEG)" wait_page image 1-photo.jpg; sleep 0.5; shot 03-photo
k Down; check "animated GIF" wait_page image 2-anim.gif; sleep 0.5; shot 04-gif
k Down; check "code" wait_page text 3-code.cpp; sleep 0.5; shot 05-code
k Down; check "Latin-1 text" wait_page text 4-notes.txt; sleep 0.5; shot 06-latin1
k Down; check "zip contents" wait_page archive 5-archive.zip; sleep 0.5; shot 07-zip
# PDF pages come from Panero PDF's engine (the plugin); the program links no Poppler
check "the program itself links no Poppler" bash -c "[[ '$LIBS' != *libpoppler* ]]"
if [ -f "$STAGE/usr/lib/$LIBDIR/plugins/tools/panero_pdf.so" ]; then
  k Down; check "PDF page" wait_page pdf 6-doc.pdf; sleep 0.5; shot 08-pdf
  check "Panero PDF's engine was loaded for it" grep -q 'quickview: pdf engine loaded' "$RUNLOG"
  check "… without rendering the other pages" bash -c "! grep -q 'pdf rendered page=' '$RUNLOG'"
  xdotool mousemove $((X+950)) $((Y+392)) click --repeat 5 --delay 70 5
  check "wheel scroll renders the next page" wait_rendered 2
  shot 08-pdf-scrolled
  k Tab; k ctrl+End
  check "the final page renders when reached" wait_rendered 3
  shot 08-pdf-last
  k Escape
else
  k Down; check "PDF (no Panero PDF: file info)" wait_page info 6-doc.pdf; shot 08-pdf-info
fi
if [ -n "$PLAYER_PLUGIN" ]; then
  k Down; check "WAV player (Panero Player's engine)" wait_page media 7-sound.wav; sleep 0.5; shot 09-wav
  check "the engine was loaded for it" grep -q 'quickview: media engine loaded' "$RUNLOG"
else
  k Down; check "WAV (no Panero Player: file info)" wait_page info 7-sound.wav; shot 09-wav-info
fi
k Down; check "binary: file info" wait_page info 8-data.bin; shot 10-binary
k Down; check "HTML source opens" wait_page text 9a-preview.html
k Down; check "image after HTML opens" wait_page image 9b-preview.jpg
k Down; check "short log replaces the HTML preview safely" wait_page text 9c-preview.log
k Up; k Up; check "HTML still opens on the way back" wait_page text 9a-preview.html
k Down; k Down; k Down; check "Markdown opens" wait_page text 9d-readme.md; sleep 0.8; shot 10b-markdown
check "Markdown is formatted by default" grep -q 'quickview: markdown formatted in' "$RUNLOG"
ms=$(grep -o 'markdown formatted in [0-9]*' "$RUNLOG" | tail -1 | grep -o '[0-9]*$'); echo "markdown formatting: ${ms:-?} ms" >> "$LOG"
check "Markdown formatting within the 100 ms switch budget" test "${ms:-999}" -lt 100
k Up; k Up; k Up

# ---- fast movement: only where the cursor stops is loaded
before=$(lines)
xdotool key --delay 40 Home Down Down Down Down Down; sleep 1.5
loads=$(tail -n +$((before + 1)) "$RUNLOG" | grep -c 'quickview: load item=')
echo "loads after fast movement: $loads" >> "$LOG"
check "fast movement loads once" test "$loads" -eq 1
check "stopped on the Latin-1 text" wait_page text 4-notes.txt

# ---- Tab into the viewer, Esc back, Tab/Tab
k Tab; sleep 0.5
check "Tab: focus in the viewer" now focus view
shot 11-viewer-focused
k Escape
check "Esc: focus back to the panel" now focus panel
k Down; check "cursor still moves the viewer" wait_page archive 5-archive.zip
before=$(grep -c 'quickview: focus=' "$RUNLOG"); k Tab; k Tab
went() { # there and back since then, within 5 s
  local i; for ((i = 0; i < 25; i++)); do
    [ "$(grep -o 'quickview: focus=[a-z]*' "$RUNLOG" | tail -n +$((before + 1)) | cut -d= -f2 | tr '\n' ' ')" = "view panel " ] && return 0; sleep 0.2; done
  tail -n 12 "$RUNLOG"; return 1
}
check "Tab twice: back in the panel" went

# ---- close: the right panel is back unchanged
grep 'quickview:' "$RUNLOG" > "$SHOTS/trace-files.txt"
k ctrl+q; sleep 1.5
check "Quick View closes" now open closed
shot 12-closed
right_half "$SHOTS/00-panels.png" "$DEVHOME/before.png"; right_half "$SHOTS/12-closed.png" "$DEVHOME/after.png"
diff=$(compare -metric AE "$DEVHOME/before.png" "$DEVHOME/after.png" null: 2>&1 | cut -d' ' -f1)
echo "right panel pixels changed: $diff" >> "$LOG"
check "… right panel restored" test "${diff%.*}" -lt 200
k ctrl+q; now open opened; k ctrl+q
check "toggle twice works" now open closed
xdotool mousemove $((X+820)) $((Y+194)) click 1
k ctrl+q
check "it opens on the right from the right file list" grep -q 'opened source=right preview=right' "$RUNLOG"
shot 12b-right-source
k ctrl+q
k ctrl+alt+o
k ctrl+q
check "it opens on the right with only the right file list kept" bash -c "grep 'quickview: opened' '$RUNLOG' | tail -1 | grep -q 'source=right preview=right'"
k ctrl+q
k ctrl+alt+o
k ctrl+alt+r
shot 12c-vertical-before
k ctrl+q
shot 12d-vertical-preview
grep -E 'quickview: (opened|closed)' "$RUNLOG" > "$SHOTS/trace-layout.txt"
check "it opens on the right from a vertical split" bash -c "grep 'quickview: opened' '$RUNLOG' | tail -1 | grep -q 'source=right preview=right'"
k ctrl+q
k ctrl+alt+r
stop

# ================= phase 2: cloud rule (GUI thread never opens the file)
start "$CLOUD" strace
k ctrl+q; sleep 1
# a drive's top folder has no "..": the cursor starts on the first file
check "cloud text: waiting for Space" wait_page waiting a-cloud-notes.txt; sleep 0.5; shot 13-cloud-waiting
k Down; check "cloud photo: waiting for Space" wait_page waiting b-cloud-photo.jpg
sleep 1
MAIN=$(head -1 "$STRACE" | awk '{print $1}')
check "… strace: main thread found" test -n "$MAIN"
check "… no file opened before Space" bash -c "! grep -E 'cloud-(notes|photo)' '$STRACE' | grep -q 'openat'"
k space; check "Space loads the photo" wait_page image b-cloud-photo.jpg; sleep 0.5; shot 14-cloud-loaded
k Up; check "next cloud file waits again" wait_page waiting a-cloud-notes.txt
k space; check "Space loads the text" wait_page text a-cloud-notes.txt
sleep 0.5
opened=$(grep -E 'cloud-(notes|photo)' "$STRACE" | grep 'openat' | grep -v ENOENT)
echo "opens of the cloud files:" >> "$LOG"; echo "$opened" >> "$LOG"
check "cloud files opened after Space" test -n "$opened"
check "… never by the GUI thread ($MAIN)" bash -c "! grep -E 'cloud-(notes|photo)' '$STRACE' | grep openat | grep -q '^$MAIN '"
grep 'quickview:' "$RUNLOG" > "$SHOTS/trace-cloud.txt"
stop

# ================= phase 3: audio and video (Panero Player's engine)
check "the program links no libmpv, FFmpeg or Qt Multimedia" bash -c "! grep -qE 'libmpv|libavformat|libavcodec|Qt5Multimedia' <<< \"\$1\"" _ "$LIBS"
if [ -n "$PLAYER_PLUGIN" ] && command -v ffmpeg >/dev/null; then
  M="$DATA/M"; mkdir -p "$M"
  ffmpeg -nostdin -loglevel error -y -f lavfi -i testsrc2=size=640x360:rate=25:duration=20 \
    -f lavfi -i sine=frequency=440:duration=20 -c:v libx264 -preset ultrafast -pix_fmt yuv420p -c:a aac -shortest "$M/a-clip.mp4"
  ffmpeg -nostdin -loglevel error -y -f lavfi -i smptebars=size=320x320 -frames:v 1 "$DEVHOME/cover.png"
  ffmpeg -nostdin -loglevel error -y -f lavfi -i sine=frequency=330:duration=6 -i "$DEVHOME/cover.png" -map 0 -map 1 \
    -c:a libmp3lame -b:a 64k -c:v png -disposition:v attached_pic -metadata title="Morning Song" \
    -metadata artist="Panero Test" -metadata album="Fixtures" "$M/b-song.mp3"
  head -c 200000 /dev/urandom > "$M/c-broken.mp4"
  start "$M"
  k ctrl+q; sleep 1
  k Down; check "video: the media page" wait_page media a-clip.mp4
  sleep 2; shot 15-video-first-frame
  check "video: shown as a video with its length" grep -q 'quickview: media item=a-clip.mp4 video=1 cover=0 length=20' "$RUNLOG"
  check "video: … paused at the start" bash -c "! grep -q 'quickview: media paused=0' '$RUNLOG'"
  colours=$(convert "$SHOTS/15-video-first-frame.png" -crop 420x200+$((X+800))+$((Y+160)) +repage -format %k info: 2>/dev/null)
  echo "video first frame colours: $colours" >> "$LOG"
  check "video: the first frame is drawn" test "${colours:-0}" -gt 40
  k Tab; check "Tab: focus on the play button" bash -c "grep 'quickview: focus=' '$RUNLOG' | tail -1 | grep -q 'focus=view'"
  k space
  for _ in $(seq 1 20); do grep -q 'quickview: media paused=0' "$RUNLOG" && break; sleep 0.25; done
  check "Space plays" grep -q 'quickview: media paused=0' "$RUNLOG"
  sleep 1.5; k Right; sleep 1
  shot 16-video-playing
  at=$(grep -o 'media open-in-player=[0-9]*,[0-9]*' "$RUNLOG" | tail -1 | grep -o '[0-9]*,[0-9]*')
  check "Open in Player: its place is known" test -n "$at"
  xdotool mousemove $((X+${at%,*})) $((Y+${at#*,})) click 1
  for _ in $(seq 1 40); do grep -q 'ui: player play a-clip.mp4 from' "$RUNLOG" && break; sleep 0.25; done
  from=$(grep -o 'ui: player play a-clip.mp4 from [0-9-]*' "$RUNLOG" | tail -1 | grep -o '[0-9-]*$')
  echo "Open in Player continued at: ${from:-?} ms" >> "$LOG"
  check "Open in Player continues at the same time (after 5 s)" test "${from:-0}" -ge 5000
  check "Quick View paused for it" bash -c "grep 'quickview: media paused=' '$RUNLOG' | tail -1 | grep -q 'paused=1'"
  sleep 1.5; shot 17-player-continues
  pw=$(xdotool search --onlyvisible --class 'panero\.player' 2>/dev/null | head -1)
  check "the Player window is open" test -n "$pw"
  [ -n "$pw" ] && { xdotool windowfocus --sync "$pw" 2>/dev/null; sleep 0.3; xdotool key --clearmodifiers ctrl+w; sleep 1; }
  check "Ctrl+W closes the Player" bash -c "[ -z \"\$(xdotool search --onlyvisible --class 'panero\\.player' 2>/dev/null)\" ]"
  mw=$(xdotool search --onlyvisible --name "Panero" 2>/dev/null | head -1)
  [ -n "$mw" ] && xdotool windowfocus --sync "$mw" 2>/dev/null
  xdotool mousemove $((X+500)) $((Y+196)) click 1; sleep 0.5
  check "back on the video" wait_page media a-clip.mp4
  k Down; check "music: the media page" wait_page media b-song.mp3
  sleep 1; shot 18-music-cover
  check "music: its cover is shown" grep -q 'quickview: media item=b-song.mp3 video=0 cover=1' "$RUNLOG"
  k Down; check "damaged file: file info" wait_page info c-broken.mp4; shot 19-damaged
  k Up; k Up; check "back on the video again" wait_page media a-clip.mp4
  before=$(grep -c 'ui: player play a-clip.mp4' "$RUNLOG")
  k F3
  for _ in $(seq 1 40); do [ "$(grep -c 'ui: player play a-clip.mp4' "$RUNLOG")" -gt "$before" ] && break; sleep 0.25; done
  check "F3 opens the video in Panero Player" test "$(grep -c 'ui: player play a-clip.mp4' "$RUNLOG")" -gt "$before"
  pw=$(xdotool search --onlyvisible --class 'panero\.player' 2>/dev/null | head -1)
  [ -n "$pw" ] && { xdotool windowfocus --sync "$pw" 2>/dev/null; sleep 0.3; xdotool key --clearmodifiers ctrl+w; sleep 1; }
  grep -E 'quickview: media|ui: (player play|tool player)' "$RUNLOG" > "$SHOTS/trace-media.txt"
  stop
else
  echo "SKIP  audio and video (no Panero Player plugin or no ffmpeg)" | tee -a "$LOG"
fi

kill $XPID 2>/dev/null
rm -rf "$XDG_RUNTIME_DIR"
echo "passed $PASS, failed $FAIL (screenshots: $SHOTS, log: $LOG)"
[[ $FAIL == 0 ]]
