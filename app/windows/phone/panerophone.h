/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPHONE_H
#define PANEROPHONE_H

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QVector>

#include <functional>

/// Something on a phone: a storage, a folder or a file.
struct PaneroPhoneEntry {
    QString id; ///< the phone's own name for it
    QString name;
    bool folder = false;
    qint64 size = 0;
    QDateTime modified;
    qint64 capacity = -1; ///< storages: bytes in all, bytes free
    qint64 free = -1;
};

/**
 * A phone or camera that hands out its files one by one (MTP, PTP), with its own ids
 * instead of paths. On Windows PaneroPhoneWpd, in the tests one in memory;
 * PaneroPhoneTree makes paths of it.
 */
class PaneroPhone
{
public:
    enum class Result {
        Done,
        Cancelled,
        Gone, ///< it was unplugged, or answers no more
        Locked, ///< it shows no storage: it is locked, or only charges
        NotFound,
        Exists,
        Denied,
        Full,
        Unsupported, ///< this phone cannot do it (a camera takes no files, a folder has another storage)
        Failed,
    };
    /// Gets a few entries at a time; false: enough.
    using Found = std::function<bool(const QVector<PaneroPhoneEntry> &entries)>;
    /// Gets a piece of a file; false: stop.
    using Take = std::function<bool(const QByteArray &piece)>;
    /// Gives the next piece of a file, empty at its end; false: stop.
    using Next = std::function<bool(QByteArray *piece)>;

    virtual ~PaneroPhone() = default;

    /// What is in the folder with the id @p folder; empty: the phone's storages.
    virtual Result list(const QString &folder, const Found &found) = 0;
    virtual Result facts(const QString &id, PaneroPhoneEntry *entry) = 0;
    virtual Result read(const QString &id, const Take &take) = 0;
    /// @p size bytes from @p next as a new file; @p id gets its id, also when it was cut off.
    virtual Result write(const QString &folder, const QString &name, qint64 size, const QDateTime &modified, const Next &next, QString *id) = 0;
    virtual Result makeFolder(const QString &folder, const QString &name, QString *id) = 0;
    /// A file, or a folder that is empty.
    virtual Result remove(const QString &id) = 0;
    virtual Result rename(const QString &id, const QString &name) = 0;
};

#endif // PANEROPHONE_H
