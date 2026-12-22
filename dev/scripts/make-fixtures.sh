#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Test fixtures for the tools (Phase 25A, TOOLS-SPEC §9), made here instead of taken
# from anyone's files:
#   PDFs   with Qt's PDF writer (build/bin/panero-fixture-pdf, built with the tests);
#   video  and audio with gst-launch-1.0 (test patterns and tones).
#
#   dev/scripts/make-fixtures.sh [OUTDIR]     (default build/fixtures)
#
# Writes: pdf/one-page.pdf, pdf/twelve-pages.pdf, pdf/mixed-sizes.pdf, pdf/long-300.pdf, pdf/form.pdf,
# video/clip-h264.mp4, video/clip-vp8.webm, video/clip-h264.mkv,
# audio/tone.wav, audio/tone.ogg, audio/tone.mp3, audio/tone.opus, audio/tone.flac;
# with ffmpeg (Panero Player, Phase 27): player/keyframes.mp4 (-turned.mp4, .mkv; Trim),
# player/subtitled.mkv (an embedded subtitle
# track) with player/subtitled.en.srt next to it, player/long.mp4 (6 minutes, for
# resuming), and player/album/ (three tagged tracks, an embedded cover, cover.jpg).
# A format whose encoder is missing is skipped with a note.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${1:-$ROOT/build/fixtures}"
PDF="$ROOT/build/bin/panero-fixture-pdf"
mkdir -p "$OUT/pdf" "$OUT/video" "$OUT/audio"
made=0; skipped=0
ok() { echo "made     $1"; made=$((made + 1)); }
skip() { echo "skipped  $1 ($2)"; skipped=$((skipped + 1)); }
has() { gst-inspect-1.0 "$1" >/dev/null 2>&1; }

# ---- PDFs
if [ -x "$PDF" ]; then
  export QT_QPA_PLATFORM=offscreen
  "$PDF" "$OUT/pdf/one-page.pdf" --pages 1 --title "One page" && ok pdf/one-page.pdf
  "$PDF" "$OUT/pdf/twelve-pages.pdf" --pages 12 --title "Twelve pages" && ok pdf/twelve-pages.pdf
  "$PDF" "$OUT/pdf/mixed-sizes.pdf" --pages 8 --mixed --title "Mixed sizes" && ok pdf/mixed-sizes.pdf
  "$PDF" "$OUT/pdf/long-300.pdf" --pages 300 --title "Three hundred pages" && ok pdf/long-300.pdf
  "$PDF" "$OUT/pdf/form.pdf" --form && ok pdf/form.pdf
else
  skip "PDFs" "build the tests first: $PDF"
fi

# ---- video: 5 s, 640x360, 30 fps, a moving pattern with a tone
gst() { gst-launch-1.0 -q "$@" >/dev/null 2>&1; }
V="videotestsrc num-buffers=150 pattern=ball ! video/x-raw,format=I420,width=640,height=360,framerate=30/1"
A="audiotestsrc num-buffers=215 wave=sine freq=440 ! audioconvert"
if has x264enc && has mp4mux; then
  gst -e $V ! x264enc speed-preset=ultrafast ! mp4mux name=m ! filesink location="$OUT/video/clip-h264.mp4" \
      $A ! avenc_aac ! m. && ok video/clip-h264.mp4 || skip video/clip-h264.mp4 "gst-launch failed"
else skip video/clip-h264.mp4 "x264enc or mp4mux missing"; fi
if has vp8enc && has webmmux; then
  gst -e $V ! vp8enc deadline=1 ! webmmux name=m ! filesink location="$OUT/video/clip-vp8.webm" \
      $A ! vorbisenc ! m. && ok video/clip-vp8.webm || skip video/clip-vp8.webm "gst-launch failed"
else skip video/clip-vp8.webm "vp8enc or webmmux missing"; fi
if has x264enc && has matroskamux; then
  gst -e $V ! x264enc speed-preset=ultrafast ! matroskamux ! filesink location="$OUT/video/clip-h264.mkv" \
      && ok video/clip-h264.mkv || skip video/clip-h264.mkv "gst-launch failed"
else skip video/clip-h264.mkv "matroskamux missing"; fi

