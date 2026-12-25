#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# The folder that the Windows installer (panero.iss) packs, from an MSYS2 UCRT64 build tree.
#   dev/windows/package.sh <build-dir> <install-prefix> <dist-dir>
#   -> <dist-dir>/panero-<version>-windows-x64/Panero
#      <dist-dir>/filetypes.iss: the installer's entries for "Open with"
#   panero.exe, *.dll           Panero and every library it loads
#   panero-photos.exe, …        the tools' names and icons for Windows (app/windows/launcher.cpp)
#   kioslave5.exe, kiod5.exe    KDE's helpers for reading folders and archives
#   panero-trim.exe, qpdf.exe   what Panero Player and Panero PDF start
#   7-Zip/                      archives
#   qt.conf, plugins/           Plugins=plugins; Panero's tools in plugins/tools
#   data/                       UI files, Panero's data, icons (Qt finds <exe dir>/data)
#   share/poppler/              Poppler's tables for Asian text in PDFs
#   licenses/                   the licence texts; LIBRARIES.txt: each library with its source
set -euo pipefail

build=$1 stage=$2 dist=$3
P=${MINGW_PREFIX:-/ucrt64}
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)

cmake --install "$build" --prefix "$stage" | tail -3

ver=$(sed -n 's/^set(VERSION "\(.*\)")/\1/p' "$root/CMakeLists.txt")
name="panero-$ver-windows-x64"
out="$dist/$name/Panero"
rm -rf "$dist"
mkdir -p "$out/plugins/kf5" "$out/data" "$out/licenses"

# panero.exe, and a program with its own name and icon for each tool
cp "$stage/bin/panero.exe" "$stage"/bin/panero-{photos,pdf,player,text}.exe "$out/"
# started by Panero Player (Trim) and Panero PDF
cp "$stage/bin/panero/panero-trim.exe" "$P/bin/qpdf.exe" "$out/"
# KIO 5 runs its workers in kioslave5.exe; kiod5 hosts the password/SSL modules.
cp "$P/bin/kioslave5.exe" "$P/bin/kiod5.exe" "$out/"

# Qt plugins (platform, Windows styles, image formats, SVG icons)
for d in platforms styles imageformats iconengines; do
    cp -r "$P/share/qt5/plugins/$d" "$out/plugins/"
done
# KDE plugins: KIO workers (file, trash = Recycle Bin, ftp, http, ...) and kiod modules, the
# text editor as a part, what reads a file's details
for d in kio kiod parts kfilemetadata; do
    cp -r "$P/share/qt5/plugins/kf5/$d" "$out/plugins/kf5/"
done
# Panero PDF, Player and Text (Photos is in panero.exe)
cp -r "$stage/lib/panero/plugins/tools" "$out/plugins/"
for t in pdf player text; do
    [ -f "$out/plugins/tools/panero_$t.dll" ] || { echo "missing tool: $t" >&2; exit 1; }
done
# what filetypes.txt promises for Photos, besides Qt's own formats (kimageformats.sh)
for f in heif avif jxl raw psd xcf qoi exr; do
    [ -f "$out/plugins/imageformats/kimg_$f.dll" ] || { echo "missing picture format: $f" >&2; exit 1; }
done
# Panero's own KIO workers (krarc: browse archives; mtp: phones)
find "$stage" -iname 'kio_krarc.dll' -o -iname 'krarc.dll' -o -iname 'mtp.dll' | while read -r f; do
    cp "$f" "$out/plugins/kf5/kio/"
done
find "$out/plugins" -name '*.dll.a' -delete

# Data: Panero UI files, layouts, colour schemes, icons, translations.
# ECM installs data to bin/data on Windows (Qt looks in <exe dir>/data).
for d in "$stage/bin/data" "$stage/share"; do
    [ -d "$d" ] && cp -r "$d/." "$out/data/"
done
for f in kxmlgui5/panero/paneroui.rc panero/layout.xml; do
    [ -f "$out/data/$f" ] || { echo "missing data file: $f" >&2; exit 1; }
