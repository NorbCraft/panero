#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Panero built with the address and undefined-behaviour sanitizers, in the strict way
# (no NDEBUG, no function that is only declared): the unit tests and a few window tests.
# They stop at memory used after it was freed, wrong casts and the like, which the normal
# build survives by luck. CI runs it every week and after a merge (review 9-4).
#
#   dev/scripts/sanitizer-suite.sh [--jobs N] [--build DIR] [window test...]
#
#   --build  the build folder (default build-asan), configured here when it is new;
#            CMAKE_ARGS="-DPANERO_RCLONE_BINARY=..." adds options
#   tests    default: panel fileops quickview tools pdf dialog
#
# Ends with 0 when every test passed and no sanitizer wrote a report; the reports are
# in DIR/reports. A test that fails without a report, because the sanitizer build is
# about three times slower, is named but does not count: window-suite.sh tests that.
set -u
cd "$(dirname "$0")/../.." || exit 2
JOBS=$(($(nproc) / 2 + 1)); BUILD=build-asan; TESTS=()
while [ $# -gt 0 ]; do
  case "$1" in
    --jobs) JOBS=$2; shift 2 ;;
    --build) BUILD=$2; shift 2 ;;
    -*) echo "unknown option $1" >&2; exit 2 ;;
    *) TESTS+=("$1"); shift ;;
  esac
done
[ ${#TESTS[@]} -gt 0 ] || TESTS=(panel fileops quickview tools pdf dialog)
if [ ! -f "$BUILD/CMakeCache.txt" ]; then
  # shellcheck disable=SC2086
  cmake -S . -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=None -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=ON \
    -DPANERO_INSTALL_TEST_TOOL=ON -DPANERO_BUILD_HANDBOOK=OFF \
    -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -O1 -g1" ${CMAKE_ARGS:-} > "$BUILD.configure.log" \
    || { tail -20 "$BUILD.configure.log"; exit 1; }
fi
BUILD=$(cd "$BUILD" && pwd)
nice cmake --build "$BUILD" -j"$JOBS" > "$BUILD/build.log" 2>&1 || { grep -E "error:|undefined reference" "$BUILD/build.log" | cut -c1-300 | head -20; exit 1; }
DESTDIR="$BUILD/stage" cmake --install "$BUILD" > "$BUILD/install.log" 2>&1 || { tail -5 "$BUILD/install.log"; exit 1; }

R="$BUILD/reports"; rm -rf "$R"; mkdir -p "$R"
# not leaks (Qt's and KDE's own objects that live to the end), not one definition found
# in two libraries (the tools are plugins built from the same helpers)
common="detect_leaks=0:detect_odr_violation=0:verify_asan_link_order=0"
( cd "$BUILD" && QT_QPA_PLATFORM=offscreen ASAN_OPTIONS="$common:log_path=$R/unit" \
    UBSAN_OPTIONS="print_stacktrace=1:log_path=$R/unit" ctest -j"$JOBS" --output-on-failure > "$R/ctest.txt" 2>&1 )
unit=$?
grep -E "tests passed|tests failed|\*\*\*" "$R/ctest.txt"

run_one() { # test
  PANERO_TEST_TAG=asan PANERO_TEST_STAGE="$BUILD/stage" ASAN_OPTIONS="$common:log_path=$R/window-$1" \
    UBSAN_OPTIONS="print_stacktrace=1:log_path=$R/window-$1" timeout 900 "dev/scripts/gui-$1-test.sh" > "$R/$1.txt" 2>&1
  echo "$1: exit $?, $(grep -c '^ *PASS' "$R/$1.txt") passed, $(grep -c '^ *FAIL' "$R/$1.txt") failed"
}
export -f run_one; export BUILD R common
printf '%s\n' "${TESTS[@]}" | xargs -P $((JOBS / 2 > 1 ? JOBS / 2 : 1)) -I{} bash -c 'run_one {}'

# the same fault from many starts is one line
reports=$(find "$R" -type f \( -name 'unit.*' -o -name 'window-*' \) -size +0)
found=0
if [ -n "$reports" ]; then
  # shellcheck disable=SC2086
  grep -hE "runtime error:|ERROR: AddressSanitizer" $reports | sed 's/==[0-9]*==//; s/0x[0-9a-f]*/0x…/g' | sort | uniq -c | sort -nr > "$R/summary.txt"
  found=$(wc -l < "$R/summary.txt")
fi
if [ "$found" -gt 0 ]; then echo "FAILED: $found different faults ($R):"; head -30 "$R/summary.txt" | cut -c1-300; exit 1; fi
[ "$unit" = 0 ] || { echo "FAILED: unit tests ($R/ctest.txt)"; exit 1; }
echo "no sanitizer report"
