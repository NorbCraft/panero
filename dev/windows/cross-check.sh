#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Compiles Panero for Windows on Linux, in a container: does the code still build there?
# For a Linux computer without the Windows VM (dev/windows/vm.sh). It uses Debian's MinGW
# (UCRT) and MSYS2's libraries. The result is only a list of errors and warnings: the real
# build, the tests and the package are made on Windows (.github/workflows/windows.yml).
#
#   dev/windows/cross-check.sh [cmake options…]       build/windows-check/build.log
#   e.g. -DPANERO_QUICKVIEW_PDF=ON -DPANERO_PLAYER=ON -DPANERO_TEXT=ON
#
# Needs Docker and about 3 GB below build/windows-check.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; W="$ROOT/build/windows-check"; mkdir -p "$W"
[ -d "$W/sysroot/ucrt64" ] || python3 "$ROOT/dev/windows/cross-packages.py" "$W"
docker image inspect panero-windows-check >/dev/null 2>&1 || docker build -q -t panero-windows-check - <<'D'
FROM debian:trixie
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
  g++-mingw-w64-ucrt64 cmake ninja-build pkgconf git gettext extra-cmake-modules python3 \
  qtbase5-dev qtbase5-dev-tools qttools5-dev-tools libkf5config-dev-bin libkf5coreaddons-dev-bin libkf5i18n-dev libkf5xmlgui-dev >/dev/null
D
cat > "$W/toolchain.cmake" <<'C'
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)
set(CMAKE_C_COMPILER x86_64-w64-mingw32ucrt-gcc)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32ucrt-g++)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32ucrt-windres)
set(CMAKE_FIND_ROOT_PATH /w/sysroot/ucrt64)
set(CMAKE_PREFIX_PATH /w/sysroot/ucrt64)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
set(ENV{PKG_CONFIG_LIBDIR} /w/sysroot/ucrt64/lib/pkgconfig:/w/sysroot/ucrt64/share/pkgconfig)
set(ENV{PKG_CONFIG_SYSROOT_DIR} /w/sysroot)
C
[ -f "$W/sysroot/ucrt64/share/qt5/plugins/imageformats/kimg_heif.dll" ] || PANERO_KF5_CACHE="$W/packages" "$ROOT/dev/windows/kimageformats.sh" fetch
cat > "$W/inside.sh" <<'I'
set -uo pipefail
export HOME=/w/home; mkdir -p "$HOME" /w/build /w/sysroot/include # (pkg-config names that one)
# the libraries' own tools are Windows programs: this system's in their place
find /w/sysroot/ucrt64 -name '*.exe' | while read -r exe; do
  n=$(basename "$exe" .exe); t=
  for d in /usr/lib/qt5/bin /usr/lib/x86_64-linux-gnu/libexec/kf5 /usr/lib/kf5/bin /usr/bin; do
    for name in "$n" "${n%-qt5}" "${n%5}"; do [ -z "$t" ] && [ -x "$d/$name" ] && t="$d/$name"; done
  done
  [ -n "$t" ] && { head -c2 "$exe" | grep -q '#!' || printf '#!/bin/sh\nexec %s "$@"\n' "$t" > "$exe"; chmod +x "$exe"; }
done
# Only wine-check.sh needs these: Debian's compiler is older than the one of MSYS2's libraries.
# The first function is in MSYS2's C library; the others keep std::call_once (QThread::create)
# within one program, since the two compilers store thread variables in different ways.
cat > /w/runtime.new <<'R'
extern "C" int __cxa_thread_atexit(void (*)(void *), void *, void *) { return 0; }
namespace std { __thread void *__once_callable; __thread void (*__once_call)(); }
extern "C" void __once_proxy() { std::__once_call(); }
R
cmp -s /w/runtime.new /w/atexit.cpp || { mv /w/runtime.new /w/atexit.cpp; rm -f /w/atexit.o; find /w/build -name '*.exe' -path '*bin*' -delete; find /w/build -name '*.dll' -path '*build*' -delete; }
[ -e /w/atexit.o ] || x86_64-w64-mingw32ucrt-g++ -c /w/atexit.cpp -o /w/atexit.o
libs="/w/atexit.o -lkernel32 -luser32 -lgdi32 -lwinspool -lshell32 -lole32 -loleaut32 -luuid -lcomdlg32 -ladvapi32"
[ -f /w/sysroot/ucrt64/share/qt5/plugins/imageformats/kimg_heif.dll ] || PANERO_KF5_CACHE=/w/packages /src/dev/windows/kimageformats.sh \
  build /w/sysroot/ucrt64 -DCMAKE_TOOLCHAIN_FILE=/w/toolchain.cmake "-DCMAKE_CXX_STANDARD_LIBRARIES=$libs" || exit 1
cd /w/build
cmake -S /src -B . -G Ninja -DCMAKE_TOOLCHAIN_FILE=/w/toolchain.cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
  -DTURBOJPEG_STATIC_LIBRARY=/w/sysroot/ucrt64/lib/libturbojpeg.dll.a \
  "-DCMAKE_CXX_STANDARD_LIBRARIES=$libs" "$@" > /w/configure.log 2>&1 \
  || { tail -30 /w/configure.log; echo "cmake stopped: build/windows-check/configure.log"; exit 1; }
ninja -k 0 -j "${JOBS:-8}" > /w/build.log 2>&1; echo "ninja ended with $?"
I
docker run --rm --network none -u "$(id -u):$(id -g)" -e JOBS="${JOBS:-8}" -v "$ROOT:/src:ro" -v "$W:/w" panero-windows-check bash /w/inside.sh "$@"
echo "files with errors: $(grep -aoE '^/src/[^:]*:[0-9]+:[0-9]+: (fatal )?error' "$W/build.log" 2>/dev/null | cut -d: -f1 | sort -u | wc -l) (build/windows-check/build.log)"
