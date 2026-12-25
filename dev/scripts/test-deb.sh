#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Test the Panero .deb in clean ubuntu:24.04 containers (no build
# dependencies, no source tree): installation with dependency resolution,
# --version, installed files and runtime libraries, the private KIO workers,
# coexistence with the distro krusader package, upgrade from an older
# Panero package, and remove/purge leaving no Panero files.
#
# Usage: dev/scripts/test-deb.sh [--deb <new.deb>] [--old-deb <old.deb>]
#                                [--log <file>] [--only <scenario>] [--image-fixtures <dir>]
#   --deb      package under test (default: the newest dist/panero_*_amd64.deb)
#   --old-deb  older Panero package for the upgrade test (skipped if absent)
#   --log      write the full log here (default: dist/test-deb.log)
#   --only     run one scenario: install | coexist | upgrade | remove
#   --image-fixtures  run the image-viewer decode checks with the supplied photo.* fixtures
#
# Each scenario runs in its own fresh container. The ubuntu Docker image is
# "minimized" (dpkg excludes docs, man pages and translations); the tests
# remove that exclusion first so the package is installed as on a desktop.
# Exit status is non-zero if any check fails.
set -euo pipefail

if ! docker info >/dev/null 2>&1 && [ -z "${PANERO_SG_REEXEC:-}" ] \
        && id -nG "$(id -un)" 2>/dev/null | grep -qw docker; then
    export PANERO_SG_REEXEC=1
    exec sg docker -c "$(printf '%q ' "$0" "$@")"
fi

repo_root=$(git -C "$(dirname "${BASH_SOURCE[0]}")" rev-parse --show-toplevel)
deb=
old_deb=
log=
only=
image_fixtures=
image=${PANERO_TEST_IMAGE:-ubuntu:24.04}

while [ $# -gt 0 ]; do
    case "$1" in
        --deb) deb=$2; shift 2 ;;
        --old-deb) old_deb=$2; shift 2 ;;
        --log) log=$2; shift 2 ;;
        --only) only=$2; shift 2 ;;
        --image-fixtures) image_fixtures=$2; shift 2 ;;
        -h|--help) sed -n '5,/^set -euo/p' "$0" | sed '/^set -euo/d; s/^# \{0,1\}//'; exit 0 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

if [ -z "$deb" ]; then
    deb=$(ls -t "$repo_root"/dist/panero_*_amd64.deb 2>/dev/null | head -n 1 || true)
fi
[ -n "$deb" ] && [ -f "$deb" ] || { echo "no .deb found (use --deb)" >&2; exit 2; }
deb=$(cd "$(dirname "$deb")" && pwd)/$(basename "$deb")
log=${log:-$repo_root/dist/test-deb.log}
mkdir -p "$(dirname "$log")"

# Stage the packages in a private directory that is mounted read-only.
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
cp "$deb" "$stage/"
new_name=$(basename "$deb")
old_name=
if [ -n "$old_deb" ]; then
    cp "$old_deb" "$stage/"
    old_name=$(basename "$old_deb")
fi
if [ -n "$image_fixtures" ]; then
    mkdir -p "$stage/image-fixtures"
    for extension in heic avif jxl tiff webp cr2; do
        cp "$image_fixtures/photo.$extension" "$stage/image-fixtures/"
    done
fi
chmod -R a+rX "$stage"

# The pinned rclone release (dev/rclone/rclone.sha256): version and the SHA-256
# of the binary inside the verified zip, compared with the installed copy.
rclone_cache="$repo_root/dist/rclone"
"$repo_root/dev/scripts/fetch-rclone.sh" "$rclone_cache" amd64 >/dev/null
RCLONE_PIN=$(awk '$1 == "version" {print $2}' "$repo_root/dev/rclone/rclone.sha256")
RCLONE_SHA=$(sha256sum "$rclone_cache/rclone" | cut -d' ' -f1)

docker pull -q "$image" >/dev/null
image_digest=$(docker image inspect --format '{{join .RepoDigests " "}}' "$image" 2>/dev/null || true)

