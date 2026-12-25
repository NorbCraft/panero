/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTEXTWRITER_H
#define PANEROTEXTWRITER_H

#include "../ToolKit/panerosafewriter.h"

#include <QByteArray>
#include <QString>

/**
 * How Panero Text writes a file (D-071; review 3-1): KTextEditor cuts the file off and
 * writes into it, so a full disk destroyed it. Here the text becomes the same bytes in
 * memory, and those go through the tool kit's safe writer: a new file next to the old
 * one, flushed, then renamed over it. No widgets and no editor in here; write() runs on
 * a worker, as the drive may be slow.
 */
namespace PaneroTextWriter
{
struct Format {
    QByteArray encoding; ///< "UTF-8"
    bool byteOrderMark = false;
    QByteArray lineEnd = QByteArrayLiteral("\n"); ///< "\n", "\r\n" or "\r"
    QString mimeType; ///< the file's type: a compressed text stays compressed
};

/// Whether every character of @p text exists in @p encoding.
bool canEncode(const QString &text, const QByteArray &encoding);
/// The bytes KTextEditor would write for @p text (its lines end in "\n").
/// @p ok: false when the encoding or the compression is not known here.
QByteArray encode(const QString &text, const Format &format, bool *ok);

struct Written {
    enum Outcome {
        Done,
        Changed, ///< another program changed the file since @c original was taken
        Failed, ///< error says why; the file is as it was
        Damaged, ///< error says why; the file had to be written in place and could not be put back
        Stopped, ///< the user did not allow it (writeAsAdministrator()); the file is as it was
    };
    Outcome outcome = Done;
    QString error;
    PaneroSafeWriter::Original now; ///< the file as it is after writing
};
/// Puts @p bytes in the place of the file. A file whose owner or links a new file would
/// lose, or in a folder that takes no new files, is written in place: its content from
/// before comes back when that fails.
Written replace(const QByteArray &bytes, const PaneroSafeWriter::Original &original);
/// Writes a new file; @p path must not exist.
Written create(const QByteArray &bytes, const QString &path);
#ifdef Q_OS_WIN
/// The same as replace(), or with @p path as create(), for a file that only an administrator
/// may change: Windows asks and writes it (PaneroAdminFiles). @p window gets the question.
Written writeAsAdministrator(const QByteArray &bytes, const PaneroSafeWriter::Original &original, const QString &path, quintptr window);
#endif

/// The line ends in a file's bytes. The editor has one kind for the whole file, so a
/// file with several kinds changes when it is saved.
struct LineEnds {
    bool lf = false; ///< LF
    bool crlf = false; ///< CR LF
    bool cr = false; ///< CR
    bool separator = false; ///< U+2028, which the editor takes for a line end too
    bool mixed() const
    {
        return int(lf) + int(crlf) + int(cr) + int(separator) > 1 || separator;
    }
};
LineEnds lineEnds(const QByteArray &bytes);
/// The text is UTF-16 or UTF-32, by its first bytes: NUL bytes are normal in it.
bool isWide(const QByteArray &head);
}

#endif // PANEROTEXTWRITER_H
