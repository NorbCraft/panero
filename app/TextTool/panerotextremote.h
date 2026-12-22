/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTEXTREMOTE_H
#define PANEROTEXTREMOTE_H

#include <QDateTime>
#include <QObject>
#include <QTemporaryDir>
#include <QUrl>

#include <functional>
#include <memory>

/**
 * A file on a server or a phone, for Panero Text (D-069): a working copy in Panero's
 * data folder (only the user can read it) that the editor opens and saves, sent back to
 * its place after each save. The copy goes when the tab closes. KIO jobs; the answers
 * come on the GUI thread, never after this object is gone.
 */
class PaneroTextRemote : public QObject
{
    Q_OBJECT
public:
    PaneroTextRemote(const QUrl &url, QObject *parent);

    /// An address of a file that is not on this computer ("sftp://…", "mtp:/…").
    static bool isRemote(const QString &address);

    QUrl url() const
    {
        return m_url;
    }
    /// The working copy, once fetched.
    QString path() const;
    qint64 size() const
    {
        return m_size;
    }
    QDateTime changed() const
    {
        return m_changed;
    }

    enum class Fetched { Ok, Failed, Large };
    /// Fetches the file; more than @p limit bytes: Large, and nothing is fetched (-1: any size).
    void fetch(qint64 limit, const std::function<void(Fetched, const QString &error)> &done);
    /// The file in its place was changed by someone else since it was fetched or sent.
    void changedMeanwhile(const std::function<void(bool)> &done);
    /// Sends the working copy to its place.
    void send(const std::function<void(const QString &error)> &done);

    /// Undo: @p trashed (the version from before, in the Trash) comes back to @p url;
    /// the version there now goes to the Trash first.
    static void restore(const QUrl &trashed, const QUrl &url, const std::function<void(const QString &error)> &done);

private:
    void remember(const std::function<void()> &then);

    QUrl m_url;
    std::unique_ptr<QTemporaryDir> m_folder;
    qint64 m_size = -1;
    QDateTime m_changed;
};

#endif // PANEROTEXTREMOTE_H
