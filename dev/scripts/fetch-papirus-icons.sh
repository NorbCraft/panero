#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Downloads the Papirus icon theme at the release pinned in dev/icons/papirus.sha256,
# checks its SHA-256 and keeps what Panero uses it for: the icons of files,
# folders and drives (D-024).
#
# Usage: dev/scripts/fetch-papirus-icons.sh <output-dir>
# Result: <output-dir>/icons/Papirus, <output-dir>/icons/Papirus-Dark (installed
#         with CMake -DPANERO_ICON_THEMES_DIR=<output-dir>/icons to share/panero/icons)
#         and <output-dir>/COPYING, AUTHORS, SOURCE (GPL-3.0, where from, changes).
# Kept: the contexts places, mimetypes and devices at 16, 22, 24, 32, 48 and 64 px
# (with the @2x folders of HiDPI screens, links in Papirus). The bundled
# theme uses Papirus blue for folders, including the small icons (D-027).
# Panero can recolour folders
# in Settings > Appearance > Folder color. index.theme lists only the kept
# folders. Downloads are cached in <output-dir>/download/. Fails on any mismatch.
set -euo pipefail
out=${1:?usage: fetch-papirus-icons.sh <output-dir>}
here=$(cd "$(dirname "${BASH_SOURCE[0]}")/../icons" && pwd)
tag=$(awk '$1 == "tag" {print $2}' "$here/papirus.sha256")
sum=$(awk '$1 == "sha256" {print $2}' "$here/papirus.sha256")
[ -n "$tag" ] && [ -n "$sum" ] || { echo "no pinned tag/checksum" >&2; exit 1; }
archive="papirus-icon-theme-$tag.tar.gz"
mkdir -p "$out/download"
if [ ! -f "$out/download/$archive" ] || ! echo "$sum  $out/download/$archive" | sha256sum -c --quiet - 2>/dev/null; then
    rm -f "$out/download/$archive" "$out/download/$archive.part"
    curl -fsSL --retry 3 --proto '=https' --tlsv1.2 -o "$out/download/$archive.part" \
        "https://github.com/PapirusDevelopmentTeam/papirus-icon-theme/archive/refs/tags/$tag.tar.gz"
    mv "$out/download/$archive.part" "$out/download/$archive"
fi
echo "$sum  $out/download/$archive" | sha256sum -c --quiet -
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
tar -xzf "$out/download/$archive" -C "$tmp"
src="$tmp/papirus-icon-theme-$tag"
[ -f "$src/Papirus/index.theme" ] && [ -f "$src/Papirus-Dark/index.theme" ] || { echo "unexpected archive layout" >&2; exit 1; }

sizes="16 22 24 32 48 64"
contexts="places mimetypes devices"
# Retain blue from the Papirus folder colour variants.
colours="adwaita black bluegrey breeze brown carmine cyan darkcyan deeporange green grey indigo magenta nordic orange palebrown paleorange pink red teal violet white yaru yellow"

