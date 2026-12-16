/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERODESKTOPINDEX_H
#define PANERODESKTOPINDEX_H

#include <QSet>
#include <QString>
#include <QStringList>

/**
 * The desktop's index of documents for the search inside documents (FM-2,
 * D-057 S1): GNOME's LocalSearch (Tracker 3) over D-Bus. It indexes the text
 * of the documents in the user's folders (Desktop, Documents, Downloads,
 * Music, Pictures, Videos, by default); elsewhere the search reads the files
 * itself. Called in a worker (the calls block). Baloo (KDE) is not asked
 * yet (TOOLS-SPEC: only after asking).
 */
namespace PaneroDesktopIndex
{
/// The service's bus name, when it is running or can be started; empty otherwise.
QString service();

/// The folders of @p roots the index answers for: each root inside one of the
/// indexed folders, or each indexed folder inside a root, when the index knows
/// that folder.
QStringList coveredFolders(const QStringList &roots);

/// The local files below @p folders whose text (or name) holds every one of
/// @p words. @p ok is false when the index could not answer (then the search
/// reads the files itself).
QSet<QString> documents(const QStringList &folders, const QStringList &words, bool *ok);

/// The rows of a Tracker 3 cursor as the D-Bus endpoint writes it to the pipe
/// (for the test): every row's values as text.
QList<QStringList> parseCursor(const QByteArray &data, int columns, bool *ok);
}

#endif // PANERODESKTOPINDEX_H