# Helpers available to every scenario (run inside the container).
read -r -d '' common <<'EOF' || true
set -uo pipefail
export DEBIAN_FRONTEND=noninteractive
fails=0
pass() { echo "PASS: $*"; }
fail() { echo "FAIL: $*"; fails=$((fails + 1)); }
info() { echo "INFO: $*"; }
check() { local d=$1; shift; if "$@"; then pass "$d"; else fail "$d"; fi; }
# A check that is expected to fail because of a documented known issue: it
# reports KNOWN instead of FAIL (and PASS once the issue is fixed).
known() { local d=$1 why=$2; shift 2; if "$@"; then pass "$d"; else echo "KNOWN: $d -- $why"; fi; }
pkg_installed() { dpkg-query -W -f '${Status}' "$1" 2>/dev/null | grep -q 'ok installed'; }
finish() { echo "RESULT: $fails failure(s)"; exit $((fails > 0)); }
# Desktop-like dpkg configuration: install docs, man pages and translations.
rm -f /etc/dpkg/dpkg.cfg.d/excludes
apt-get update -qq
apt_install() { apt-get install -y -q "$@" > /tmp/apt.log 2>&1; local s=$?; tail -n 3 /tmp/apt.log; return $s; }
run_panero_version() {
    local home; home=$(mktemp -d)
    HOME=$home XDG_CONFIG_HOME=$home/.config XDG_DATA_HOME=$home/.local/share \
        XDG_RUNTIME_DIR=$home/run QT_QPA_PLATFORM=offscreen panero --version 2>&1
}
installed_version() { dpkg-query -W -f '${Version}' panero 2>/dev/null; }
# Files (not directories) of the panero package that are still on disk.
leftover_files() { while read -r f; do [ -e "$f" ] && [ ! -d "$f" ] && echo "$f"; done < "$1"; }
EOF

read -r -d '' scenario_install <<'EOF' || true
cd /debs
info "apt install ./$NEW_DEB (with Recommends, as a desktop user would)"
before=$(dpkg-query -W -f '${Package}\n' | sort)
if apt-get install -y -q "./$NEW_DEB" > /tmp/apt.log 2>&1; then
    pass "apt install ./$NEW_DEB resolves all dependencies from the Ubuntu archive"
else
    tail -n 30 /tmp/apt.log; fail "apt install ./$NEW_DEB"; finish
fi
after=$(dpkg-query -W -f '${Package}\n' | sort)
info "packages newly installed: $(comm -13 <(echo "$before") <(echo "$after") | wc -l)"
check "dpkg status is 'install ok installed'" \
    test "$(dpkg-query -W -f '${Status}' panero)" = "install ok installed"
info "installed version: $(installed_version)"
for p in kio kinit ktexteditor-katepart breeze-icon-theme kio-extras packagekit; do
    check "dependency/recommendation $p installed" pkg_installed "$p"
done
# kde-cli-tools is only suggested (D-011): it would pull in systemsettings and add a
# KDE System Settings launcher to Zorin/GNOME
for p in kdiff3 krusader kde-cli-tools systemsettings; do
    check "$p NOT pulled in (optional)" bash -c "! dpkg-query -W -f '\${Status}' $p 2>/dev/null | grep -q 'ok installed'"
