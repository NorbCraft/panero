#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# A big file is copied while no file watcher is free on the computer: the other panel shows
# its whole size at the end, not the size it had when it appeared (review 1-9).
#
#   dev/scripts/gui-sizes-test.sh
set -uo pipefail
source "$(dirname "$0")/lib/files-window-test.sh"
fw_setup sizes
head -c 1500M /dev/zero > "$L/film.mkv"; SIZE=$(stat -c %s "$L/film.mkv")
export LD_PRELOAD; LD_PRELOAD=$(tw_shim noinotify)
fw_start
unset LD_PRELOAD
sel film; keys F5; pop Copy; answer Return
tw_check "the file is copied" until_ok 600 bash -c "[ \"\$(stat -c %s '$R/film.mkv' 2>/dev/null)\" = $SIZE ]"
settle "ui: panel right totals files=1 bytes=$SIZE" 50
tw_check "the other panel shows its whole size" bash -c "grep -a 'ui: panel right totals' '$TW_LOG' | tail -1 | grep -q 'bytes=$SIZE'"
tw_shot after
fw_stop; rm -f "$L/film.mkv" "$R/film.mkv"
tw_finish
