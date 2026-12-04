#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Builds Panero's AppImage (D-045 B03-B05, Stage D) from the .deb that
# dev/scripts/build-deb.sh made, in a clean ubuntu:24.04 container (the same
# base as the .deb): the .deb's files, its dependencies and the KDE parts it
# uses at run time (KIO workers and their launcher, the Kate editor part,
# thumbnailers, image formats, Breeze icons) are collected by linuxdeploy and
# its Qt plugin, and packed with appimagetool and the static type-2 runtime
# (no libfuse2 needed). Tools: dev/appimage/tools.sha256.
#
# Usage: dev/scripts/build-appimage.sh <panero.deb> [--out <dir>]
# Result: <out>/Panero-<version>-x86_64.AppImage and .zsync (default out: dist)
set -euo pipefail

if ! docker info >/dev/null 2>&1 && [ -z "${PANERO_SG_REEXEC:-}" ] \
        && id -nG "$(id -un)" 2>/dev/null | grep -qw docker; then
    export PANERO_SG_REEXEC=1
    exec sg docker -c "$(printf '%q ' "$0" "$@")"
fi

repo_root=$(git -C "$(dirname "${BASH_SOURCE[0]}")" rev-parse --show-toplevel)
deb=${1:?usage: build-appimage.sh <panero.deb> [--out <dir>]}
shift
out_dir=dist
while [ $# -gt 0 ]; do
    case "$1" in
        --out) out_dir=$2; shift 2 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done
image=${PANERO_BUILD_IMAGE:-ubuntu:24.04}
deb_abs=$(readlink -f "$deb")
mkdir -p "$out_dir"
out_abs=$(cd "$out_dir" && pwd)
tools="$out_abs/appimage-tools"
"$repo_root/dev/scripts/fetch-appimage-tools.sh" "$tools"
# "0.4.0~dev.4-1" -> "0.4.0-dev.4"
version=$(dpkg-deb -f "$deb_abs" Version | sed 's/-[0-9]*$//; s/~/-/')
name="Panero-${version}-x86_64.AppImage"

cache_args=()
if [ -n "${PANERO_APT_CACHE:-}" ]; then
    mkdir -p "$PANERO_APT_CACHE"
    cache_args=(-v "$(cd "$PANERO_APT_CACHE" && pwd):/var/cache/apt/archives")
fi

echo "==> Building $name from $(basename "$deb_abs") in $image"
read -r -d '' container_script <<'EOF' || true
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive
rm -f /etc/apt/apt.conf.d/docker-clean
apt-get update -qq
# Panero with what the .deb depends on and recommends for its own features,
# the Wayland platform plugin, and the tools linuxdeploy needs
apt-get install -y -qq --no-install-recommends /in/panero.deb \
    kio-extras kdegraphics-thumbnailers qtwayland5 libqt5multimedia5-plugins libqt5sql5-sqlite \
    qt5-qmake qtbase5-dev-tools qtdeclarative5-dev-tools file patchelf desktop-file-utils zsync ca-certificates >/dev/null
L=usr/lib/x86_64-linux-gnu
A=/AppDir
rm -rf "$A"; mkdir -p "$A"
dpkg -x /in/panero.deb "$A"