done
info "desktop launchers added by Panero and its dependencies (excluding NoDisplay):"
for f in /usr/share/applications/*.desktop; do
    grep -q '^NoDisplay=true' "$f" || echo "    $(basename "$f"): $(grep -m1 '^Name=' "$f") $(grep -m1 -E '^(OnlyShowIn|NotShowIn)=' "$f")"
done
out=$(run_panero_version); echo "$out" | sed 's/^/    /'
check "panero --version prints the Panero version" grep -q '^panero 0\.' <<< "$out"
home=$(mktemp -d)
check "panero --help describes Panero as a fork of Krusader" \
    bash -c "HOME=$home QT_QPA_PLATFORM=offscreen panero --help 2>&1 | grep -q 'fork of Krusader'"
for f in /usr/bin/panero \
         /usr/lib/x86_64-linux-gnu/panero/plugins/kf5/kio/kio_krarc.so \
         /usr/lib/x86_64-linux-gnu/panero/plugins/kf5/kio/kio_iso.so \
         /etc/xdg/panero_kio_isorc \
         /usr/share/applications/io.github.norbcraft.panero.desktop \
         /usr/share/metainfo/io.github.norbcraft.panero.metainfo.xml \
         /usr/share/icons/hicolor/scalable/apps/io.github.norbcraft.panero.svg \
         /usr/share/icons/hicolor/16x16/apps/io.github.norbcraft.panero.png \
         /usr/share/icons/hicolor/22x22/apps/io.github.norbcraft.panero.png \
         /usr/share/icons/hicolor/24x24/apps/io.github.norbcraft.panero.png \
         /usr/share/icons/hicolor/32x32/apps/io.github.norbcraft.panero.png \
         /usr/share/icons/hicolor/48x48/apps/io.github.norbcraft.panero.png \
         /usr/share/icons/hicolor/64x64/apps/io.github.norbcraft.panero.png \
         /usr/share/icons/hicolor/128x128/apps/io.github.norbcraft.panero.png \
         /usr/share/icons/hicolor/256x256/apps/io.github.norbcraft.panero.png \
         /usr/share/kxmlgui5/panero/paneroui.rc \
         /usr/share/panero/layout.xml \
         /usr/share/locale/de/LC_MESSAGES/panero.mo \
         /usr/share/doc/HTML/en/panero/index.docbook \
         /usr/share/man/man1/panero.1.gz \
         /usr/share/doc/panero/copyright \
         /usr/share/doc/panero/changelog.Debian.gz \
         /usr/share/doc/panero/LICENSES/GPL-2.0-or-later.txt.gz \
         /usr/share/doc/panero/LICENSES/GFDL-1.1-or-later.txt.gz \
         /usr/share/doc/panero/LICENSES/LGPL-3.0-or-later.txt.gz \
         /usr/share/doc/panero/LICENSES/FSFAP.txt; do
    check "installed: $f" test -e "$f"
done
for d in LICENSING.md USER-GUIDE.md README.md; do
    check "installed: /usr/share/doc/panero/$d[.gz]" bash -c "ls /usr/share/doc/panero/$d* >/dev/null 2>&1"
done
check "handbook docbook files are not compressed (help:/panero)" \
    bash -c "! ls /usr/share/doc/HTML/*/panero/*.docbook.gz >/dev/null 2>&1"
check "copyright file is DEP-5 and names GPL-2+" \
    bash -c "head -n 1 /usr/share/doc/panero/copyright | grep -q copyright-format/1.0 && grep -q '^License: GPL-2+' /usr/share/doc/panero/copyright"
check "copyright file carries the fork statement" \
    grep -q 'independent fork of Krusader' /usr/share/doc/panero/copyright
check "/etc/xdg/panero_kio_isorc is a conffile" \
    bash -c "dpkg-query -W -f '\${Conffiles}' panero | grep -q /etc/xdg/panero_kio_isorc"
for f in /usr/bin/panero /usr/lib/x86_64-linux-gnu/panero/plugins/kf5/kio/*.so; do
    check "all shared libraries resolve for $(basename "$f")" bash -c "! ldd '$f' | grep -q 'not found'"
done
check "no file outside the expected Panero paths" bash -c "! dpkg -L panero | grep -v -E \
'^/(\.|usr|usr/bin|usr/lib|usr/lib/x86_64-linux-gnu|usr/lib/x86_64-linux-gnu/libexec|usr/share|etc|etc/xdg)$|^/usr/share/lintian(/overrides(/panero)?)?$|^/usr/bin/panero$|/panero(/|$)|^/usr/share/(applications|metainfo|icons/hicolor/[^/]+/apps)/io\.github\.norbcraft\.panero\.|^/usr/share/locale/[^/]+/LC_MESSAGES/panero\.mo$|^/usr/share/man/man1/panero\.1\.gz$|^/etc/xdg/panero_kio_isorc$|^/usr/share/knotifications5(/panero\.notifyrc)?$|^/usr/share/dbus-1(/services(/(org\.freedesktop\.impl\.portal\.desktop\.panero|io\.github\.norbcraft\.panero\.Cloud)\.service)?)?$|^/usr/share/xdg-desktop-portal(/portals(/panero\.portal)?)?$|^/usr/share/(applications|metainfo|icons|icons/hicolor|icons/hicolor/[^/]+|icons/hicolor/[^/]+/apps|locale|locale/[^/]+|locale/[^/]+/LC_MESSAGES|man|man/man1|doc|doc/HTML|doc/HTML/[^/]+|kxmlgui5)$'"

apt_install desktop-file-utils appstream >/dev/null
# Panero's own rclone and keyring helper (dev/CLOUD-SECURITY-AUDIT.md R1/R2)
libexec=/usr/lib/x86_64-linux-gnu/libexec/panero
check "bundled rclone installed" test -x "$libexec/rclone"
check "bundled rclone is the pinned version ($RCLONE_PIN)" bash -c "$libexec/rclone version | head -n 1 | grep -qx 'rclone v$RCLONE_PIN'"
check "bundled rclone is byte-identical to the pinned release" bash -c "echo '$RCLONE_SHA  $libexec/rclone' | sha256sum -c --quiet -"
check "panero-cloud-key installed" test -x "$libexec/panero-cloud-key"
# other programs' Open and Save dialogs (FM-8): inert until the switch names Panero in portals.conf
check "panero-portal installed" test -x "$libexec/panero-portal"
check "panero.portal installed, with an empty UseIn" bash -c "grep -qx 'DBusName=org.freedesktop.impl.portal.desktop.panero' /usr/share/xdg-desktop-portal/portals/panero.portal && grep -qx 'UseIn=' /usr/share/xdg-desktop-portal/portals/panero.portal"
check "the portal backend's D-Bus activation points at panero-portal" \
  grep -qx "Exec=$libexec/panero-portal" /usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.panero.service
check "the dialogs' cloud service starts Panero minimised (D-069)" \
  grep -qx "Exec=/usr/bin/panero --background" /usr/share/dbus-1/services/io.github.norbcraft.panero.Cloud.service
check "panero-cloud-key fails cleanly without a keyring" bash -c "! $libexec/panero-cloud-key > /tmp/key.out 2>/tmp/key.err && test ! -s /tmp/key.out"
check "rclone license and dependency list installed" test -s /usr/share/doc/panero/rclone/COPYING -a -s /usr/share/doc/panero/rclone/dependencies.txt
# the Win11 icon theme (D-020), light and dark, with its license
check "Win11 icon theme installed" test -f /usr/share/panero/icons/Win11/index.theme -a -f /usr/share/panero/icons/Win11-dark/index.theme
check "Win11 icon theme has folder icons" bash -c "ls /usr/share/panero/icons/Win11/places/*/folder.svg >/dev/null"
check "Win11 icon theme license installed" bash -c "test -s /usr/share/doc/panero/win11-icon-theme/COPYING.gz -o -s /usr/share/doc/panero/win11-icon-theme/COPYING"
check "no broken links in the icon themes" bash -c "[ -z \"\$(find /usr/share/panero/icons -xtype l)\" ]"
# Papirus (D-024): Panero's default file icons, light and dark, reduced to the
# icons of files, folders and drives, with its license
papirus=/usr/share/panero/icons
check "Papirus icon theme installed (light and dark)" test -f $papirus/Papirus/index.theme -a -f $papirus/Papirus-Dark/index.theme
check "Papirus has folder, file and drive icons at 16-64 px and @2x" bash -c "for t in Papirus Papirus-Dark; do \
    for f in 16x16/places/folder.svg 22x22/places/user-home.svg 24x24/mimetypes/text-plain.svg 32x32/mimetypes/application-pdf.svg \
             48x48/devices/drive-harddisk.svg 64x64/places/folder-documents.svg 16x16@2x/places/folder.svg 32x32@2x/devices/drive-removable-media.svg; do \
        test -e $papirus/\$t/\$f || { echo \"    missing \$t/\$f\"; exit 1; }; done; done"
