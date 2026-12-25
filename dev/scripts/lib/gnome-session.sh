# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# A private GNOME Shell for window tests on Wayland (sourced). The window tests
# run on Xvfb (X11), where two problems of 0.8.0~dev.1 could not show: frames
# drawn in memory were transparent in a Wayland window, and the tools' taskbar
# icons were missing. This starts the system's GNOME Shell headless
# (`--headless --wayland --virtual-monitor`), with the distribution's
# extensions (Zorin's taskbar on Zorin OS), its own D-Bus session, a temporary
# HOME and its own XDG_RUNTIME_DIR. Nothing reaches the user's session: no
# window, no setting, no file. A small extension of the test's own switches
# the shell's unsafe mode on, for Eval (the windows' app IDs, input) and
# Screenshot.
#
#   gs_start DIR [DATA_DIRS]   start the shell; DATA_DIRS: its XDG_DATA_DIRS
#   gs_client                  export the environment of a client of that shell
#   gs_eval JS                 the shell's Eval; prints the result
#   gs_shot FILE               a screenshot of the whole screen
#   gs_key KEY...              keys by Clutter name: Right, space, Control_L+q
#   gs_type TEXT               a text, character by character (no quote signs)
#   gs_wait_window TITLE [S]   until a window whose title has TITLE is there
#   gs_windows                 every window: title,app,FOCUS,minimized,child of TITLE
#   gs_click X Y [BUTTON]      gs_drag X1 Y1 X2 Y2 [BUTTON]
#   gs_move X Y                the pointer goes there, without a click
#   gs_window_rect TITLE       "x y w h" of the first window whose title has TITLE
#   gs_window_app TITLE        the app ID the shell gives that window (the taskbar's)
#   gs_icon_loads NAME         the icon NAME loads as the taskbar would load it
#   gs_stop                    stops every process of this session (found by
#                              its XDG_RUNTIME_DIR: only what the test started)

gs_available() {
  command -v gnome-shell >/dev/null && gnome-shell --help 2>&1 | grep -q -- '--headless'
}

gs_start() { # dir [data dirs]
  GS_DIR=$1
  local data_dirs=${2:-/usr/local/share:/usr/share}
  rm -rf "$GS_DIR"; mkdir -p "$GS_DIR/home" "$GS_DIR/run"; chmod 700 "$GS_DIR/run"
  local ext="$GS_DIR/home/.local/share/gnome-shell/extensions/panero-test@local"
  mkdir -p "$ext"
  printf '{"uuid": "panero-test@local", "name": "Panero window test", "description": "Test session only: unsafe mode for Eval and Screenshot", "shell-version": ["%s"]}\n' \
    "$(gnome-shell --version | grep -o '[0-9]*' | head -1)" > "$ext/metadata.json"
  cat > "$ext/extension.js" <<'JS'
import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';
export default class PaneroTest extends Extension {
    enable() { global.context.unsafe_mode = true; }
    disable() {}
}
JS
  cat > "$GS_DIR/inner.sh" <<'SH'
#!/usr/bin/env bash
echo "$DBUS_SESSION_BUS_ADDRESS" > "$GS_DIR/bus"
list=$(gsettings get org.gnome.shell enabled-extensions)
case "$list" in *"[]"*|"@as []") list="['panero-test@local']" ;; *) list="${list%]*}, 'panero-test@local']" ;; esac
gsettings set org.gnome.shell enabled-extensions "$list"
# Desktop icons (DING, also Zorin's and Ubuntu's copies) end every other DING process
# they find in /proc when they start, the user's own session's too: never in a test
icons=$(cd /usr/share/gnome-shell/extensions 2>/dev/null && ls -d *desktop-icons* ding@* 2>/dev/null | sed "s/.*/'&'/" | paste -sd,)
gsettings set org.gnome.shell disabled-extensions "[${icons}]"
gsettings set org.gnome.desktop.interface enable-animations false
exec gnome-shell --headless --wayland --no-x11 --wayland-display=wl-panero-test --virtual-monitor 1920x1080
SH
  chmod +x "$GS_DIR/inner.sh"
  test_system_bus "$GS_DIR/run"
  env -i PATH="${PATH%%:*}:/usr/bin:/bin" PANERO_TEST_RUN="$PANERO_TEST_RUN" DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SYSTEM_BUS_ADDRESS" HOME="$GS_DIR/home" GS_DIR="$GS_DIR" XDG_RUNTIME_DIR="$GS_DIR/run" \
    XDG_CONFIG_HOME="$GS_DIR/home/.config" XDG_DATA_HOME="$GS_DIR/home/.local/share" XDG_CACHE_HOME="$GS_DIR/home/.cache" \
    XDG_DATA_DIRS="$data_dirs" XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP="${GS_DESKTOP:-zorin:GNOME}" LANG=en_US.UTF-8 \
    setsid dbus-run-session -- "$GS_DIR/inner.sh" > "$GS_DIR/shell.log" 2>&1 &
  local i
  for i in $(seq 1 80); do
    if [ -s "$GS_DIR/bus" ] && DBUS_SESSION_BUS_ADDRESS=$(cat "$GS_DIR/bus") gdbus call --session --dest org.gnome.Shell \
         --object-path /org/gnome/Shell --method org.gnome.Shell.Eval "global.context.unsafe_mode" 2>/dev/null | grep -q "true, 'true'"; then
      return 0
    fi
    sleep 0.5
  done
  return 1
}

