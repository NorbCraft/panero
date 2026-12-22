#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write the PDFs the Panero PDF tests use, without any library.

  make-test-pdfs.py <folder> [pages]

text.pdf     N pages (default 20) of A4 with a heading and lines of text;
             "lighthouse" on pages 3, 7 (twice) and 15; page 1 has the line
             "The quick brown fox jumps over the lazy dog.", a link to page 5
             and a link to https://example.org/; page 10 is landscape and
             page 12 has /Rotate 90; an outline: chapters 1-4, chapter 2
             with two sections.
long.pdf     300 short pages (the budget and scrolling checks).
damaged.pdf  not a PDF.

A protected copy is made by the tests with qpdf (--encrypt).
"""
import os
import sys


def escape(text):
    return text.replace("\\", "\\\\").replace("(", "\\(").replace(")", "\\)")


class Writer:
    def __init__(self):
        self.objects = []  # bytes of each object, numbered from 1

    def reserve(self):
        self.objects.append(None)
        return len(self.objects)

    def set(self, number, body):
        self.objects[number - 1] = body.encode("latin-1") if isinstance(body, str) else body

    def add(self, body):
        number = self.reserve()
        self.set(number, body)
        return number

    def stream(self, data, extra=""):
        data = data.encode("latin-1")
        return self.add(b"<< /Length %d %s >>\nstream\n" % (len(data), extra.encode()) + data + b"\nendstream")

    def save(self, path, root):
        out = bytearray(b"%PDF-1.7\n%\xe2\xe3\xcf\xd3\n")
        offsets = []
        for index, body in enumerate(self.objects, start=1):
            offsets.append(len(out))
            out += b"%d 0 obj\n" % index + body + b"\nendobj\n"
        xref = len(out)
        out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(self.objects) + 1)
        for offset in offsets:
            out += b"%010d 00000 n \n" % offset
        out += b"trailer\n<< /Size %d /Root %d 0 R /Info << /Title (Panero test document) >> >>\nstartxref\n%d\n%%%%EOF\n" % (
            len(self.objects) + 1, root, xref)
        with open(path, "wb") as f:
            f.write(out)


def text_pdf(path, count):
    w = Writer()
    catalog = w.reserve()
    pages = w.reserve()
    outlines = w.reserve()
    font = w.add("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>")
    page_numbers = [w.reserve() for _ in range(count)]
    for i, number in enumerate(page_numbers, start=1):
        landscape = i == 10
        width, height = (842, 595) if landscape else (595, 842)
        lines = ["BT /F1 26 Tf 72 %d Td (%s) Tj ET" % (height - 90, escape("Page %d" % i))]
        body = ["This is page %d of the Panero test document." % i,
                "Panero PDF shows pages one below the other.",
                "Search, copy and links are tested on these pages."]
        if i == 1:
            body = ["The quick brown fox jumps over the lazy dog.",
                    "Go to page 5",
                    "Visit example.org"] + body
        if i in (3, 15):
            body.append("A lighthouse stands on the rocks.")
        if i == 7:
            body.append("The lighthouse keeper and another lighthouse.")
        y = height - 140
        for line in body:
            lines.append("BT /F1 14 Tf 72 %d Td (%s) Tj ET" % (y, escape(line)))
            y -= 24
        content = w.stream("\n".join(lines))
        annots = ""
        if i == 1:
            to_five = w.add("<< /Type /Annot /Subtype /Link /Rect [70 %d 190 %d] /Border [0 0 0] /Dest [%d 0 R /XYZ 0 842 0] >>"
                            % (842 - 140 - 24 - 4, 842 - 140 - 24 + 16, page_numbers[4]))
            web = w.add("<< /Type /Annot /Subtype /Link /Rect [70 %d 210 %d] /Border [0 0 0] /A << /S /URI /URI (https://example.org/) >> >>"
                        % (842 - 140 - 48 - 4, 842 - 140 - 48 + 16))
            annots = "/Annots [%d 0 R %d 0 R]" % (to_five, web)
        rotate = "/Rotate 90" if i == 12 else ""
        w.set(number, "<< /Type /Page /Parent %d 0 R /MediaBox [0 0 %d %d] %s /Resources << /Font << /F1 %d 0 R >> >> /Contents %d 0 R %s >>"
              % (pages, width, height, rotate, font, content, annots))
    w.set(pages, "<< /Type /Pages /Kids [%s] /Count %d >>" % (" ".join("%d 0 R" % n for n in page_numbers), count))

    # the outline: Chapter 1 (page 1), Chapter 2 (page 3) with Section 2.1 (page 4) and 2.2 (page 6),
    # Chapter 3 (page 10), Chapter 4 (page 15)
    chapters = [("Chapter 1", 1, []), ("Chapter 2", 3, [("Section 2.1", 4), ("Section 2.2", 6)]),
                ("Chapter 3", 10, []), ("Chapter 4", min(15, count), [])]
    numbers = [w.reserve() for _ in chapters]
    for index, (title, page, sections) in enumerate(chapters):
        links = []
        if index > 0:
            links.append("/Prev %d 0 R" % numbers[index - 1])
        if index + 1 < len(chapters):
            links.append("/Next %d 0 R" % numbers[index + 1])
        if sections:
            section_numbers = [w.reserve() for _ in sections]
            for s_index, (s_title, s_page) in enumerate(sections):
                s_links = []
                if s_index > 0:
                    s_links.append("/Prev %d 0 R" % section_numbers[s_index - 1])
                if s_index + 1 < len(sections):
                    s_links.append("/Next %d 0 R" % section_numbers[s_index + 1])
                w.set(section_numbers[s_index], "<< /Title (%s) /Parent %d 0 R /Dest [%d 0 R /XYZ 0 842 0] %s >>"
                      % (s_title, numbers[index], page_numbers[s_page - 1], " ".join(s_links)))
            links.append("/First %d 0 R /Last %d 0 R /Count %d" % (section_numbers[0], section_numbers[-1], len(sections)))
        w.set(numbers[index], "<< /Title (%s) /Parent %d 0 R /Dest [%d 0 R /Fit] %s >>"
              % (title, outlines, page_numbers[page - 1], " ".join(links)))
    w.set(outlines, "<< /Type /Outlines /First %d 0 R /Last %d 0 R /Count %d >>" % (numbers[0], numbers[-1], len(chapters)))
    w.set(catalog, "<< /Type /Catalog /Pages %d 0 R /Outlines %d 0 R >>" % (pages, outlines))
    w.save(path, catalog)


def long_pdf(path, count):
    w = Writer()
    catalog = w.reserve()
    pages = w.reserve()
    font = w.add("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>")
    kids = []
    for i in range(1, count + 1):
        content = w.stream("BT /F1 40 Tf 200 420 Td (%s) Tj ET" % escape("Page %d" % i))
        kids.append(w.add("<< /Type /Page /Parent %d 0 R /MediaBox [0 0 595 842] /Resources << /Font << /F1 %d 0 R >> >> /Contents %d 0 R >>"
                          % (pages, font, content)))
    w.set(pages, "<< /Type /Pages /Kids [%s] /Count %d >>" % (" ".join("%d 0 R" % n for n in kids), count))
    w.set(catalog, "<< /Type /Catalog /Pages %d 0 R >>" % pages)
    w.save(path, catalog)


def main():
    folder = sys.argv[1]
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 20
    os.makedirs(folder, exist_ok=True)
    text_pdf(os.path.join(folder, "text.pdf"), max(count, 15))
    long_pdf(os.path.join(folder, "long.pdf"), 300)
    with open(os.path.join(folder, "damaged.pdf"), "wb") as f:
        f.write(b"%PDF-1.7\nthis is not really a PDF\n")


if __name__ == "__main__":
    main()
