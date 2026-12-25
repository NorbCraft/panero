/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROFIXTUREFORM_H
#define PANEROFIXTUREFORM_H

#include <QByteArray>
#include <QList>

/// A PDF of these objects, the first one numbered 1 and the catalog.
inline QByteArray paneroPdfOf(const QList<QByteArray> &objects)
{
    QByteArray out = "%PDF-1.6\n";
    QList<int> offsets;
    for (int i = 0; i < objects.size(); ++i) {
        offsets << out.size();
        out += QByteArray::number(i + 1) + " 0 obj\n" + objects.at(i) + "\nendobj\n";
    }
    const int xref = out.size();
    out += "xref\n0 " + QByteArray::number(objects.size() + 1) + "\n0000000000 65535 f \n";
    for (int offset : offsets)
        out += QByteArray::number(offset).rightJustified(10, '0') + " 00000 n \n";
    out += "trailer\n<< /Size " + QByteArray::number(objects.size() + 1) + " /Root 1 0 R >>\nstartxref\n" + QByteArray::number(xref) + "\n%%EOF\n";
    return out;
}

inline QByteArray paneroPdfStream(const QByteArray &dictionary, const QByteArray &data)
{
    return dictionary + " /Length " + QByteArray::number(data.size()) + " >>\nstream\n" + data + "\nendstream";
}

/**
 * A two-page PDF form for the tests of Fill & Sign (DOC-5): written byte by
 * byte, because Qt's PDF writer makes no form fields. Page 1 (US Letter):
 * a text field "name" (Ada), a multi-line "address", a check box "agree",
 * the radio buttons "size" (S, M), a combo box "country" (Austria, Hungary,
 * Slovenia; Hungary chosen) and a list "colours" (Red, Green, Blue; several may be chosen).
 * Page 2 is turned a quarter (/Rotate 90) and has a text field "rotated" near
 * the bottom left of its unturned page.
 */
