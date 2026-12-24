#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# A stand-in for CUPS on 127.0.0.1 for the tests of printing (review 6-3): one printer,
# "Test". Nothing is printed. Programs find it through CUPS_SERVER=127.0.0.1:PORT.
#   fake-cups.py PORTFILE LOG [accept|refuse|file whose existence means "refuse"] [answer after N s]
# While the file $FAKE_CUPS_NONE exists it has no printer.
# It takes a free port and writes it to PORTFILE; LOG gets each request, and
# LOG.pdf the last document it took.
import http.server
import os
import struct
import sys
import time

portfile, logname = sys.argv[1:3]
mode = sys.argv[3] if len(sys.argv) > 3 else "accept"
delay = float(sys.argv[4]) if len(sys.argv) > 4 else 0
log = open(logname, "w", buffering=1)
PPD = b"""*PPD-Adobe: "4.3"
*FormatVersion: "4.3"
*FileVersion: "1.0"
*LanguageVersion: English
*LanguageEncoding: ISOLatin1
*PCFileName: "TEST.PPD"
*Product: "(Test)"
*Manufacturer: "Test"
*ModelName: "Test"
*ShortNickName: "Test"
*NickName: "Test printer"
*PSVersion: "(3010.000) 0"
*LanguageLevel: "3"
*ColorDevice: True
*DefaultColorSpace: RGB
*cupsVersion: 1.2
*cupsFilter: "application/vnd.cups-pdf 0 -"
*OpenUI *PageSize/Media Size: PickOne
*DefaultPageSize: A4
*PageSize A4/A4: "<</PageSize[595 842]>>setpagedevice"
*PageSize A6/A6: "<</PageSize[298 420]>>setpagedevice"
*CloseUI: *PageSize
*OpenUI *PageRegion/Media Size: PickOne
*DefaultPageRegion: A4
*PageRegion A4/A4: "<</PageSize[595 842]>>setpagedevice"
*PageRegion A6/A6: "<</PageSize[298 420]>>setpagedevice"
*CloseUI: *PageRegion
*DefaultImageableArea: A4
*ImageableArea A4/A4: "12 12 583 830"
*ImageableArea A6/A6: "12 12 286 408"
*DefaultPaperDimension: A4
*PaperDimension A4/A4: "595 842"
*PaperDimension A6/A6: "298 420"
"""
OPS = {2: "Print-Job", 4: "Validate-Job", 5: "Create-Job", 6: "Send-Document", 8: "Cancel-Job", 9: "Get-Job-Attributes",
       0xA: "Get-Jobs", 0xB: "Get-Printer-Attributes", 0x4001: "CUPS-Get-Default", 0x4002: "CUPS-Get-Printers"}


def attribute(tag, name, value):
    if isinstance(value, int):
        value = struct.pack(">i", value)
    if isinstance(value, str):
        value = value.encode()
    name = name.encode()
    return bytes([tag]) + struct.pack(">H", len(name)) + name + struct.pack(">H", len(value)) + value


def refuses():
    return mode == "refuse" or (mode != "accept" and os.path.exists(mode))


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def do_GET(self):
        log.write("GET %s\n" % self.path)
        time.sleep(delay)
        self.send_response(200)
        self.send_header("Content-Type", "application/vnd.cups-ppd")
        self.send_header("Content-Length", str(len(PPD)))
        self.end_headers()
        self.wfile.write(PPD)

    def body(self):
        if self.headers.get("Transfer-Encoding", "") != "chunked":
            return self.rfile.read(int(self.headers.get("Content-Length", 0)))
        result = b""
        while True:
            size = int(self.rfile.readline().split(b";")[0], 16)
            result += self.rfile.read(size)
            self.rfile.readline()
            if size == 0:
                return result

    def do_POST(self):
        if self.headers.get("Expect"):
            self.send_response_only(100)
            self.end_headers()
        body = self.body()
        version, operation, request = struct.unpack(">HHI", body[:8])
        log.write("%s %s bytes=%d\n" % (OPS.get(operation, hex(operation)), self.path, len(body)))
        time.sleep(delay)
        status, groups = 0, b""
        message = 'Destination "Test" is not accepting jobs.'
        if operation in (0xB, 0x4001, 0x4002) and os.path.exists(os.environ.get("FAKE_CUPS_NONE", "/nonexistent")):
            status, message = 0x0406, "No destinations added."
        elif operation in (0xB, 0x4001, 0x4002):
            groups = (b"\x04" + attribute(0x42, "printer-name", "Test") + attribute(0x45, "printer-uri-supported", "ipp://localhost/printers/Test")
                      + attribute(0x23, "printer-state", 3) + attribute(0x22, "printer-is-accepting-jobs", b"\x01")
                      + attribute(0x23, "printer-type", 0x1000 | 4) + attribute(0x41, "printer-info", "Test printer")
                      + attribute(0x41, "printer-make-and-model", "Test"))
        elif operation in (2, 4, 5, 6) and refuses():
            status = 0x0506
        elif operation in (2, 5, 6):
            groups = b"\x02" + attribute(0x21, "job-id", 42) + attribute(0x45, "job-uri", "ipp://localhost/jobs/42") + attribute(0x23, "job-state", 3)
            if operation in (2, 6) and b"%PDF" in body:
                with open(logname + ".pdf", "wb") as document:
                    document.write(body[body.index(b"%PDF"):])
        answer = (struct.pack(">HHI", 0x0200, status, request) + b"\x01" + attribute(0x47, "attributes-charset", "utf-8")
                  + attribute(0x48, "attributes-natural-language", "en")
                  + (attribute(0x41, "status-message", message) if status else b"") + groups + b"\x03")
        self.send_response(200)
        self.send_header("Content-Type", "application/ipp")
        self.send_header("Content-Length", str(len(answer)))
        self.end_headers()
        self.wfile.write(answer)


server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
with open(portfile + ".new", "w") as out:
    out.write(str(server.server_address[1]))
os.rename(portfile + ".new", portfile)
server.serve_forever()
