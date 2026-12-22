/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROACTIVITYWINDOW_H
#define PANEROACTIVITYWINDOW_H

#include "paneroactivity.h"

#include <QFrame>
#include <QHash>
#include <QPointer>

class QAction;
class QBoxLayout;
class QButtonGroup;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QScrollArea;
class QToolButton;
class QTimer;
class QTreeWidget;
class QVBoxLayout;
class PaneroActivityTransferRow;

/**
 * The Activity (D-046 C1/D1, D-048 A1 = both, D-064): a flyout under a toolbar
 * button, as OneDrive's on Windows, with the status, what is running and the
 * latest history: the Activity button's for the file operations, the Cloud
 * button's for the cloud drives (tabs All · one per drive when there are
 * several); and a window ("Open in a Window") with the places on the left
 * (All activity, Files, the cloud drives) and the whole history, with search.
 * Both show PaneroActivity and follow it while open.
 */
class PaneroActivityView : public QFrame
{
    Q_OBJECT
public:
    enum Design { Flyout, Window };
    /// What a flyout shows: the file operations (Activity button) or the cloud drives (Cloud button).
    enum class Scope { Files, Cloud };

    /// Opens the flyout of @p scope under @p anchor (the toolbar button), or closes it when open.
    static void toggleFlyout(QWidget *anchor, Scope scope = Scope::Files);
    /// Opens the flyout; nothing when it is open. @p forNewJob: opened by itself for a
    /// copy or move that started; it then closes by itself shortly after everything is
    /// done, unless the mouse or the keyboard was used in it (dev.4, owner).
    static void showFlyout(QWidget *anchor, bool forNewJob = false, Scope scope = Scope::Files);
    static bool isFlyoutVisible();
    static bool isFlyoutVisible(Scope scope);
    /// Opens (or raises) the window, showing @p source ("" = all).
    static void showWindow(QWidget *parent, const QString &source = QString());
    /// The job manager's actions offered in the views: Undo, "Run Copy and Move One at
    /// a Time" and Pause All / Resume All.
    static void setJobActions(QAction *undo, QAction *queueMode, QAction *pauseAll);
    /// A coloured disc with a white sign for a place's state (check, arrows, pause,
    /// cross, "!"): the places in the Activity and the Cloud button use the same.
    static QPixmap stateBadge(PaneroActivitySource::State state, int size, qreal dpr);

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool event(QEvent *event) override;

private:
    PaneroActivityView(Design design, Scope scope, QWidget *parent);
    void buildFlyout();
    void buildInterrupted(QBoxLayout *outer);
    bool fileJobsRunning() const;
    void scheduleCloseWhenDone();
    void buildWindow();
    void refresh();
    void selectSource(const QString &id);
    void rebuildPlaces(const QList<PaneroActivitySource> &sources);
    void updateStatus(const PaneroActivitySource &source);
    void updateTransfers(const QList<PaneroActivityTransfer> &transfers);
    void rebuildHistory();
    QWidget *historyRow(const PaneroActivityEntry &entry);
    void trace();

    Design m_design;
    Scope m_scope = Scope::Files; ///< the flyout's; the window shows everything
    QString m_source;          ///< the shown tab or place; "" = all, "cloud" = all cloud drives
    QStringList m_placeIds;    ///< the tabs / places as built
    QStringList m_placeLabels;
    int m_shownRevision = -1;
    QString m_shownFilter;
    QString m_traced; ///< the last trace line (PANERO_UI_TRACE)
    bool m_closeWhenDone = false; ///< flyout opened for a new job, not used since
    QTimer *m_closeTimer = nullptr;

    QHBoxLayout *m_tabsRow = nullptr;
    QButtonGroup *m_tabs = nullptr;
    QListWidget *m_places = nullptr;
    QLabel *m_statusIcon = nullptr;
    QLabel *m_statusTitle = nullptr;
    QLabel *m_statusDetail = nullptr;
    QFrame *m_interrupted = nullptr;
    QLabel *m_interruptedText = nullptr;
    QPushButton *m_openFolder = nullptr;
    QLabel *m_runningTitle = nullptr;
    QVBoxLayout *m_running = nullptr;
    QHash<QString, PaneroActivityTransferRow *> m_rows;
    QVBoxLayout *m_historyBox = nullptr; ///< flyout
    QTreeWidget *m_historyTree = nullptr; ///< window
    QLineEdit *m_search = nullptr;
    QLabel *m_empty = nullptr;
    QPushButton *m_undo = nullptr;
    QPushButton *m_show = nullptr;
    QToolButton *m_pauseAll = nullptr;
};

#endif // PANEROACTIVITYWINDOW_H