done
# Breeze icon theme as one resource file (KIconThemes loads data/icontheme.rcc)
cp "$P/bin/data/icontheme.rcc" "$out/data/"
# … and its variant for the dark appearance (PaneroAppearance loads it)
cp "$P/bin/data/icons/breeze-dark/breeze-icons-dark.rcc" "$out/data/icontheme-dark.rcc"

mkdir -p "$out/share"
cp -r "$P/share/poppler" "$out/share/"

cat > "$out/qt.conf" <<'EOF'
[Paths]
Prefix=.
Plugins=plugins
EOF

# not libdvdcss (see there): Panero plays files, no discs
gcc -O2 -shared -s -o "$out/libdvdcss-2.dll" "$here/nodvdcss.c"

# Copy every DLL the executables and plugins import, until nothing new appears.
changed=1
while [ "$changed" = 1 ]; do
    changed=0
    while read -r f; do
        for d in $(objdump -p "$f" | sed -n 's/^\s*DLL Name: //p'); do
            [ -e "$out/$d" ] && continue
            if [ -e "$P/bin/$d" ]; then
                cp "$P/bin/$d" "$out/"
                changed=1
            fi
        done
    done < <(find "$out" -iname '*.exe' -o -iname '*.dll')
done

# 7-Zip for Pack / Unpack and archive browsing (zip, 7z, rar, the tar family, gzip,
# bzip2, xz): the official x64 release at a
# pinned version, checked by SHA-256. 7z.exe and 7z.dll go to "7-Zip", where
# Panero looks first (KrArcBaseManager::findExecutable). Licence: GNU LGPL with
# the unRAR restriction (License.txt).
sz_ver=26.06 sz_tag=2606
sz_sha=9b697f65ecc2d9b0152f5ee96d72dde522a7827690349d9307935dacf40f42ec
sz_dl="$build/7z$sz_tag-x64.exe"
if [ ! -f "$sz_dl" ] || ! echo "$sz_sha  $sz_dl" | sha256sum -c --status; then
    curl -fsSL --retry 3 -o "$sz_dl" "https://github.com/ip7z/7zip/releases/download/$sz_ver/7z$sz_tag-x64.exe" \
        || curl -fsSL --retry 3 -o "$sz_dl" "https://www.7-zip.org/a/7z$sz_tag-x64.exe"
fi
echo "$sz_sha  $sz_dl" | sha256sum -c
mkdir -p "$out/7-Zip"
# the installer is a 7z self-extracting archive; libarchive's bsdtar reads it
sz_tar=$(command -v bsdtar || echo /c/Windows/System32/tar.exe)
"$sz_tar" -xf "$sz_dl" -C "$out/7-Zip" 7z.exe 7z.dll License.txt readme.txt History.txt
cp "$out/7-Zip/License.txt" "$out/licenses/7-Zip-License.txt"
cp "$here/7-Zip/LGPL-2.1.txt" "$out/licenses/7-Zip-LGPL-2.1.txt"
"$out/7-Zip/7z.exe" i > "$build/7z-info.txt" && head -3 "$build/7z-info.txt"

