#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""UDisks2 for window tests: three USB sticks that do not exist, on a test's own bus.

    fake-udisks2.py FOLDER

The caller's DBUS_SYSTEM_BUS_ADDRESS must name a private bus; the computer's own drives are
never seen or touched.

    DAMAGED  its file system cannot be mounted
    BUSY     mounted at FOLDER/BUSY; it is in use when it shall be unmounted
    SECRET   a drive with a password ("secret"); opened, it is mounted at FOLDER/SECRET

Each call that would change a drive is written to FOLDER/calls.txt.
"""
import os
import sys

import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

NAME = "org.freedesktop.UDisks2"
ROOT = "/org/freedesktop/UDisks2"
BLOCKS = ROOT + "/block_devices/"
OPTIONS = '<arg type="a{sv}" name="options" direction="in"/>'
XML = f"""
<node>
  <interface name="org.freedesktop.DBus.ObjectManager">
    <method name="GetManagedObjects"><arg type="a{{oa{{sa{{sv}}}}}}" name="objects" direction="out"/></method>
    <signal name="InterfacesAdded"><arg type="o"/><arg type="a{{sa{{sv}}}}"/></signal>
    <signal name="InterfacesRemoved"><arg type="o"/><arg type="as"/></signal>
  </interface>
  <interface name="{NAME}.Drive">
    <method name="Eject">{OPTIONS}</method>
    <method name="PowerOff">{OPTIONS}</method>
    <property name="Vendor" type="s" access="read"/>
    <property name="Model" type="s" access="read"/>
    <property name="Serial" type="s" access="read"/>
    <property name="Id" type="s" access="read"/>
    <property name="Media" type="s" access="read"/>
    <property name="MediaCompatibility" type="as" access="read"/>
    <property name="ConnectionBus" type="s" access="read"/>
    <property name="Removable" type="b" access="read"/>
    <property name="MediaRemovable" type="b" access="read"/>
    <property name="MediaAvailable" type="b" access="read"/>
    <property name="Ejectable" type="b" access="read"/>
    <property name="Optical" type="b" access="read"/>
    <property name="CanPowerOff" type="b" access="read"/>
    <property name="Size" type="t" access="read"/>
  </interface>
  <interface name="{NAME}.Block">
    <property name="Device" type="ay" access="read"/>
    <property name="PreferredDevice" type="ay" access="read"/>
    <property name="DeviceNumber" type="t" access="read"/>
    <property name="Drive" type="o" access="read"/>
    <property name="Size" type="t" access="read"/>
    <property name="IdUsage" type="s" access="read"/>
    <property name="IdType" type="s" access="read"/>
    <property name="IdLabel" type="s" access="read"/>
    <property name="IdUUID" type="s" access="read"/>
    <property name="CryptoBackingDevice" type="o" access="read"/>
    <property name="HintIgnore" type="b" access="read"/>
    <property name="HintSystem" type="b" access="read"/>
    <property name="ReadOnly" type="b" access="read"/>
  </interface>
  <interface name="{NAME}.Filesystem">
    <method name="Mount">{OPTIONS}<arg type="s" name="path" direction="out"/></method>
    <method name="Unmount">{OPTIONS}</method>
    <property name="MountPoints" type="aay" access="read"/>
  </interface>
  <interface name="{NAME}.Encrypted">
    <method name="Unlock"><arg type="s" name="passphrase" direction="in"/>{OPTIONS}<arg type="o" name="cleartext" direction="out"/></method>
    <method name="Lock">{OPTIONS}</method>
    <property name="CleartextDevice" type="o" access="read"/>
  </interface>