check "Papirus is reduced to places, mimetypes and devices" bash -c "[ -z \"\$(find -L $papirus/Papirus $papirus/Papirus-Dark -mindepth 2 -maxdepth 2 -type d ! -name places ! -name mimetypes ! -name devices)\" ]"
check "Papirus index.theme lists only the kept folders" bash -c "! grep -E '^(Scaled)?Directories=.*(actions|apps|status|panel|symbolic)' $papirus/Papirus/index.theme $papirus/Papirus-Dark/index.theme"
check "Papirus without the other folder colours" bash -c "! ls $papirus/Papirus/22x22/places/folder-red.svg >/dev/null 2>&1"
check "Papirus uses blue folder artwork in light and dark" bash -c "for t in Papirus Papirus-Dark; do
    for d in 16x16 22x22 24x24 32x32 48x48 64x64 16x16@2x; do
        p=$papirus/\$t/\$d/places/folder.svg
        test -e \"\$p\" && test \"\$(readlink \"\$p\")\" = folder-blue.svg || exit 1
    done
    for f in folder-videos folder-templates folder-download user-home; do
        grep -q 'fill:#5294e2' \"$papirus/\$t/16x16/places/\$f.svg\" || exit 1
    done; done"
check "Papirus license and origin installed" bash -c "ls /usr/share/doc/panero/papirus-icon-theme/COPYING* /usr/share/doc/panero/papirus-icon-theme/SOURCE* /usr/share/doc/panero/papirus-icon-theme/AUTHORS* >/dev/null"
info "Papirus installed: $(du -sh --apparent-size $papirus/Papirus $papirus/Papirus-Dark | awk '{print $2 ": " $1}' | xargs)"
# Inter (D-024): Panero's application font, for Panero only, with its license (OFL)
for face in Regular Italic SemiBold Bold; do
    check "Inter $face installed" test -s /usr/share/panero/fonts/Inter-$face.ttf