rm -rf "$out/icons"
mkdir -p "$out/icons"
dest=$(cd "$out/icons" && pwd)
# copies one entry, keeping a link as the same (relative) link
copy_entry() { # source path, destination path
    if [ -L "$1" ]; then
        case "$(readlink "$1")" in /*) echo "absolute link: $1" >&2; exit 1 ;; esac
        ln -sfn "$(readlink "$1")" "$2"
    elif [ -d "$1" ]; then
        cp -a "$1" "$2"
    fi
}
for theme in Papirus Papirus-Dark; do
    mkdir -p "$dest/$theme"
    for size in $sizes; do
        dir="${size}x${size}"
        for d in "$dir" "$dir@2x"; do
            [ -e "$src/$theme/$d" ] || [ -L "$src/$theme/$d" ] || continue
            if [ -L "$src/$theme/$d" ]; then
                copy_entry "$src/$theme/$d" "$dest/$theme/$d" # Papirus-Dark/32x32 -> ../Papirus/32x32, 16x16@2x -> 16x16
            else
                mkdir -p "$dest/$theme/$d"
                for ctx in $contexts; do
                    copy_entry "$src/$theme/$d/$ctx" "$dest/$theme/$d/$ctx"
                done
            fi
        done
    done
done
# The default 16 px artwork is monochrome. Use upstream's blue generic
# folder and give the special folders the same colour, retaining their
# distinct outlines. The @2x directories link to the same artwork.
for theme in Papirus Papirus-Dark; do
    places="$dest/$theme/16x16/places"
    [ -f "$places/folder-blue.svg" ] || { echo "missing 16 px blue folder in $theme" >&2; exit 1; }
    ln -sfn folder-blue.svg "$places/folder.svg"
    find "$places" -maxdepth 1 -type f \( -name 'folder-*.svg' -o -name 'user-home.svg' -o -name 'user-desktop.svg' \) \
        -exec sed -i -E '/class="ColorScheme-Text"/s/(fill|stroke):currentColor/\1:#5294e2/g' {} +
done

for colour in $colours; do
    find "$dest" -path '*/places/*' \( -name "folder-$colour.svg" -o -name "folder-$colour-*.svg" \
        -o -name "user-$colour-*.svg" \) \( -type f -o -type l \) -delete
done
# links into what was left out
find "$dest" -xtype l -delete

# PDF files: Papirus draws them with Adobe Acrobat's mark, which matches none of
# its other file icons (the owner's note on 0.10.0~dev.1). Panero's PDF icon is
# Papirus's own text page in PDF red with white lines (the shape of every size kept);
# the links of gzip/xz/lzip PDFs follow it.
for pdf in $(find "$dest" -type f -name application-pdf.svg); do
    generic="$(dirname "$pdf")/text-x-generic.svg"
    [ -e "$generic" ] || { echo "no text-x-generic.svg beside $pdf" >&2; exit 1; }
    sed -e 's/#e4e4e4/#c03630/g' -e 's/#fafafa/#f36961/g' -e 's/style="opacity:0.5"/style="fill:#ffffff"/' \
        "$(readlink -f "$generic")" > "$pdf.new"
    grep -q '#c03630' "$pdf.new" && grep -q 'fill:#ffffff' "$pdf.new" || { echo "unexpected artwork in $generic" >&2; exit 1; }
    mv "$pdf.new" "$pdf"
done
[ -z "$(find "$dest" -type l -lname '/*')" ] || { echo "absolute symlinks left" >&2; exit 1; }

# index.theme: only the kept folders
for theme in Papirus Papirus-Dark; do
    kept=() scaled=()
    for size in $sizes; do
        for ctx in $contexts; do
            [ -d "$dest/$theme/${size}x${size}/$ctx" ] && kept+=("${size}x${size}/$ctx")
            [ -d "$dest/$theme/${size}x${size}@2x/$ctx" ] && scaled+=("${size}x${size}@2x/$ctx")
        done
    done
    [ "${#kept[@]}" -gt 0 ] || { echo "nothing kept for $theme" >&2; exit 1; }
    python3 -I - "$src/$theme/index.theme" "$dest/$theme/index.theme" \
        "$(IFS=,; echo "${kept[*]}")" "$(IFS=,; echo "${scaled[*]}")" <<'EOF'
import sys
source, target, kept, scaled = sys.argv[1], sys.argv[2], sys.argv[3].split(","), sys.argv[4].split(",")
scaled = [s for s in scaled if s]
wanted = set(kept) | set(scaled)
sections, order, current = {}, [], None
for line in open(source, encoding="utf-8").read().splitlines():
    if line.startswith("[") and line.rstrip().endswith("]"):
        current = line.strip()[1:-1]
        order.append(current)
        sections[current] = []
    elif current is not None:
        sections[current].append(line)
missing = [d for d in wanted if d not in sections]
if missing:
    sys.exit("index.theme has no section for: " + ", ".join(missing))
out = ["[Icon Theme]"]
for line in sections["Icon Theme"]:
    if line.startswith("Directories="):
        line = "Directories=" + ",".join(kept)
    elif line.startswith("ScaledDirectories="):
        line = "ScaledDirectories=" + ",".join(scaled)
    elif line.startswith("Comment="):
        line += " (files, folders and drives only, as shipped with Panero)"
    out.append(line)
out.append("X-Panero-Contexts=Places,MimeTypes,Devices")
out.append("")
for name in order:
    if name in wanted:
        body = sections[name]
        while body and not body[-1].strip():
            body = body[:-1]
        out.append("[%s]" % name)
        out.extend(body)
        out.append("")
open(target, "w", encoding="utf-8").write("\n".join(out))
EOF
done
find "$dest" -type f -exec chmod 0644 {} +
find "$dest" -type d -exec chmod 0755 {} +
for theme in Papirus Papirus-Dark; do
    [ -e "$dest/$theme/22x22/places/folder.svg" ] && [ -e "$dest/$theme/48x48/mimetypes/text-plain.svg" ] \
        || { echo "missing icons in $theme" >&2; exit 1; }
    [ "$(readlink "$dest/$theme/22x22/places/folder.svg")" = folder-blue.svg ] \
        || { echo "unexpected folder colour in $theme" >&2; exit 1; }
done
install -m 0644 "$src/LICENSE" "$out/COPYING"
install -m 0644 "$src/AUTHORS" "$out/AUTHORS"
printf 'Papirus icon theme by the Papirus Development Team, GPL-3.0\nhttps://github.com/PapirusDevelopmentTeam/papirus-icon-theme\nrelease %s (%s, SHA-256 %s)\nChanged by Panero (dev/scripts/fetch-papirus-icons.sh): only Papirus and\nPapirus-Dark, only the contexts %s at %s px (and @2x). The default folder\nlinks use the blue artwork. The 16 px special folders use the same blue\nfill with their original shapes. Other colour variants are omitted.\nThe PDF icon is the text page in red with white lines (Papirus draws the\nmark of Adobe Acrobat).\nindex.theme lists only the installed folders.\n' \
    "$tag" "$archive" "$sum" "$(echo $contexts | tr ' ' ',')" "$(echo $sizes | tr ' ' ',')" > "$out/SOURCE"
echo "Papirus icon theme $tag verified -> $dest ($(du -sh "$dest" | cut -f1))"
