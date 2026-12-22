#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""A program that asks the desktop portal for an Open or Save dialog and waits for the answer.

For gui-portal-test.sh (FM-8): `gdbus call` leaves the bus at once, and the portal closes
the requests of a program that is gone, so the test needs a caller that stays.

    portal-client.py METHOD TITLE OPTIONS [SECONDS]

METHOD is OpenFile, SaveFile or SaveFiles; OPTIONS a GVariant text of a{sv}
("{'current_folder': <b'/tmp'>}"). Prints the Response as GVariant text, or "timeout".
Uses the session bus of the environment (the test's private one).
"""
import sys

import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402


def main():
    method, title, options_text = sys.argv[1], sys.argv[2], sys.argv[3]
    seconds = int(sys.argv[4]) if len(sys.argv) > 4 else 60
    bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
    token = "panerotest"
    options = GLib.Variant.parse(GLib.VariantType.new("a{sv}"), options_text, None, None)
    entries = {}
    for i in range(options.n_children()):  # the values stay variants ("ay" is not a list of numbers)
        entry = options.get_child_value(i)
        entries[entry.get_child_value(0).get_string()] = entry.get_child_value(1).get_variant()
    entries["handle_token"] = GLib.Variant("s", token)
    options = GLib.Variant("a{sv}", entries)
    sender = bus.get_unique_name()[1:].replace(".", "_")
    handle = "/org/freedesktop/portal/desktop/request/%s/%s" % (sender, token)
    loop = GLib.MainLoop()
    answer = {}

    def on_response(_bus, _sender, _path, _iface, _signal, parameters):
        answer["text"] = parameters.print_(True)
        loop.quit()

    bus.signal_subscribe("org.freedesktop.portal.Desktop", "org.freedesktop.portal.Request", "Response",
                         handle, None, Gio.DBusSignalFlags.NO_MATCH_RULE, on_response)
    bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "AddMatch",
                  GLib.Variant("(s)", ("type='signal',interface='org.freedesktop.portal.Request',path='%s'" % handle,)),
                  None, Gio.DBusCallFlags.NONE, -1, None)
    bus.call_sync("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                  "org.freedesktop.portal.FileChooser", method, GLib.Variant.new_tuple(GLib.Variant("s", ""), GLib.Variant("s", title), options),
                  None, Gio.DBusCallFlags.NONE, -1, None)
    print("asked " + handle, flush=True)
    GLib.timeout_add_seconds(seconds, loop.quit)
    loop.run()
    print(answer.get("text", "timeout"), flush=True)


if __name__ == "__main__":
    main()