done
check "Inter license (SIL Open Font License) installed" bash -c "zcat -f /usr/share/doc/panero/inter-font/LICENSE.txt* | grep -q 'SIL OPEN FONT LICENSE'"
check "the font is not installed system-wide" bash -c "! dpkg -L panero | grep -q '^/usr/share/fonts'"
info "Installed-Size: $(dpkg-query -W -f '${Installed-Size}' panero) KiB"
check "the distribution's rclone is not pulled in" bash -c "! dpkg-query -W -f '\${Status}' rclone 2>/dev/null | grep -q 'ok installed'"
check "desktop-file-validate" desktop-file-validate /usr/share/applications/io.github.norbcraft.panero.desktop
appstreamcli validate --no-net /usr/share/metainfo/io.github.norbcraft.panero.metainfo.xml > /tmp/as.log 2>&1
as_status=$?; sed 's/^/    /' /tmp/as.log
check "appstreamcli validate (no errors)" test "$as_status" -eq 0

# KIO workers: load Panero's private workers through the system KIO with a
# real archive. kioclient5 comes from kde-cli-tools, which Panero only suggests
# (D-011): it is installed here as a test tool, after the dependency checks above.
apt_install zip xorriso dbus kde-cli-tools >/dev/null
mkdir -p /tmp/kio/content && echo "hello panero" > /tmp/kio/content/hello.txt
(cd /tmp/kio/content && zip -q ../test.zip hello.txt)
xorriso -as mkisofs -quiet -R -o /tmp/kio/test.iso /tmp/kio/content 2>/dev/null
kio_cat() {
    local home; home=$(mktemp -d)
    HOME=$home XDG_RUNTIME_DIR=$home QT_QPA_PLATFORM=offscreen \
        QT_PLUGIN_PATH=/usr/lib/x86_64-linux-gnu/panero/plugins \
        timeout 60 dbus-run-session -- kioclient5 --noninteractive cat "$1" 2>/tmp/kio.err
}
out=$(kio_cat "krarc:/tmp/kio/test.zip/hello.txt"); echo "    krarc: ${out:-<empty>} $(head -c 300 /tmp/kio.err)"
check "kio_krarc.so reads a file from a zip archive" test "$out" = "hello panero"
# kio_iso shows each ISO with a session folder at its root (ISO9660, Joliet level 3)
out=$(kio_cat "iso:/tmp/kio/test.iso/ISO9660/hello.txt"); echo "    iso: ${out:-<empty>} $(head -c 300 /tmp/kio.err)"
# (needs the kio_iso backports of upstream 4c85272cd and c6945e68e: vnd.efi.iso mime
# type and a QCoreApplication in kdemain(); Krusader 2.8.1's worker crashed on noble)
check "kio_iso.so reads a file from an ISO image" test "$out" = "hello panero"