inline QByteArray paneroFormPdf()
{
    QList<QByteArray> objects;
    const auto stream = [](const QByteArray &dictionary, const QByteArray &data) {
        return dictionary + " /Length " + QByteArray::number(data.size()) + " >>\nstream\n" + data + "\nendstream";
    };
    // 1 catalog, 2 pages, 3 form
    objects << "<< /Type /Catalog /Pages 2 0 R /AcroForm 3 0 R >>";
    objects << "<< /Type /Pages /Kids [4 0 R 5 0 R] /Count 2 >>";
    objects << "<< /Fields [10 0 R 11 0 R 12 0 R 13 0 R 16 0 R 17 0 R 18 0 R] /NeedAppearances true"
               " /DA (/Helv 0 Tf 0 g) /DR << /Font << /Helv 6 0 R /ZaDb 7 0 R >> >> >>";
    // 4, 5 the pages
    objects << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Contents 8 0 R /Resources << /Font << /F1 6 0 R >> >>"
               " /Annots [10 0 R 11 0 R 12 0 R 14 0 R 15 0 R 16 0 R 17 0 R] >>";
    objects << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Rotate 90 /Contents 9 0 R /Resources << /Font << /F1 6 0 R >> >>"
               " /Annots [18 0 R] >>";
    // 6, 7 fonts
    objects << "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>";
    objects << "<< /Type /Font /Subtype /Type1 /BaseFont /ZapfDingbats >>";
    // 8, 9 the pages' text
    objects << stream("<<", "BT /F1 12 Tf 72 710 Td (Name) Tj 0 -50 Td (Address) Tj 0 -84 Td (I agree) Tj 0 -40 Td (Size: S  M) Tj"
                            " 0 -50 Td (Country) Tj 0 -40 Td (Colours) Tj ET");
    objects << stream("<<", "BT /F1 12 Tf 100 130 Td (Rotated page) Tj ET");
    // 10 name, 11 address (multi-line)
    objects << "<< /Type /Annot /Subtype /Widget /FT /Tx /T (name) /TU (Your name) /V (Ada) /Rect [72 680 300 700]"
               " /DA (/Helv 12 Tf 0 g) /F 4 /P 4 0 R >>";
    objects << "<< /Type /Annot /Subtype /Widget /FT /Tx /T (address) /Ff 4096 /Rect [72 600 300 660]"
               " /DA (/Helv 10 Tf 0 g) /F 4 /P 4 0 R >>";
    // 12 agree (check box)
    objects << "<< /Type /Annot /Subtype /Widget /FT /Btn /T (agree) /V /Off /AS /Off /Rect [140 566 154 580] /F 4 /P 4 0 R"
               " /MK << /CA (4) >> /DA (/ZaDb 0 Tf 0 g) /AP << /N << /Yes 19 0 R /Off 20 0 R >> >> >>";
    // 13 size (radio group), 14 S, 15 M
    objects << "<< /FT /Btn /T (size) /Ff 49152 /V /Off /Kids [14 0 R 15 0 R] >>";
    objects << "<< /Type /Annot /Subtype /Widget /Parent 13 0 R /AS /Off /Rect [140 526 154 540] /F 4 /P 4 0 R"
               " /MK << /CA (l) >> /DA (/ZaDb 0 Tf 0 g) /AP << /N << /S 19 0 R /Off 20 0 R >> >> >>";
    objects << "<< /Type /Annot /Subtype /Widget /Parent 13 0 R /AS /Off /Rect [180 526 194 540] /F 4 /P 4 0 R"
               " /MK << /CA (l) >> /DA (/ZaDb 0 Tf 0 g) /AP << /N << /M 19 0 R /Off 20 0 R >> >> >>";
    // 16 country (combo box), 17 colours (list)
    objects << "<< /Type /Annot /Subtype /Widget /FT /Ch /Ff 131072 /T (country) /Opt [(Austria) (Hungary) (Slovenia)] /V (Hungary)"
               " /Rect [140 470 300 490] /DA (/Helv 11 Tf 0 g) /F 4 /P 4 0 R >>";
    objects << "<< /Type /Annot /Subtype /Widget /FT /Ch /Ff 2097152 /T (colours) /Opt [(Red) (Green) (Blue)]"
               " /Rect [140 380 300 450] /DA (/Helv 11 Tf 0 g) /F 4 /P 4 0 R >>";
    // 18 rotated (page 2)
    objects << "<< /Type /Annot /Subtype /Widget /FT /Tx /T (rotated) /Rect [100 100 300 120] /DA (/Helv 12 Tf 0 g) /F 4 /P 5 0 R >>";
    // 19, 20 the buttons' on and off pictures
    objects << stream("<< /Type /XObject /Subtype /Form /BBox [0 0 14 14]", "0 0 0 rg 3 3 8 8 re f");
    objects << stream("<< /Type /XObject /Subtype /Form /BBox [0 0 14 14]", "");

    return paneroPdfOf(objects);
}

/**
 * Two pages whose fields share their names: "name" stands on both pages (one field with
 * two places), "city" too (two fields of the same name, as some programs write it), and
 * "married" is ticked as Yes (page 1 and 2) or No (page 1).
 */
