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
 * The Activity (D-046 C1/D1, D-048 A1 = both): a flyout under the toolbar's
 * Activity button, as OneDrive's on Windows, with tabs All · Files · one per
 * cloud drive, the status, what is running and the latest history; and a window
 * ("Open in a Window") with the places on the left and the whole history, with
 * search. Both show PaneroActivity and follow it while open.
 */
class PaneroActivityView : public QFrame
{
    Q_OBJECT
public:
    enum Design { Flyout, Window };

    /// Opens the flyout under @p anchor (the toolbar button), or closes it when open.
    static void toggleFlyout(QWidget *anchor);
    /// Opens the flyout; nothing when it is open. @p forNewJob: opened by itself for a
    /// copy or move that started; it then closes by itself shortly after everything is
    /// done, unless the mouse or the keyboard was used in it (dev.4, owner).
    static void showFlyout(QWidget *anchor, bool forNewJob = false);
    static bool isFlyoutVisible();
    /// Opens (or raises) the window, showing @p source ("" = all).
    static void showWindow(QWidget *parent, const QString &source = QString());
    /// The job manager's actions offered in the views: Undo, "Run Copy and Move One at
    /// a Time" and Pause All / Resume All.
    static void setJobActions(QAction *undo, QAction *queueMode, QAction *pauseAll);

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool event(QEvent *event) override;

private:
    PaneroActivityView(Design design, QWidget *parent);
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
    QString m_source;          ///< the shown tab or place; "" = all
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