# Smoke start of the GUI (offscreen, temporary HOME): must still be running
# after 15 s (exit 124 from timeout) or exit cleanly.
home=$(mktemp -d)
HOME=$home XDG_RUNTIME_DIR=$home QT_QPA_PLATFORM=offscreen \
    timeout 15 dbus-run-session -- panero > /tmp/gui.log 2>&1
gui_status=$?
info "GUI smoke start exit status $gui_status (124 = still running after 15 s)"
grep -i -E 'katepart|ktexteditor|not found|cannot|error' /tmp/gui.log | head -n 10 | sed 's/^/    /'
check "GUI starts offscreen without crashing" bash -c "[ $gui_status -eq 124 ] || [ $gui_status -eq 0 ]"
check "no missing-editor (katepart) warning" bash -c "! grep -qi 'katepart' /tmp/gui.log"

viewer_desktop=/usr/share/applications/io.github.norbcraft.panero.imageviewer.desktop
if [ -f "$viewer_desktop" ]; then
    check "viewer desktop entry validates" desktop-file-validate "$viewer_desktop"
    check "Open With launches the image viewer" grep -Fxq 'Exec=panero --image-viewer %F' "$viewer_desktop"
    check "the menu names it Panero Photos, with keywords" bash -c "grep -Fxq 'Name=Panero Photos' '$viewer_desktop' && grep -q '^Keywords=' '$viewer_desktop'"
    check "KDE image format plugins installed" pkg_installed kimageformat-plugins
    check "Qt image format plugins installed" pkg_installed qt5-image-formats-plugins
    if [ -d /debs/image-fixtures ]; then
        decode_photo() {
            local extension=$1 home rc
            home=$(mktemp -d)
            mkdir "$home/images"
            ln -s "/debs/image-fixtures/photo.$extension" "$home/images/photo.$extension"
            env HOME="$home" XDG_RUNTIME_DIR="$home" QT_QPA_PLATFORM=offscreen PANERO_UI_TRACE=1 \
                timeout 10 dbus-run-session -- panero --image-viewer "$home/images/photo.$extension" >"$home/viewer.log" 2>&1
            rc=$?
            if [ "$rc" -eq 124 ] && grep -q "ui: image viewer decoded $extension [1-9][0-9]*x[1-9][0-9]*" "$home/viewer.log"; then
                return 0
            fi
            tail -8 "$home/viewer.log" >&2
            return 1
        }
        for extension in heic avif jxl tiff webp cr2; do
            check "installed image viewer decodes $extension" decode_photo "$extension"
        done
    else
        echo "SKIP: image codec fixtures were not supplied"
    fi
fi

# Panero's look (D-024): Inter and Papirus by default; kept when a Qt platform
# theme (qt5ct, as on Linux Mint) applies its own font, icons, palette and style
# sheet once the application runs.
look_run() { # log file, extra environment...
    local log=$1 home; shift; home=$(mktemp -d)
    printf 'First Time=false\nConfig Version=1\n[Panero]\nFirst Start Assistant Shown=true\n[Panero Appearance]\nTheme=1\n' > "$home/panerorc"
    mkdir -p "$home/.config" && mv "$home/panerorc" "$home/.config/panerorc"
    [ -d /tmp/qt5ct ] && cp -r /tmp/qt5ct "$home/.config/qt5ct"
    env HOME=$home XDG_RUNTIME_DIR=$home QT_QPA_PLATFORM=offscreen PANERO_NO_FIRST_START_ASSISTANT=1 "$@" \
        timeout 15 dbus-run-session -- panero --debug > "$log" 2>&1
    grep 'Panero appearance' "$log" | sed 's/^.*# /    /' | head -n 8
}
look_run /tmp/look.log
# Panero Line (D-045 B18) puts its layer in front: "panero-line-light-panero-files-Papirus-…"
check "Panero uses Inter by default" grep -Eq 'Panero appearance: dark = false icon theme = "(panero-line-(light|dark)-)?panero-files-Papirus-.*font = "Inter"' /tmp/look.log
check "Panero uses Papirus for file icons by default" grep -Eq 'icon theme = "(panero-line-(light|dark)-)?panero-files-Papirus-' /tmp/look.log
if apt_install qt5ct >/dev/null; then
    mkdir -p /tmp/qt5ct
    cat > /tmp/qt5ct/qt5ct.conf <<'QT5CT'
