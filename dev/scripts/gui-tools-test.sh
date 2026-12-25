#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: tools as plugins (Phase 25A, D-055, dev/ARCHITECTURE.md section 7).
# - Panero starts without loading any tool plugin;
# - `panero --tool test FILE` hands over to the running Panero through D-Bus /Tools,
#   which loads the plugin then, and the window carries the tool's identity;
# - a tool Panero does not know answers with a message and exit code 2 (a known tool
#   that is not installed: panerotoolstest, every tool is in the stage now);
# - `panero --tool photos FILE` is the image viewer (alias of --image-viewer);
# - on its own, `panero --tool test FILE` shows only the tool and ends with its window.
# Needs the development test tool in the stage:
#   cmake -DPANERO_INSTALL_TEST_TOOL=ON build && DESTDIR=$PWD/build/stage cmake --install build
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup tools

if ! ls "$PANERO_PLUGIN_DIR"/tools/panero_test.* >/dev/null 2>&1; then
  echo "SKIP  the test tool is not staged (configure with -DPANERO_INSTALL_TEST_TOOL=ON)"; tw_finish; exit 0
fi
D="$TW_HOME/Docs"; mkdir -p "$D"; echo "%PDF-1.4" > "$D/report.pdf"
convert -size 320x200 gradient:skyblue-navy "$D/photo.png" 2>/dev/null

# ---- 1. the file manager: no plugin loaded at start
tw_start --left="$D" --right="$TW_HOME"
main=$(tw_main_window 15)
tw_check "Panero started" test -n "$main"
sleep 1
has() { [[ "$1" == *"$2"* ]]; }
avail=$(tw_tools available); echo "available: $avail"
tw_check "/Tools lists photos and the test tool" bash -c "[[ \"\$1\" == *\"'photos'\"* && \"\$1\" == *\"'test'\"* ]]" _ "$avail"
if ls "$PANERO_PLUGIN_DIR"/tools/panero_pdf.* >/dev/null 2>&1; then
  tw_check "/Tools lists Panero PDF (Phase 26)" has "$avail" "'pdf'"
fi
if ls "$PANERO_PLUGIN_DIR"/tools/panero_text.* >/dev/null 2>&1; then
  tw_check "/Tools lists Panero Text (Phase 31)" has "$avail" "'text'"
fi
tw_check "no plugin is loaded at start" test "$(tw_tools loaded)" = "(@as [],)"
tw_shot 01-main "$main"

# ---- 2. --tool hands over to the running Panero, which loads the plugin now
tw_run --tool test --position 7 "$D/report.pdf"
tool=$(tw_wait_window '^Panero Test Tool — report.pdf$' 10)
tw_check "--tool test: the window opens in the running Panero" test -n "$tool"
tw_check "… and the second start ends (exit 0)" test "$TW_RC" = 0
tw_check "the plugin is loaded now" test "$(tw_tools loaded)" = "(['test'],)"
cls=$(tw_window_class "$tool"); echo "WM_CLASS: $cls"
tw_check "the window has the tool's identity" has "$cls" '"io.github.norbcraft.panero.test"'
mcls=$(tw_window_class "$main"); echo "main WM_CLASS: $mcls"
tw_check "… the main window keeps Panero's identity" test "${mcls/panero.test/}" = "$mcls"
tw_shot 02-test-tool "$tool"
tw_close "$tool"
tw_check "… Esc closes the tool window" tw_gone '^Panero Test Tool' 5
tw_check "Panero keeps running after the tool's window closed" tw_alive "$TW_PID"

# ---- 3. D-Bus open directly; a missing tool
r=$(tw_tools open test "['$D/report.pdf']" 12 '')
tw_check "/Tools open(test) answers true" test "$r" = "(true,)"
tool=$(tw_wait_window '^Panero Test Tool' 10); [ -n "$tool" ] && tw_close "$tool"
tw_run --tool nonsense "$D/report.pdf"
echo "--tool nonsense: rc=$TW_RC: $TW_OUT"
tw_check "a tool Panero does not know: exit code 2" test "$TW_RC" = 2
tw_check "… with a message that names it" has "$TW_OUT" "nonsense"

# ---- 4. --tool photos is the image viewer
tw_run --tool photos "$D/photo.png"
viewer=$(tw_wait_window 'photo.png' 10)
tw_check "--tool photos: Photos opens in the running Panero" test -n "$viewer"
tw_check "… and the second start ends (exit 0)" test "$TW_RC" = 0
[ -n "$viewer" ] && { tw_shot 03-photos "$viewer"; xdotool windowfocus "$viewer"; xdotool key Escape; sleep 1; }
kill "$TW_PID"; tw_wait_exit "$TW_PID" 10

# ---- 5. on its own: only the tool, ends with its window
tw_start --tool test "$D/report.pdf"
alone=$TW_PID
tool=$(tw_wait_window '^Panero Test Tool — report.pdf$' 15)
tw_check "on its own: the tool's window opened" test -n "$tool"
tw_check "on its own: … no file manager window" test -z "$(tw_main_window 1)"
tw_check "on its own: D-Bus /Tools answers" test "$(tw_tools loaded)" = "(['test'],)"
tw_close "$tool"
tw_check "on its own: … Panero ends with the tool's last window" tw_wait_exit "$alone" 10

tw_finish
