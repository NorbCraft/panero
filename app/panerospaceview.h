/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSPACEVIEW_H
#define PANEROSPACEVIEW_H

#include "DiskUsage/panerospace.h"
#include "panerotoollist.h"

#include <QFutureWatcher>
#include <QHash>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <atomic>
#include <memory>

class KrPanel;
class ListPanel;
class PanelManager;
class PaneroSpaceMap;
class QButtonGroup;
class QLabel;
class QPushButton;
class QStackedWidget;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * What takes space (FM-6, TOOLS-SPEC §5.6) over the other panel, as Quick
 * View and Duplicates: a folder's subfolders and files, the largest first,
 * with bars; Enter goes into a folder, Backspace back out. The radial map of
 * Krusader's Disk Usage is the second view of the same folder. Counting runs
 * in a worker with an Activity row; cloud and network folders, other drives
 * and the system's virtual folders are not counted unless asked (Enter on
 * their row). "Move to Trash" asks once and comes with Undo.
 */
class PaneroSpaceView : public QWidget, public PaneroToolList
{
    Q_OBJECT
public:
    explicit PaneroSpaceView(QWidget *parent = nullptr);
    ~PaneroSpaceView() override;

    /// Counts @p folder (a local folder) and shows it.
    void start(const QString &folder);
    /// Stops counting (the Activity row's cancel, Stop).
    void stop();
    /// Closed: stops counting and frees the counted tree.
    void reset();
    bool counting() const;
    /// The selected rows that can go to the Trash (counted ones), and their size.
    QStringList selectedPaths(quint64 *bytes = nullptr) const;
    /// Files moved away or deleted (the Trash job ended): they leave the tree.
    void removeGone(const QStringList &paths);
    void focusList();
    /// @p path as the view shows it: "Projects/src/a.iso" below the counted folder.
    QString shownPath(const QString &path) const;

    static void trace(const QString &message);

Q_SIGNALS:
    void closeRequested();
    void revealRequested(const QString &path);
    void trashRequested();
    /// Tab or Backtab in the list or the map: back to the files.
    void focusBackRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void trashFromKey() override;
    void fileKeyRefused() override;

private:
    struct Shared {
        QMutex mutex;
        PaneroSpace::Progress progress;
    };

    /// Counts @p folder in a worker: the whole view (@p target null) or a
    /// folder that was not counted (@p target, its place in the tree).
    void run(const QString &folder, Directory *target);
    void finished(const PaneroSpace::Result &result);
    void showProgress();
    void clearTree();
    /// Shows @p dir (list and map), the cursor on @p select.
    void enter(Directory *dir, const File *select = nullptr);
    void up();
    void fill(const File *select = nullptr);
    void fillMap();
    /// Enter, double click: into a folder, count a folder not counted, show a file.
    void activate(QTreeWidgetItem *item);
    void countLater(Directory *dir);
    void showMap(bool map);
    void showContextMenu(QTreeWidgetItem *item, const QPoint &globalPos);
    void updateSummary();
    void updateSelection();
    void showHint(const QString &text);
    /// The page without a list: @p heading and @p text.
    void showMessage(const QString &text, const QString &heading = QString());
    void traceRows() const;
    void traceButtons() const;

    File *fileAt(QTreeWidgetItem *item) const;
    QList<File *> selectedFiles() const;
    /// The tree's file at @p path, or null.
    File *find(const QString &path) const;
    /// @p file below the counted folder ("src/a.iso"; "." for the folder itself).
    QString relative(const File *file) const;
    PaneroSpace::Skip skipOf(const File *file) const;
    /// Forgets the folders not counted at or below @p file (before it leaves the tree).
    void forgetSkipped(const File *file);

    QLabel *m_scope = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_stop = nullptr;
    QPushButton *m_again = nullptr;
    QWidget *m_nav = nullptr;
    QToolButton *m_up = nullptr;
    QLabel *m_where = nullptr;
    QPushButton *m_listButton = nullptr;
    QPushButton *m_mapButton = nullptr;
    QStackedWidget *m_stack = nullptr;
    QTreeWidget *m_list = nullptr;
    PaneroSpaceMap *m_map = nullptr;
    QLabel *m_message = nullptr;
    QWidget *m_footer = nullptr;
    QLabel *m_selected = nullptr;
    QPushButton *m_show = nullptr;
    QPushButton *m_trash = nullptr;

    QString m_rootPath;
    Directory *m_root = nullptr; ///< owned
    Directory *m_current = nullptr;
    QHash<const File *, PaneroSpace::Skip> m_skipped;
    QStringList m_unreadable;
    qint64 m_files = 0;
    bool m_stopped = false;
    bool m_mapShown = false;
    QString m_hint; ///< shown in the footer for a moment
    QTimer m_hintTimer;

    QFutureWatcher<PaneroSpace::Result> *m_watcher = nullptr;
    Directory *m_target = nullptr; ///< the folder counted on request, while it is counted
    QString m_countName;
    std::shared_ptr<std::atomic<bool>> m_stopFlag;
    std::shared_ptr<Shared> m_shared;
    QTimer m_progressTimer;
    QString m_activityKey;
    int m_generation = 0;
};

/**
 * Opens What Takes Space over the inactive panel for the active one's folder
 * (or its one marked folder) and moves files to the Trash with the panel's
 * job (Undo). One tool covers a panel at a time: Quick View and Duplicates
 * close first.
 */
class PaneroSpaceController : public QObject
{
    Q_OBJECT
public:
    static void setup(QObject *parent);
    static PaneroSpaceController *instance();

    /// Tools › What Takes Space: the marked folder, else @p panel's folder.
    static void openFor(KrPanel *panel);
    /// @p folder: asks first when it is a cloud or network folder.
    static void ask(const QString &folder);

    bool isOpen() const;
    void open(const QString &folder);
    void close();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    explicit PaneroSpaceController(QObject *parent);
    ~PaneroSpaceController() override;
    ListPanel *sourcePanel() const;
    void trash();
    void focusSource();

    QPointer<PanelManager> m_source;
    QPointer<PanelManager> m_host;
    QPointer<PaneroSpaceView> m_view;
    QList<QMetaObject::Connection> m_connections;
};

#endif // PANEROSPACEVIEW_H