# ---- KDE parts used at run time (from the system the .deb was installed on)
mkdir -p "$A/usr/plugins" "$A/$L/libexec/kf5"
# KIO workers, kiod modules, the Kate part, thumbnailers, file item actions ...
cp -a /$L/qt5/plugins/kf5 "$A/usr/plugins/"
for p in /$L/qt5/plugins/*thumbnail*.so /$L/qt5/plugins/kio*.so; do
    [ -e "$p" ] && cp -a "$p" "$A/usr/plugins/"
done
# the worker launcher and KIO's helper daemons; kioslave5 is also looked up next to
# the application
for x in kioslave5 kiod5 kio_http_cache_cleaner kioexec klauncher; do
    [ -e "/$L/libexec/kf5/$x" ] && cp -a "/$L/libexec/kf5/$x" "$A/$L/libexec/kf5/"
done
# (Qt finds the plugins through usr/bin/qt.conf, so the helpers Panero starts itself
# are copied there too)
cp -a "/$L/libexec/kf5/kioslave5" "/$L/libexec/kf5/kiod5" "$A/usr/bin/"
# Panero's own rclone and key helper next to the program (PaneroRclone::program)
[ -e "$A/$L/libexec/panero/rclone" ] && cp -a "$A/$L/libexec/panero/rclone" "$A/usr/bin/panero-rclone"
[ -e "$A/$L/libexec/panero/panero-cloud-key" ] && cp -a "$A/$L/libexec/panero/panero-cloud-key" "$A/usr/bin/"
# Breeze icons (the fallback theme), MIME and KDE service data
mkdir -p "$A/usr/share/icons"
cp -a /usr/share/icons/breeze /usr/share/icons/breeze-dark /usr/share/icons/hicolor "$A/usr/share/icons/" 2>/dev/null || true
for d in kservices5 kservicetypes5 kf5 katepart5 kio_desktop konqueror; do
    [ -d "/usr/share/$d" ] && cp -a "/usr/share/$d" "$A/usr/share/"
done

# ---- libraries: linuxdeploy follows every program and plugin
# linuxdeploy-plugin-qt stops at a missing plugin folder of a Qt module in use: the
# modules whose plugins are not shipped (text to speech in the editor part) get an
# empty one
for d in sqldrivers texttospeech printsupport mediaservice audio playlistformats bearer position geoservices; do
    mkdir -p "/$L/qt5/plugins/$d"
done
cd /tools
export APPIMAGE_EXTRACT_AND_RUN=1 NO_STRIP=1
export QMAKE=/usr/lib/qt5/bin/qmake QT_SELECT=qt5
export EXTRA_QT_PLUGINS="wayland-shell-integration;wayland-decoration-client;wayland-graphics-integration-client;iconengines;imageformats;platforminputcontexts"
export EXTRA_PLATFORM_PLUGINS="libqwayland-egl.so;libqwayland-generic.so;libqoffscreen.so"
args=(--appdir "$A" --executable "$A/usr/bin/panero" --executable "$A/usr/bin/kioslave5" --executable "$A/usr/bin/kiod5"
      --desktop-file "$A/usr/share/applications/io.github.norbcraft.panero.desktop")
for x in "$A/$L/libexec/kf5/"* "$A/usr/bin/panero-cloud-key"; do
    [ -f "$x" ] && args+=(--executable "$x")
done
while IFS= read -r so; do args+=(--deploy-deps-only "$so"); done < <(find "$A/usr/plugins/kf5" "$A/usr/plugins" -maxdepth 1 -name '*.so')
while IFS= read -r dir; do args+=(--deploy-deps-only "$dir"); done < <(find "$A/usr/plugins/kf5" -mindepth 1 -type d)
[ -d "$A/$L/panero/plugins" ] && args+=(--deploy-deps-only "$A/$L/panero/plugins")
icon=$(find "$A/usr/share/icons/hicolor" -name 'io.github.norbcraft.panero.png' | sort -V | tail -1)
[ -n "$icon" ] && args+=(--icon-file "$icon")
# GStreamer stays the system's: its plugins (Quick View audio and video) must match
# the library that loads them; without GStreamer Quick View shows no media
args+=(--exclude-library 'libgst*')
./linuxdeploy-x86_64.AppImage "${args[@]}" --plugin qt >/tmp/linuxdeploy.log 2>&1 || { tail -40 /tmp/linuxdeploy.log; exit 1; }
tail -3 /tmp/linuxdeploy.log

# ---- the Ubuntu packages whose files are inside, with their versions and copyright
# files (LGPL/GPL: the source of exactly these versions is named in SOURCES.txt)
doc="$A/usr/share/doc/panero/third-party"
mkdir -p "$doc"
dpkg-deb -c /in/panero.deb | awk '{ print $6 }' | sed 's|^\./||' > /tmp/own
( cd "$A" && find . -type f -o -type l ) | sed 's|^\./||' | awk '
    NR == FNR { own[$0] = 1; next }
    own[$0] { next }
    /^usr\/plugins\// { sub(/^usr\/plugins\//, "usr/lib/x86_64-linux-gnu/qt5/plugins/"); print "/" $0; next }
    /^usr\/lib\/[^\/]+$/ { b = $0; sub(/^usr\/lib\//, "", b); print "/usr/lib/x86_64-linux-gnu/" b; print "/lib/x86_64-linux-gnu/" b; print "/usr/lib/" b; next }
    /^usr\/bin\/(kioslave5|kiod5)$/ { b = $0; sub(/^usr\/bin\//, "", b); print "/usr/lib/x86_64-linux-gnu/libexec/kf5/" b; next }
    /^usr\// { print "/" $0 }
' /tmp/own - > /tmp/origins
awk 'NR == FNR { want[$0] = 1; next }
     want[$0] { f = FILENAME; sub(/.*\//, "", f); sub(/\.list$/, "", f); sub(/:.*/, "", f); print f }' \
    /tmp/origins /var/lib/dpkg/info/*.list | sort -u > /tmp/packages
{
    echo "Third-party software inside this AppImage, from Ubuntu 24.04 (noble)."
    echo "Each line: binary package, its version, the source package and its version."
    echo "Get the source with:  apt source <source>=<version>"
    echo "or from https://launchpad.net/ubuntu/+source/<source>/<version>"
    echo "The copyright and licence of each package: <package>.copyright in this folder."
    echo
    while read -r pkg; do
        dpkg-query -W -f='${Package} ${Version} ${source:Package} ${source:Version}\n' "$pkg"
        if [ -f "/usr/share/doc/$pkg/copyright" ]; then cp "/usr/share/doc/$pkg/copyright" "$doc/$pkg.copyright"; fi
    done < /tmp/packages
} > "$doc/SOURCES.txt"
echo "third-party packages: $(wc -l < /tmp/packages)"