</node>
"""
INFO = Gio.DBusNodeInfo.new_for_xml(XML)
FOLDER = os.path.abspath(sys.argv[1])
objects = {}  # path -> {interface: {property: GLib.Variant}}
bus = None


def text(value):
    return GLib.Variant("ay", value.encode() + b"\0")


def stick(letter, label, usage, kind, mounted=None):
    drive = f"{ROOT}/drives/Test_{label}"
    flags = {"Removable": True, "MediaRemovable": False, "MediaAvailable": True, "Ejectable": True, "Optical": False, "CanPowerOff": True}
    objects[drive] = {f"{NAME}.Drive": {
        "Vendor": GLib.Variant("s", "Test"), "Model": GLib.Variant("s", "Stick"), "Serial": GLib.Variant("s", label),
        "Id": GLib.Variant("s", "Test-" + label), "Media": GLib.Variant("s", "thumb"),
        "MediaCompatibility": GLib.Variant("as", ["thumb"]), "ConnectionBus": GLib.Variant("s", "usb"),
        "Size": GLib.Variant("t", 8 << 30), **{k: GLib.Variant("b", v) for k, v in flags.items()}}}
    block(f"sd{letter}1", drive, label, usage, kind, mounted)


def block(name, drive, label, usage, kind, mounted=None, backing="/"):
    interfaces = {f"{NAME}.Block": {
        "Device": text("/dev/" + name), "PreferredDevice": text("/dev/" + name),
        "DeviceNumber": GLib.Variant("t", 60000 + sum(name.encode())), "Drive": GLib.Variant("o", drive),
        "Size": GLib.Variant("t", 8 << 30), "IdUsage": GLib.Variant("s", usage), "IdType": GLib.Variant("s", kind),
        "IdLabel": GLib.Variant("s", label), "IdUUID": GLib.Variant("s", "test-" + name),
        "CryptoBackingDevice": GLib.Variant("o", backing), "HintIgnore": GLib.Variant("b", False),
        "HintSystem": GLib.Variant("b", False), "ReadOnly": GLib.Variant("b", False)}}
    if usage == "crypto":
        interfaces[f"{NAME}.Encrypted"] = {"CleartextDevice": GLib.Variant("o", "/")}
    else:
        interfaces[f"{NAME}.Filesystem"] = {"MountPoints": GLib.Variant("aay", [])}
    objects[BLOCKS + name] = interfaces
    if mounted:
        interfaces[f"{NAME}.Filesystem"]["MountPoints"] = GLib.Variant("aay", [mounted.encode() + b"\0"])


def change(path, interface, name, value):
    objects[path][interface][name] = value
    bus.emit_signal(None, path, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                    GLib.Variant("(sa{sv}as)", (interface, {name: value}, [])))


def register(path):
    def get(_bus, _sender, at, interface, name):
        return objects[at][interface].get(name)

    for interface in objects[path]:
        bus.register_object(path, INFO.lookup_interface(interface), on_call, get, None)


def answer(path, interface, method, arguments):
    """The answer as (type, values); RuntimeError(name, text) for an error."""
    name = path.rsplit("/", 1)[1]
    if method == "GetManagedObjects":
        return "(a{oa{sa{sv}}})", (objects,)
    if method == "Mount":
        label = objects[path][f"{NAME}.Block"]["IdLabel"].get_string()
        if label == "DAMAGED":
            raise RuntimeError("Failed", f"Error mounting /dev/{name} at /media/test/DAMAGED: wrong fs type, bad option, bad superblock on "
                                         f"/dev/{name}, missing codepage or helper program, or other error")
        folder = os.path.join(FOLDER, label)
        os.makedirs(folder, exist_ok=True)
        change(path, interface, "MountPoints", GLib.Variant("aay", [folder.encode() + b"\0"]))
        return "(s)", (folder,)
    if method == "Unmount":
        if objects[path][f"{NAME}.Block"]["IdLabel"].get_string() == "BUSY":
            raise RuntimeError("DeviceBusy", f"Error unmounting /dev/{name}: target is busy")
        change(path, interface, "MountPoints", GLib.Variant("aay", []))
        return None, None
    if method == "Unlock":
        if arguments[0] != "secret":
            raise RuntimeError("Failed", f"Error unlocking /dev/{name}: Failed to activate device: Operation not permitted")
        inside = BLOCKS + "dm_2d9"
        if inside not in objects:
            block("dm_2d9", "/", "SECRET", "filesystem", "ext4", backing=path)
            register(inside)
            bus.emit_signal(None, ROOT, "org.freedesktop.DBus.ObjectManager", "InterfacesAdded",
                            GLib.Variant("(oa{sa{sv}})", (inside, objects[inside])))
        change(path, interface, "CleartextDevice", GLib.Variant("o", inside))
        return "(o)", (inside,)
    if method == "Lock":
        change(path, interface, "CleartextDevice", GLib.Variant("o", "/"))
    return None, None


def on_call(_bus, _sender, path, interface, method, parameters, invocation):
    if method != "GetManagedObjects":
        with open(os.path.join(FOLDER, "calls.txt"), "a", encoding="utf-8") as out:
            out.write(f"{method} {path.rsplit('/', 1)[1]}\n")  # (never what was typed)
    try:
        signature, values = answer(path, interface, method, parameters.unpack())
    except RuntimeError as error:
        invocation.return_dbus_error(f"{NAME}.Error.{error.args[0]}", error.args[1])
        return
    invocation.return_value(GLib.Variant(signature, values) if signature else None)


def on_bus(connection, _name):
    global bus
    bus = connection
    bus.register_object(ROOT, INFO.lookup_interface("org.freedesktop.DBus.ObjectManager"), on_call, None, None)
    for path in list(objects):
        register(path)


def main():
    if not os.environ.get("DBUS_SYSTEM_BUS_ADDRESS"):
        sys.exit("fake-udisks2.py: no private system bus is set")
    os.makedirs(os.path.join(FOLDER, "BUSY"), exist_ok=True)
    stick("x", "DAMAGED", "filesystem", "ext4")
    stick("y", "BUSY", "filesystem", "vfat", mounted=os.path.join(FOLDER, "BUSY"))
    stick("z", "SECRET", "crypto", "crypto_LUKS")
    loop = GLib.MainLoop()
    Gio.bus_own_name(Gio.BusType.SYSTEM, NAME, Gio.BusNameOwnerFlags.NONE, on_bus,
                     lambda *_: print("ready", flush=True), lambda *_: loop.quit())
    loop.run()


if __name__ == "__main__":
    main()