# ---- audio: 5 s tone
T="audiotestsrc num-buffers=215 wave=sine freq=523 ! audioconvert"
has wavenc && { gst $T ! wavenc ! filesink location="$OUT/audio/tone.wav" && ok audio/tone.wav; } || skip audio/tone.wav "wavenc"
has vorbisenc && { gst $T ! vorbisenc ! oggmux ! filesink location="$OUT/audio/tone.ogg" && ok audio/tone.ogg; } || skip audio/tone.ogg "vorbisenc"
has lamemp3enc && { gst $T ! lamemp3enc ! filesink location="$OUT/audio/tone.mp3" && ok audio/tone.mp3; } || skip audio/tone.mp3 "lamemp3enc"
has opusenc && { gst $T ! audioresample ! opusenc ! oggmux ! filesink location="$OUT/audio/tone.opus" && ok audio/tone.opus; } || skip audio/tone.opus "opusenc"
has flacenc && { gst $T ! flacenc ! filesink location="$OUT/audio/tone.flac" && ok audio/tone.flac; } || skip audio/tone.flac "flacenc"

# ---- Panero Player: subtitles, a long file, an album (ffmpeg's test sources)
if command -v ffmpeg >/dev/null; then
  mkdir -p "$OUT/player/album"
  ff() { ffmpeg -nostdin -loglevel error -y "$@"; }
  SRT="$OUT/player/subtitled.en.srt"
  printf '1\n00:00:00,500 --> 00:00:02,500\nHello from the side file\n\n2\n00:00:03,000 --> 00:00:04,500\nSecond line\n' > "$SRT"
  ff -f lavfi -i testsrc=size=640x360:rate=25:duration=5 -f lavfi -i sine=frequency=330:duration=5 -i "$SRT" \
     -map 0 -map 1 -map 2 -c:v libx264 -preset ultrafast -c:a aac -c:s srt -metadata:s:s:0 language=deu -metadata:s:s:0 title="Built in" \
     "$OUT/player/subtitled.mkv" && ok player/subtitled.mkv || skip player/subtitled.mkv "ffmpeg failed"
  ff -f lavfi -i testsrc2=size=160x90:rate=5:duration=360 -f lavfi -i sine=frequency=220:duration=360 \
     -c:v libx264 -preset ultrafast -crf 40 -c:a aac -b:a 32k "$OUT/player/long.mp4" && ok player/long.mp4 || skip player/long.mp4 "ffmpeg failed"
  # Trim (MED-3): a key frame every second exactly, B-frames, sound, a date; the same turned and in Matroska
  ff -f lavfi -i testsrc2=size=320x180:rate=30:duration=10 -f lavfi -i sine=frequency=440:duration=10 \
     -c:v libx264 -preset veryfast -bf 2 -x264-params keyint=30:min-keyint=30:scenecut=0 -pix_fmt yuv420p -c:a aac -b:a 64k \
     -metadata creation_time=2026-07-12T10:30:00Z "$OUT/player/keyframes.mp4" && ok player/keyframes.mp4 || skip player/keyframes.mp4 "ffmpeg failed"
  ff -display_rotation 90 -i "$OUT/player/keyframes.mp4" -c copy "$OUT/player/keyframes-turned.mp4" && ok player/keyframes-turned.mp4
  ff -i "$OUT/player/keyframes.mp4" -c copy "$OUT/player/keyframes.mkv" && ok player/keyframes.mkv
  ff -f lavfi -i "testsrc=size=300x300:rate=1:duration=1" -frames:v 1 "$OUT/player/album/cover.jpg" && ok player/album/cover.jpg
  ff -f lavfi -i "smptebars=size=320x320:rate=1:duration=1" -frames:v 1 "$OUT/player/embedded-cover.png"
  n=0
  for title in Morning Noon Evening; do
    n=$((n + 1))
    freq=$((300 + n * 100))
    if [ "$n" = 1 ]; then # an embedded cover
      ff -f lavfi -i sine=frequency=$freq:duration=3 -i "$OUT/player/embedded-cover.png" -map 0 -map 1 -c:a libmp3lame -c:v png \
         -disposition:v attached_pic -id3v2_version 3 -metadata title="$title" -metadata artist="Panero Test" -metadata album="Fixtures" \
         -metadata track=$n "$OUT/player/album/0$n $title.mp3" && ok "player/album/0$n $title.mp3"
    else
      ff -f lavfi -i sine=frequency=$freq:duration=3 -c:a libmp3lame -id3v2_version 3 -metadata title="$title" -metadata artist="Panero Test" \
         -metadata album="Fixtures" -metadata track=$n "$OUT/player/album/0$n $title.mp3" && ok "player/album/0$n $title.mp3"
    fi
  done
  rm -f "$OUT/player/embedded-cover.png"
else
  skip "player/" "ffmpeg missing"
fi

echo "fixtures: $made made, $skipped skipped, in $OUT"