gs_client() {
  export DBUS_SESSION_BUS_ADDRESS
  DBUS_SESSION_BUS_ADDRESS=$(cat "$GS_DIR/bus")
  export WAYLAND_DISPLAY=wl-panero-test XDG_RUNTIME_DIR="$GS_DIR/run" XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP="${GS_DESKTOP:-zorin:GNOME}"
  unset DISPLAY SESSION_MANAGER QT_QPA_PLATFORM
  # the virtual keyboard and pointer made now: a device's first event, sent while the
  # shell still adds the device, was lost (the first F of a test did nothing)
  gs_eval "$(_gs_device KEYBOARD); $(_gs_device POINTER); true" >/dev/null
  sleep 1
}

gs_eval() {
  gdbus call --session --dest org.gnome.Shell --object-path /org/gnome/Shell --method org.gnome.Shell.Eval "$1" 2>/dev/null \
    | sed -e "s/^(true, '//" -e "s/')\$//" -e 's/^"//' -e 's/"$//'
}

gs_shot() {
  gdbus call --session --dest org.gnome.Shell --object-path /org/gnome/Shell/Screenshot \
    --method org.gnome.Shell.Screenshot.Screenshot false false "$1" >/dev/null 2>&1
}

_gs_device() { # kind (KEYBOARD|POINTER) -> JS expression of a virtual device kept by the shell
  echo "(global._paneroTest$1 = global._paneroTest$1 || imports.gi.Clutter.get_default_backend().get_default_seat().create_virtual_device(imports.gi.Clutter.InputDeviceType.$1_DEVICE))"
}

gs_key() {
  local k
  for k in "$@"; do
    gs_eval "const C = imports.gi.Clutter; const d = $(_gs_device KEYBOARD); const keys = '$k'.split('+'); let t = imports.gi.GLib.get_monotonic_time();
      for (const n of keys) d.notify_keyval(t++, C['KEY_' + n], C.KeyState.PRESSED);
      for (const n of keys.reverse()) d.notify_keyval(t++, C['KEY_' + n], C.KeyState.RELEASED); true" >/dev/null
    sleep 0.4
  done
}

gs_type() { # text
  gs_eval "const C = imports.gi.Clutter; const d = $(_gs_device KEYBOARD); let t = imports.gi.GLib.get_monotonic_time();
    for (const c of '$1') { const k = C.unicode_to_keysym(c.codePointAt(0));
      d.notify_keyval(t++, k, C.KeyState.PRESSED); d.notify_keyval(t++, k, C.KeyState.RELEASED); } true" >/dev/null
  sleep 0.6
}

gs_wait_window() { # title part [seconds]
  local i
  for ((i = 0; i < ${2:-15} * 4; i++)); do
    [ -n "$(gs_window_rect "$1")" ] && return 0
    sleep 0.25
  done
  return 1
}