[Appearance]
color_scheme_path=/usr/share/qt5ct/colors/darker.conf
custom_palette=true
icon_theme=hicolor
style=Windows
standard_dialogs=default

[Fonts]
fixed="DejaVu Sans Mono,13,-1,5,50,0,0,0,0,0"
general="DejaVu Serif,14,-1,5,50,0,0,0,0,0"

[Interface]
stylesheets=/usr/share/qt5ct/qss/fusion-fixes.qss
QT5CT
    look_run /tmp/look-qt5ct.log QT_QPA_PLATFORMTHEME=qt5ct
    check "qt5ct changed the look and Panero applied it again" grep -q 'Panero appearance: applied again after a platform theme change' /tmp/look-qt5ct.log
    last=$(grep 'Panero appearance: now ' /tmp/look-qt5ct.log | tail -n 1)
    check "with qt5ct: Inter, Papirus, Panero's light colours and Fusion stay" \
        grep -Eq 'icon theme = "(panero-line-(light|dark)-)?panero-files-Papirus-.*font = "Inter" window colour = "#f5f6f8" fusion = true' <<< "$last"
    check "with qt5ct: no endless re-applying" bash -c "! grep -q 'keeps changing the look' /tmp/look-qt5ct.log"
    rm -rf /tmp/qt5ct
else
    fail "qt5ct could not be installed for the platform theme check"
fi
finish
EOF

read -r -d '' scenario_coexist <<'EOF' || true
cd /debs
info "install the Ubuntu krusader package first, then Panero"
check "apt install krusader (Ubuntu archive)" apt_install krusader
info "krusader version: $(dpkg-query -W -f '${Version}' krusader)"
check "apt install ./$NEW_DEB next to krusader (no file conflicts)" apt_install "./$NEW_DEB"
dpkg -L krusader | sort > /tmp/k.list; dpkg -L panero | sort > /tmp/p.list
shared=$(comm -12 /tmp/k.list /tmp/p.list | while read -r f; do [ -d "$f" ] || echo "$f"; done)
check "no file is shared between krusader and panero" test -z "$shared"
[ -n "$shared" ] && echo "$shared" | sed 's/^/    shared: /'
check "dpkg --verify krusader (krusader files untouched)" dpkg --verify krusader
check "dpkg --verify panero" dpkg --verify panero
home=$(mktemp -d)
out=$(HOME=$home QT_QPA_PLATFORM=offscreen krusader --version 2>&1); echo "    $out"
check "krusader --version still works" grep -q '^krusader ' <<< "$out"
out=$(run_panero_version); echo "$out" | sed 's/^/    /'
check "panero --version works next to krusader" grep -q '^panero 0\.' <<< "$out"
check "apt remove panero" bash -c "apt-get remove -y -q panero > /tmp/apt.log 2>&1"
check "krusader still intact after removing panero" dpkg --verify krusader
info "reverse order: purge krusader, reinstall panero first, then krusader"
check "apt purge krusader" bash -c "apt-get purge -y -q krusader > /tmp/apt.log 2>&1"
check "apt install ./$NEW_DEB" apt_install "./$NEW_DEB"
check "apt install krusader after panero" apt_install krusader
check "dpkg --verify panero after krusader install" dpkg --verify panero
finish
EOF

