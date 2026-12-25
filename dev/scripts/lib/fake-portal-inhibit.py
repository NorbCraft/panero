#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The desktop portal's Inhibit on a test's private session bus: writes what programs ask
# for into the file given, one line each:
#   inhibit 1 “photo.jpg” has unsaved changes      (1: the end of the session, 8: the display)
#   close 1
import sys

import dbus
import dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib

out = open(sys.argv[1], 'a', buffering=1)


class Request(dbus.service.Object):
    def __init__(self, bus, path, flags):
        super().__init__(bus, path)
        self.flags = flags

    @dbus.service.method('org.freedesktop.portal.Request')
    def Close(self):
        print('close', self.flags, file=out)
        self.remove_from_connection()


class Portal(dbus.service.Object):
    count = 0

    @dbus.service.method('org.freedesktop.portal.Inhibit', in_signature='sua{sv}', out_signature='o', sender_keyword='sender')
    def Inhibit(self, window, flags, options, sender=None):
        Portal.count += 1
        path = '/org/freedesktop/portal/desktop/request/%s/t%d' % (sender[1:].replace('.', '_'), Portal.count)
        print('inhibit', int(flags), options.get('reason', ''), file=out)
        Request(self.connection, path, int(flags))
        return dbus.ObjectPath(path)


DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
name = dbus.service.BusName('org.freedesktop.portal.Desktop', bus, do_not_queue=True)
Portal(bus, '/org/freedesktop/portal/desktop')
print('ready', file=out)
GLib.MainLoop().run()
