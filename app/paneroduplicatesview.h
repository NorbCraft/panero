/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERODUPLICATESVIEW_H
#define PANERODUPLICATESVIEW_H

#include "FileSystem/paneroduplicates.h"
#include "panerotoollist.h"

#include <QFutureWatcher>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QWidget>

#include <atomic>
#include <memory>

class KActionCollection;
class KrPanel;
class ListPanel;
class PanelManager;
class QLabel;
class QPushButton;
class QStackedWidget;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * Duplicates (FM-3, TOOLS-SPEC §5.3) over the other panel, as Quick View: the
 * groups of files with the same content, the largest saving first. Nothing is
 * marked at first; the keep rules (newest, oldest, shortest path, in a folder)
 * mark all but one file of every group, and a group always keeps one unmarked
 * file. "Move Marked to Trash" asks once and comes with Undo. The search runs
 * in a worker with an Activity row; cloud and network folders are never read.
 */
class PaneroDuplicatesView : public QWidget, public PaneroToolList
{
    Q_OBJECT
public:
    explicit PaneroDuplicatesView(QWidget *parent = nullptr);
    ~PaneroDuplicatesView() override;

    /// Looks for duplicates in @p roots; @p scope names them in the header
    /// ("in Projects and its subfolders").
    void start(const QStringList &roots, bool recursive, const QString &scope);
    /// Stops the search (the Activity row's cancel, Stop, closing).
    void stop();
    bool searching() const;
    /// The marked files that may go: unchanged since the search, and one unchanged
    /// copy of their group stays. @p leftOut: marked files that changed.
    QStringList markedToTrash(QStringList *leftOut) const;
    /// Files moved away or deleted (the Trash job ended): they leave their groups.
    void removeGone();
    void focusList();
    /// @p path as the list shows it: "Dupes/sub/a.bin" below a searched folder, else "~/…".
    QString shownPath(const QString &path) const;

    static void trace(const QString &message);

Q_SIGNALS:
    void closeRequested();
    void revealRequested(const QString &path);
    void trashRequested();
    /// Tab or Backtab in the list: back to the files.
    void focusBackRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void trashFromKey() override;
    void fileKeyRefused() override;

private:
    enum class Rule { Newest, Oldest, Shortest, Folder };
    struct Shared {
        QMutex mutex;
        PaneroDuplicates::Progress progress;
    };

    void finished(const PaneroDuplicates::Result &result);
    void showProgress();
    void fill();
    /// The tree's check boxes follow m_marks (after a rule).
    void syncChecks();
    void applyRule(Rule rule, const QString &folder = QString());
    void fillFolderMenu();
    void itemChanged(QTreeWidgetItem *item);
    void marksChanged();
    void updateSummary();
    /// The page without a list: @p heading (default "No duplicates" when there are none) and @p text.
    void showMessage(const QString &text, const QString &heading = QString());
    void traceRows() const;
    void traceButtons() const;
    QString shownFolder(const QString &folder) const;
    /// @p path below the first root that holds it ("sub/a.bin"), for the traces.
    QString relative(const QString &path) const;

    QLabel *m_scope = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_again = nullptr;
    QPushButton *m_stop = nullptr;
    QWidget *m_rules = nullptr;
    QPushButton *m_newest = nullptr;
    QPushButton *m_oldest = nullptr;
    QPushButton *m_shortest = nullptr;
    QPushButton *m_inFolder = nullptr;
    QPushButton *m_unmark = nullptr;
    QStackedWidget *m_stack = nullptr;
    QTreeWidget *m_tree = nullptr;
    QLabel *m_message = nullptr;
    QWidget *m_footer = nullptr;
    QLabel *m_marked = nullptr;
    QPushButton *m_trash = nullptr;

    QStringList m_roots;
    bool m_recursive = true;
    QString m_scopeText;
    QList<PaneroDuplicates::Group> m_groups;
    QSet<QString> m_marks;
    qint64 m_files = 0;
    int m_unreadable = 0;
    int m_skipped = 0;
    QString m_hint; ///< shown in the footer for a moment ("one copy stays")
    QTimer m_hintTimer;

    QFutureWatcher<PaneroDuplicates::Result> *m_watcher = nullptr;
    std::shared_ptr<std::atomic<bool>> m_stopFlag;
    std::shared_ptr<std::atomic<int>> m_skippedCount;
    std::shared_ptr<Shared> m_shared;
    QTimer m_progressTimer;
    QString m_activityKey;
    int m_generation = 0;
};

/**
 * Opens Duplicates over the inactive panel for the active one, asks for the
 * scope first, and moves the marked files to the Trash with the panel's job
 * (Undo). One tool covers a panel at a time: Quick View closes first.
 */
class PaneroDuplicatesController : public QObject
{
    Q_OBJECT
public:
    /// Creates the "panero find duplicates" action (Tools menu).
    static void setupActions(KActionCollection *collection, QObject *parent);
    static PaneroDuplicatesController *instance();

    /// "Find duplicates in …" with Include subfolders, then the search.
    /// @p folders: local folders (the marked ones, or the panel's folder).
    static void ask(KrPanel *panel, const QStringList &folders);
    /// True when @p folder can be searched: local, not a cloud or network folder.
    static bool canSearch(const QString &folder);

    bool isOpen() const;
    void open(const QStringList &roots, bool recursive);
    void close();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    explicit PaneroDuplicatesController(QObject *parent);
    ~PaneroDuplicatesController() override;
    ListPanel *sourcePanel() const;
    void trash();
    void focusSource();

    QPointer<PanelManager> m_source;
    QPointer<PanelManager> m_host;
    QPointer<PaneroDuplicatesView> m_view;
    QList<QMetaObject::Connection> m_connections;
};

#endif // PANERODUPLICATESVIEW_H