read -r -d '' scenario_upgrade <<'EOF' || true
cd /debs
if [ -z "$OLD_DEB" ]; then echo "SKIP: no --old-deb given"; finish; fi
check "apt install ./$OLD_DEB (old version)" apt_install "./$OLD_DEB"
old_v=$(installed_version); info "installed: $old_v"
home=$(mktemp -d)
mkdir -p "$home/.config" && echo -e "[Look&Feel]\nFilelist Icon Size=22" > "$home/.config/panerorc"
new_v=$(dpkg-deb -f "./$NEW_DEB" Version); down=()
if dpkg --compare-versions "$new_v" lt "$old_v"; then # only a test build that was never public (D-073)
    info "a downgrade: apt has to be told"; down=(--allow-downgrades)
fi
check "apt install ./$NEW_DEB replaces the package" apt_install "${down[@]}" "./$NEW_DEB"
check "version changed $old_v -> $new_v" test "$(installed_version)" = "$new_v" -a "$new_v" != "$old_v"
check "dpkg --verify panero after upgrade" dpkg --verify panero
check "no Panero file lost in the upgrade" bash -c "dpkg -L panero | while read -r f; do [ -e \"\$f\" ] || { echo missing \$f; exit 1; }; done"
out=$(run_panero_version); echo "$out" | sed 's/^/    /'
check "panero --version after upgrade" grep -q '^panero 0\.' <<< "$out"
check "user configuration untouched by the upgrade" grep -q 'Filelist Icon Size=22' "$home/.config/panerorc"
finish
EOF

read -r -d '' scenario_remove <<'EOF' || true
cd /debs
check "apt install ./$NEW_DEB" apt_install "./$NEW_DEB"
dpkg -L panero | sort > /tmp/p.list
check "apt remove panero" bash -c "apt-get remove -y -q panero > /tmp/apt.log 2>&1"
check "status after remove is config-files" \
    test "$(dpkg-query -W -f '${Status}' panero)" = "deinstall ok config-files"
left=$(leftover_files /tmp/p.list)
echo "${left:-    (none)}" | sed 's/^\//    left after remove: \//'
check "after remove only the conffile /etc/xdg/panero_kio_isorc remains" \
    test "$left" = "/etc/xdg/panero_kio_isorc"
check "apt purge panero" bash -c "apt-get purge -y -q panero > /tmp/apt.log 2>&1"
check "package unknown to dpkg after purge" bash -c "! dpkg-query -W panero >/dev/null 2>&1"
left=$(leftover_files /tmp/p.list)
check "no file of the package remains after purge" test -z "$left"
found=$(find / -xdev \( -path /proc -o -path /debs -o -path /tmp \) -prune -o -iname '*panero*' -print 2>/dev/null)
echo "${found:-    (none)}" | sed 's/^\//    found: \//'
check "no path named *panero* left on the system after purge" test -z "$found"
finish
EOF

run_scenario() {
    local name=$1 script=$2
    echo "=== scenario: $name ($image) ==="
    docker run --rm -i \
        -e NEW_DEB="$new_name" -e OLD_DEB="$old_name" \
        -e RCLONE_PIN="$RCLONE_PIN" -e RCLONE_SHA="$RCLONE_SHA" \
        -v "$stage:/debs:ro" \
        "$image" bash -c "$common"$'\n'"$script"
}

{
    echo "Panero package test: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "package: $new_name (sha256 $(sha256sum "$deb" | cut -d' ' -f1))"
    [ -n "$old_name" ] && echo "old package: $old_name"
    echo "image: ${image_digest:-$image}"
} | tee "$log"

overall=0
for s in install coexist upgrade remove; do
    if [ -n "$only" ] && [ "$only" != "$s" ]; then continue; fi
    var=scenario_$s
    set +e
    run_scenario "$s" "${!var}" 2>&1 | tee -a "$log"
    st=${PIPESTATUS[0]}
    set -e
    [ "$st" = 0 ] || overall=1
done

echo "=== summary ===" | tee -a "$log"
echo "PASS: $(grep -c '^PASS' "$log")  FAIL: $(grep -c '^FAIL' "$log")  KNOWN: $(grep -c '^KNOWN' "$log")  SKIP: $(grep -c '^SKIP' "$log")" | tee -a "$log"
grep -E '^(FAIL|KNOWN)' "$log" || true
exit "$overall"
