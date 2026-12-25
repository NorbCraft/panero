/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERORECENT_H
#define PANERORECENT_H

#include "FileSystem/panerorecentlist.h"

#include <QDateTime>
#include <QFutureWatcher>
#include <QObject>
#include <QSet>
#include <QTimer>

class QFileSystemWatcher;

/**
 * The sidebar's Recent section (FM-4, TOOLS-SPEC §5.4): the 8 newest
 * folders and files, from Panero's own history (folders the active panel
 * showed, files opened from a panel; kept in panerorc, [Panero Recent])
 * and the desktop's recently used files (`recently-used.xbel`, read only:
 * Panero never writes it).
 *
 * The desktop's file is parsed again only when it changed; the merge and
 * the check that the items still exist run in a worker (cloud and network
 * paths are never touched: they stay in the list unchecked). "Clear"
 * forgets Panero's history and hides what the desktop listed until then;
 * "Remove from Recent" hides one item.
 */
class PaneroRecent : public QObject
{
    Q_OBJECT
public:
    static PaneroRecent *self();

    /// Items shown at most.
    static constexpr int Count = 8;

    /// A folder the active panel showed.
    void noteFolder(const QUrl &url);
    /// A file opened from a panel.
    void noteFile(const QUrl &url);
    /// Folders that are never listed (Home and the pinned folders: the sidebar shows them already).
    void setExcluded(const QSet<QString> &urls);

    /// The list as last computed, newest first.
    QList<PaneroRecentList::Item> items() const { return m_items; }
    /// Reads and checks again (soon, in a worker); changed() follows.
    void refresh();
    void remove(const QUrl &url);
    void clear();

    /// "Panero Appearance"/"Show Recent" (default true). Hidden, nothing is recorded and
    /// what was recorded is forgotten.
    static bool shown();
    static void setShown(bool on);

signals:
    void changed();

private:
    PaneroRecent();
    void note(const QUrl &url, bool folder);
    void start();
    void forget();
    void save() const;
    void watchDesktopList();

    struct Result {
        QList<PaneroRecentList::Item> items;
        QList<PaneroRecentList::Item> desktop; ///< the parsed desktop list (cached)
        QDateTime desktopTime;                 ///< its file's time when parsed
    };
    QList<PaneroRecentList::Item> m_own;
    QList<PaneroRecentList::Item> m_items;
    QList<PaneroRecentList::Item> m_desktop;
    QDateTime m_desktopTime;
    QSet<QString> m_hidden;
    QSet<QString> m_excluded;
    QDateTime m_clearedAt;
    QFutureWatcher<Result> m_worker;
    QTimer m_soon;
    bool m_again = false;
    QFileSystemWatcher *m_watcher = nullptr;
};

#endif // PANERORECENT_H
