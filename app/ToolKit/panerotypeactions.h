/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTYPEACTIONS_H
#define PANEROTYPEACTIONS_H

#include <QList>
#include <QString>
#include <QStringList>

/**
 * Actions for the file type (FM-1, TOOLS-SPEC §5.1): the file manager's
 * context menu has a section named after the type, and Quick View's footer
 * and the tools offer the same actions. This says which actions a type has
 * in this build; each surface runs them (the file manager through
 * ListPanelFunc::typeAction()).
 */
namespace PaneroTypeActions
{
/// Archive is never returned by typeOf()/typeOfName(): which archives Panero
/// can extract depends on the installed programs (KrArcHandler::arcSupported()),
/// so the caller decides.
/// Text: plain text, code, configuration files and Markdown (every type that
/// is a kind of text/plain, Phase 31).
enum class Type { None, Photos, Pdf, Video, Audio, Archive, Text };

struct Action {
    QString id; ///< "open-photos", "rotate-left", "print" …
    QString text;
    QString icon; ///< a freedesktop icon name (Panero Line has most)
};

/// The type of a file from its MIME type; @p photo: Photos can show it
/// (PaneroImageViewer::supportsPath), which decides for images.
Type typeOf(const QString &mimeType, bool photo);
/// The type of a file from its name only (no file is read: slow paths stay
/// untouched); @p photo as for typeOf().
Type typeOfName(const QString &fileName, bool photo);
/// The context menu section's title ("Photos", "PDF" …).
QString sectionTitle(Type type);
/// The actions for @p count files of @p type, in the specification's
/// order, that this build has; @p tools are the installed tool plugins
/// (PaneroTools::available()).
QList<Action> actions(Type type, int count, const QStringList &tools);
}

#endif // PANEROTYPEACTIONS_H