# Licences and where the source is (GPL): Panero, Krusader, and each library's package
cp "$root"/LICENSES/*.txt "$out/licenses/"
cp "$here/README-installed.txt" "$out/README.txt"
mkdir -p "$out/licenses/libraries"
find "$out" -iname '*.dll' -o -iname '*.exe' | sed 's|.*/||' | sort -u > "$build/shipped.txt"
{
    echo "The libraries in this folder are MSYS2's builds (https://www.msys2.org/), unchanged;"
    echo "KDE's picture formats (kimageformats) are built by Panero from KDE's source."
    echo "Each line: package, version, licence, home page, source code."
    echo "The licence texts are in the folder \"libraries\". FFmpeg is under the GNU GPL version 3"
    echo "or later, so this folder as a whole is, too; Panero alone is under version 2 or later."
    echo
    pacman -Ql $(pacman -Qq | grep '^mingw-w64-ucrt-x86_64-') \
        | awk -v P="$P/" 'NR == FNR { ours[$1] = 1; next }
            index($2, P "bin/") == 1 || index($2, P "share/qt5/plugins/") == 1 { n = $2; sub(/.*\//, "", n); if (n in ours) print $1 }' "$build/shipped.txt" - \
        | sort -u | while read -r package; do
        desc=/var/lib/pacman/local/$package-$(pacman -Q "$package" | cut -d' ' -f2)/desc
        field() { awk -v k="%$1%" '$0 == k { on = 1; next } /^$/ { on = 0 } on' "$desc" | tr '\n' ' ' | sed 's/ $//'; }
        version=$(field VERSION) short=${package#mingw-w64-ucrt-x86_64-}
        printf '%s\t%s\t%s\t%s\thttps://repo.msys2.org/mingw/sources/%s-%s.src.tar.zst\n' \
            "$short" "$version" "$(field LICENSE | sed 's/spdx://g')" "$(field URL)" "$(field BASE)" "${version/:/~}"
        [ -d "$P/share/licenses/$short" ] && cp -r "$P/share/licenses/$short" "$out/licenses/libraries/"
        true
    done
    # built by kimageformats.sh, unchanged as well
    kimg=$(sed -n 's/^version=//p' "$here/kimageformats.sh")
    printf 'kimageformats\t%s\tLGPL-2.0-or-later AND LGPL-2.1-or-later\thttps://community.kde.org/Frameworks\thttps://download.kde.org/Attic/frameworks/%s/kimageformats-%s.tar.xz\n' \
        "$kimg" "${kimg%.*}" "$kimg"
    cp -r "$P/share/licenses/kimageformats" "$out/licenses/libraries/"
} > "$out/licenses/LIBRARIES.txt"
[ "$(grep -c 'repo.msys2.org' "$out/licenses/LIBRARIES.txt")" -gt 100 ] || { echo "the list of libraries is incomplete" >&2; exit 1; }

# "Open with" and Windows' default apps: from filetypes.txt
{
echo "Root: HKA; Subkey: \"Software\\Panero\"; ValueType: none; Flags: uninsdeletekeyifempty"
while IFS='|' read -r name kind text endings; do
    exe="{app}\\panero-${name,,}.exe" id="Panero.$name"
    keys="Software\\Panero\\$name\\Capabilities"
    echo "Root: HKA; Subkey: \"Software\\Classes\\$id\"; ValueType: string; ValueName: \"\"; ValueData: \"$kind\"; Flags: uninsdeletekey"
    echo "Root: HKA; Subkey: \"Software\\Classes\\$id\\DefaultIcon\"; ValueType: string; ValueName: \"\"; ValueData: \"$exe,0\""
    echo "Root: HKA; Subkey: \"Software\\Classes\\$id\\shell\\open\\command\"; ValueType: string; ValueName: \"\"; ValueData: \"\"\"$exe\"\" \"\"%1\"\"\""
    echo "Root: HKA; Subkey: \"Software\\Panero\\$name\"; ValueType: none; Flags: uninsdeletekeyifempty"
    echo "Root: HKA; Subkey: \"$keys\"; ValueType: string; ValueName: \"ApplicationName\"; ValueData: \"Panero $name\"; Flags: uninsdeletekey"
    echo "Root: HKA; Subkey: \"$keys\"; ValueType: string; ValueName: \"ApplicationDescription\"; ValueData: \"$text\""
    echo "Root: HKA; Subkey: \"$keys\"; ValueType: string; ValueName: \"ApplicationIcon\"; ValueData: \"$exe,0\""
    echo "Root: HKA; Subkey: \"Software\\RegisteredApplications\"; ValueType: string; ValueName: \"Panero $name\"; ValueData: \"$keys\"; Flags: uninsdeletevalue"
    for ending in $endings; do
        echo "Root: HKA; Subkey: \"$keys\\FileAssociations\"; ValueType: string; ValueName: \".$ending\"; ValueData: \"$id\""
        echo "Root: HKA; Subkey: \"Software\\Classes\\.$ending\\OpenWithProgids\"; ValueType: string; ValueName: \"$id\"; ValueData: \"\"; Flags: uninsdeletevalue uninsdeletekeyifempty"
    done
done < <(grep -v '^#' "$here/filetypes.txt")
} > "$dist/filetypes.iss"

du -sh "$out"
du -k "$out"/*.dll | sort -rn | head -12
echo "$(ls "$out"/*.dll | wc -l) libraries"