gs_windows() {
  gs_eval "global.get_window_actors().map(a => a.meta_window).map(w => [w.get_title(), w.get_wm_class(), w.has_focus() ? 'FOCUS' : '',
    w.minimized ? 'minimized' : '', w.get_transient_for() ? 'child of ' + w.get_transient_for().get_title() : ''].join(',')).join(' | ')"
}

gs_click() { # x y [button]
  gs_eval "const C = imports.gi.Clutter; const d = $(_gs_device POINTER); let t = imports.gi.GLib.get_monotonic_time();
    d.notify_absolute_motion(t, $1, $2); d.notify_button(t + 20000, ${3:-1}, C.ButtonState.PRESSED);
    d.notify_button(t + 60000, ${3:-1}, C.ButtonState.RELEASED); true" >/dev/null
  sleep 0.4
}

gs_move() { # x y: the pointer goes there, as a hand does (a submenu opens under it)
  gs_eval "const d = $(_gs_device POINTER); const t = imports.gi.GLib.get_monotonic_time();
    for (let i = 8; i >= 0; i--) d.notify_absolute_motion(t + (8 - i) * 15000, $1 - i * 2, $2 - (i > 4 ? 1 : 0)); true" >/dev/null
  sleep 0.3
}

gs_drag() { # x1 y1 x2 y2 [button]
  gs_eval "const C = imports.gi.Clutter; const d = $(_gs_device POINTER); let t = imports.gi.GLib.get_monotonic_time();
    d.notify_absolute_motion(t, $1, $2); d.notify_button(t + 20000, ${5:-1}, C.ButtonState.PRESSED);
    for (let i = 1; i <= 10; i++) d.notify_absolute_motion(t + 20000 + i * 15000, $1 + ($3 - $1) * i / 10, $2 + ($4 - $2) * i / 10);
    d.notify_button(t + 200000, ${5:-1}, C.ButtonState.RELEASED); true" >/dev/null
  sleep 0.6
}

_gs_find() { # title part -> JS expression of the window
  echo "global.get_window_actors().map(a => a.meta_window).find(w => (w.get_title() || '').includes('$1'))"
}

gs_window_rect() {
  gs_eval "const w = $(_gs_find "$1"); const r = w ? w.get_frame_rect() : null; r ? [r.x, r.y, r.width, r.height].join(' ') : ''"
}

gs_window_app() {
  gs_eval "const w = $(_gs_find "$1"); const a = w ? imports.gi.Shell.WindowTracker.get_default().get_window_app(w) : null; a ? a.get_id() : ''"
}

gs_icon_loads() { # name -> "WxH path" when the icon loads at the taskbar's size
  gs_eval "const t = new (imports.gi.St.IconTheme)(); const i = t.lookup_icon('$1', 48, 0);
    let r = ''; try { const p = i ? i.load_icon() : null; r = p ? p.get_width() + 'x' + p.get_height() + ' ' + i.get_filename() : ''; } catch (e) { r = ''; } r"
}

gs_stop() {
  [ -n "${GS_DIR:-}" ] || return 0
  local pids p
  pids=$(for p in /proc/[0-9]*; do tr '\0' '\n' < "$p/environ" 2>/dev/null | grep -qx "XDG_RUNTIME_DIR=$GS_DIR/run" && echo "${p#/proc/}"; done 2>/dev/null)
  [ -n "$pids" ] && kill $pids 2>/dev/null
  sleep 2
  pids=$(for p in /proc/[0-9]*; do tr '\0' '\n' < "$p/environ" 2>/dev/null | grep -qx "XDG_RUNTIME_DIR=$GS_DIR/run" && echo "${p#/proc/}"; done 2>/dev/null)
  [ -n "$pids" ] && kill -9 $pids 2>/dev/null
  for p in "$GS_DIR/run/doc" "$GS_DIR/run/gvfs"; do
    grep -q " $p " /proc/mounts 2>/dev/null && fusermount -u "$p" 2>/dev/null
  done
  return 0
}
