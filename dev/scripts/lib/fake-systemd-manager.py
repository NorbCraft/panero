#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""systemd's Manager on a test's private session bus: writes down what it is asked.

For gui-portal-test.sh: Settings › Desktop Integration offers to restart the desktop
portal after its switch (org.freedesktop.systemd1.Manager.RestartUnit). On the test's
own bus there is no systemd; this stands in for it and restarts nothing.

    fake-systemd-manager.py FILE

Each RestartUnit call adds a line "RestartUnit UNIT MODE" to FILE.
"""
import sys

import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

XML = """
<node>
  <interface name="org.freedesktop.systemd1.Manager">
    <method name="RestartUnit">
      <arg type="s" name="name" direction="in"/>
      <arg type="s" name="mode" direction="in"/>
      <arg type="o" name="job" direction="out"/>
    </method>
  </interface>
</node>
"""


def main():
    record = sys.argv[1]
    loop = GLib.MainLoop()
    info = Gio.DBusNodeInfo.new_for_xml(XML)

    def on_call(_bus, _sender, _path, _iface, method, parameters, invocation):
        if method != "RestartUnit":
            invocation.return_dbus_error("org.freedesktop.DBus.Error.UnknownMethod", method)
            return
        unit, mode = parameters.unpack()
        with open(record, "a", encoding="utf-8") as out:
            out.write("RestartUnit %s %s\n" % (unit, mode))
        invocation.return_value(GLib.Variant("(o)", ("/org/freedesktop/systemd1/job/1",)))

    def on_bus(bus, _name):
        bus.register_object("/org/freedesktop/systemd1", info.interfaces[0], on_call, None, None)

    Gio.bus_own_name(Gio.BusType.SESSION, "org.freedesktop.systemd1", Gio.BusNameOwnerFlags.NONE,
                     on_bus, lambda *_: print("ready", flush=True), lambda *_: loop.quit())
    loop.run()


if __name__ == "__main__":
    main()