inline QByteArray paneroSharedFieldsPdf()
{
    const QByteArray boxes = " /F 4 /AS /Off /MK << /CA (4) >> /DA (/ZaDb 0 Tf 0 g)";
    QList<QByteArray> objects;
    objects << "<< /Type /Catalog /Pages 2 0 R /AcroForm 3 0 R >>";
    objects << "<< /Type /Pages /Kids [4 0 R 5 0 R] /Count 2 >>";
    objects << "<< /Fields [8 0 R 11 0 R 12 0 R 13 0 R] /DA (/Helv 0 Tf 0 g) /DR << /Font << /Helv 6 0 R /ZaDb 7 0 R >> >> >>";
    objects << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 600 800] /Resources << >> /Annots [9 0 R 11 0 R 14 0 R 15 0 R] >>";
    objects << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 600 800] /Resources << >> /Annots [10 0 R 12 0 R 16 0 R] >>";
    objects << "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>";
    objects << "<< /Type /Font /Subtype /Type1 /BaseFont /ZapfDingbats >>";
    // 8 name, 9 on page 1, 10 on page 2
    objects << "<< /FT /Tx /T (name) /DA (/Helv 12 Tf 0 g) /Kids [9 0 R 10 0 R] >>";
    objects << "<< /Type /Annot /Subtype /Widget /Parent 8 0 R /Rect [100 700 300 720] /F 4 >>";
    objects << "<< /Type /Annot /Subtype /Widget /Parent 8 0 R /Rect [100 700 300 720] /F 4 >>";
    // 11, 12 city
    objects << "<< /Type /Annot /Subtype /Widget /FT /Tx /T (city) /DA (/Helv 12 Tf 0 g) /Rect [100 600 300 620] /F 4 >>";
    objects << "<< /Type /Annot /Subtype /Widget /FT /Tx /T (city) /DA (/Helv 12 Tf 0 g) /Rect [100 600 300 620] /F 4 >>";
    // 13 married, 14 Yes and 15 No on page 1, 16 Yes on page 2
    objects << "<< /FT /Btn /T (married) /V /Off /Kids [14 0 R 15 0 R 16 0 R] >>";
    objects << "<< /Type /Annot /Subtype /Widget /Parent 13 0 R /Rect [100 500 120 520]" + boxes + " /AP << /N << /Yes 17 0 R /Off 18 0 R >> >> >>";
    objects << "<< /Type /Annot /Subtype /Widget /Parent 13 0 R /Rect [200 500 220 520]" + boxes + " /AP << /N << /No 17 0 R /Off 18 0 R >> >> >>";
    objects << "<< /Type /Annot /Subtype /Widget /Parent 13 0 R /Rect [100 500 120 520]" + boxes + " /AP << /N << /Yes 17 0 R /Off 18 0 R >> >> >>";
    objects << paneroPdfStream("<< /Type /XObject /Subtype /Form /BBox [0 0 20 20]", "0 0 0 rg 3 3 14 14 re f");
    objects << paneroPdfStream("<< /Type /XObject /Subtype /Form /BBox [0 0 20 20]", "");
    return paneroPdfOf(objects);
}

/// One page of 600 x 800 with these further entries ("/TrimBox [100 100 500 600]").
inline QByteArray paneroOnePagePdf(const QByteArray &entries)
{
    return paneroPdfOf({"<< /Type /Catalog /Pages 2 0 R >>",
                        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
                        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 600 800] /Resources << >> /Contents 4 0 R " + entries + " >>",
                        paneroPdfStream("<<", "0.9 g 10 10 30 30 re f")});
}

/// One page with a signature field: signed (no real signature, but it says so), or waiting for one.
inline QByteArray paneroSignaturePdf(bool isSigned)
{
    return paneroPdfOf({"<< /Type /Catalog /Pages 2 0 R /AcroForm << /Fields [4 0 R 6 0 R] /SigFlags 3 /DA (/Helv 0 Tf 0 g)"
                        " /DR << /Font << /Helv << /Type /Font /Subtype /Type1 /BaseFont /Helvetica >> >> >> >> >>",
                        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
                        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 600 800] /Resources << >> /Annots [4 0 R 6 0 R] >>",
                        QByteArray("<< /Type /Annot /Subtype /Widget /FT /Sig /T (seal) /Rect [100 100 300 160] /F 4") + (isSigned ? " /V 5 0 R" : "") + " >>",
                        "<< /Type /Sig /Filter /Adobe.PPKLite /SubFilter /adbe.pkcs7.detached /ByteRange [0 100 200 300] /Contents <30820100> >>",
                        "<< /Type /Annot /Subtype /Widget /FT /Tx /T (remark) /Rect [100 700 300 720] /DA (/Helv 12 Tf 0 g) /F 4 >>"});
}

#endif // PANEROFIXTUREFORM_H
