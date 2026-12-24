/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERONEWFILES_H
#define PANERONEWFILES_H

#include "panerosafewriter.h"

#include <QHash>
#include <QStringList>
#include <QUrl>
#include <QVector>

#include <functional>

class QObject;

/**
 * Putting finished files in their places (tool kit; D-061 W2, D-072). A tool first writes each
 * file under a hidden name next to its place (stagedName()) and checks it. place() then flushes
 * them to the disk, moves the files they replace to the Trash and gives each its name in one step,
 * never over a file that is there. When any of this fails, nothing new stays behind and what was
 * replaced comes back out of the Trash. So a failed or cancelled save changes nothing.
 * Photos (Save a Copy, Print, Photo Sheet), PDF (new files) and Player (frame, clip) use it.
 */
namespace PaneroNewFiles
{
/// The name is taken: by a file, a folder or a link that leads nowhere.
bool taken(const QString &path);

struct File {
    QString staged; ///< the finished file under its hidden name; place() removes it when it fails
    QString target;
};

struct Placed {
    QVector<PaneroSafeWriter::Original> files; ///< as they were put in place, in order
    QHash<QString, QUrl> replaced; ///< the files they replaced, and their items in the Trash
    QString error;
    QStringList paths() const;
};

/// A free hidden name in @p folder: ".panero-<word>-XXXXXXXX.<suffix>". Creates no file.
QString stagedName(const QString &folder, const QString &word, const QString &suffix);

/// @p keepExisting: a file of the same name stays, the new one gets a free name ("name (2).jpg").
/// Otherwise the ones of @p replace (the user agreed) go to the Trash; any other file in the way is
/// an error. Returns at once; everything is carried through even when @p context goes away, only
/// @p done is then not called.
void place(const QVector<File> &files, bool keepExisting, const QStringList &replace, QObject *context, const std::function<void(const Placed &)> &done);

/// Undo: the new files go to the Trash, the replaced ones come back. A file that was changed since
/// stays, and the error says so.
void takeBack(const Placed &placed, const std::function<void(const QString &error)> &done);
}

#endif // PANERONEWFILES_H
