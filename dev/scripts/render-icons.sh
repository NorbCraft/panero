#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Regenerate the committed PNG exports of the Panero icon from the SVG sources.
set -euo pipefail
cd "$(dirname "$0")/../../app/icons/panero"
ID=io.github.norbcraft.panero
for s in 16 22 24; do rsvg-convert -w $s -h $s $ID-small.svg -o $s-apps-$ID.png; done
for s in 32 48 64 128 256; do rsvg-convert -w $s -h $s $ID.svg -o $s-apps-$ID.png; done
cp $ID.svg sc-apps-$ID.svg
# The image viewer: raster sizes too, so taskbars that pick a fixed size find one.
VIEWER=$ID.imageviewer
for s in 16 22 24 32 48 64 128 256; do rsvg-convert -w $s -h $s panero-image-viewer.svg -o $s-apps-$VIEWER.png; done
# The tools' launchers (PDF, Player, Text): raster sizes as well (a taskbar showed no icon
# for an SVG-only launcher icon that GdkPixbuf could not read, 0.8.0~dev.1).
for tool in pdf player text; do
  for s in 16 22 24 32 48 64 128 256; do rsvg-convert -w $s -h $s panero-$tool.svg -o $s-apps-$ID.$tool.png; done
done
echo "rendered $(ls *-apps-$ID*.png | wc -l) PNGs"
# Windows icon (exe, shortcuts, taskbar): the same PNGs
convert $(for s in 16 24 32 48 64 128 256; do echo "$s-apps-$ID.png"; done) ../../windows/panero.ico
for tool in imageviewer:photos pdf:pdf player:player text:text; do
  convert $(for s in 16 24 32 48 64 128 256; do echo "$s-apps-$ID.${tool%:*}.png"; done) ../../windows/panero-${tool#*:}.ico
done
echo "wrote app/windows/panero*.ico"