# ---- AppRun: Panero finds its parts inside the AppImage, the desktop's data after them
rm -f "$A/AppRun"
cat > "$A/AppRun" <<'APPRUN'
#!/bin/sh
# Panero AppImage start. Qt and KDE plugins are found through usr/bin/qt.conf and
# libraries through RPATH, so applications Panero starts get no foreign plugin
# or library paths; only data folders are added (after which the desktop's).
HERE="$(dirname "$(readlink -f "$0")")"
export XDG_DATA_DIRS="$HERE/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
export PANERO_PLUGIN_DIR="$HERE/usr/lib/x86_64-linux-gnu/panero/plugins"
for hook in "$HERE"/apprun-hooks/*.sh; do [ -e "$hook" ] && . "$hook"; done
exec "$HERE/usr/bin/panero" "$@"
APPRUN
chmod 0755 "$A/AppRun"

# ---- pack
desktop-file-validate "$A/usr/share/applications/io.github.norbcraft.panero.desktop" || true
VERSION="$PANERO_VERSION" ./appimagetool-x86_64.AppImage --runtime-file /tools/runtime-x86_64 \
    -u "gh-releases-zsync|NorbCraft|panero|latest|Panero-*x86_64.AppImage.zsync" \
    "$A" "/out/$APPIMAGE_NAME" 2>&1 | tail -5
mv -f ./*.zsync /out/ 2>/dev/null || true
du -sh "$A" | sed 's/^/AppDir: /'
chown "$HOST_UID:$HOST_GID" "/out/$APPIMAGE_NAME" /out/*.zsync 2>/dev/null || true
EOF

set +e
docker run --rm -i \
    -e PANERO_VERSION="$version" -e APPIMAGE_NAME="$name" \
    -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" \
    -v "$deb_abs:/in/panero.deb:ro" \
    -v "$tools:/tools-ro:ro" \
    -v "$out_abs:/out" \
    "${cache_args[@]}" \
    "$image" bash -c "mkdir -p /tools && cp -a /tools-ro/. /tools/ && $container_script" 2>&1 | tee "$out_abs/appimage-build.log"
status=${PIPESTATUS[0]}
set -e
[ "$status" = 0 ] || { echo "==> AppImage build FAILED (exit $status), see $out_abs/appimage-build.log" >&2; exit "$status"; }
(cd "$out_abs" && sha256sum "$name" > "$name.sha256")
echo "==> $out_abs/$name"
