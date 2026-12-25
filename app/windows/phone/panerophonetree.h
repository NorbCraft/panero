/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPHONETREE_H
#define PANEROPHONETREE_H

#include "panerophone.h"

#include <QElapsedTimer>
#include <QHash>
#include <QStringList>

#include <memory>

/**
 * The files of a phone by their paths ("/Internal storage/DCIM/Camera/a.jpg"). A phone answers
 * slowly and one question at a time, so what a folder held is remembered for a moment: copying
 * a hundred photos asks for the folder once and not a hundred times.
 */
class PaneroPhoneTree
{
public:
    using Result = PaneroPhone::Result;
    /// How long a folder's list is believed when a name is not in it.
    static constexpr int BelievedMs = 20000;

    explicit PaneroPhoneTree(std::unique_ptr<PaneroPhone> phone);

    /// @p path empty or "/": the phone itself, a folder without an id.
    Result find(const QString &path, PaneroPhoneEntry *entry);
    /// Always asks the phone. Names are unique: a second "a.jpg" is "a (2).jpg".
    Result list(const QString &path, const PaneroPhone::Found &found);
    Result read(const QString &path, const PaneroPhone::Take &take);
    /**
     * A new file of @p size bytes. With @p overwrite an older one of the name makes room: it
     * gets another name until the new one is complete, and has its own back when that fails.
     * What was cut off is taken away.
     */
    Result write(const QString &path, qint64 size, const QDateTime &modified, bool overwrite, const PaneroPhone::Next &next);
    Result makeFolder(const QString &path);
    /// A file, or a folder that is empty.
    Result remove(const QString &path);
    /// In its folder; into another one: Unsupported (it is copied then).
    Result rename(const QString &from, const QString &to, bool overwrite);
    /// The storage that @p path is on.
    Result storage(const QString &path, PaneroPhoneEntry *entry);

private:
    struct Folder {
        QHash<QString, PaneroPhoneEntry> entries;
        QElapsedTimer read;
    };
    static QStringList parts(const QString &path);
    static QString joined(const QStringList &parts);
    Result readFolder(const QStringList &parts, const PaneroPhone::Found &found = PaneroPhone::Found());
    Result findParts(const QStringList &parts, PaneroPhoneEntry *entry);
    /// The folder that @p parts is in, and nothing at the top, where only storages are.
    Result parentOf(const QStringList &parts, PaneroPhoneEntry *folder);
    void remember(const QStringList &parts, const PaneroPhoneEntry &entry);
    void forget(const QStringList &parts);

    std::unique_ptr<PaneroPhone> m_phone;
    QHash<QString, Folder> m_folders; ///< by path
};

#endif // PANEROPHONETREE_H
