/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROACTIVITYWINDOW_H
#define PANEROACTIVITYWINDOW_H

#include <QDateTime>
#include <QFrame>
#include <QIcon>
#include <QList>
#include <QString>

class QButtonGroup;
class QLabel;
class QListWidget;
class QTreeWidget;
class QVBoxLayout;

/// One finished operation in the Activity history (D-046 C1/D1).
struct PaneroActivityEntry {
    enum Action { Trashed, Deleted, Copied, Moved, Renamed, Extracted, Downloaded, Uploaded };
    Action action = Copied;
    QString name;    ///< the item ("IMG_2041.jpg", "3 items")
    QString where;   ///< the folder or drive it happened in, as the user knows it
    QString source;  ///< "files", or a cloud drive's id
    QDateTime when;
    QString undo;    ///< the button: "Undo", "Show" or empty
    bool folder = false;
};

/// One running transfer (copy, move, cloud upload or download).
struct PaneroActivityTransfer {
    QString name;
    QString source; ///< "files", or a cloud drive's id
    QString detail; ///< "to Projects", "to OneDrive"
    bool upload = false;
    qint64 done = 0;
    qint64 total = 0;
};

/// A place that has a status: Files, or one connected cloud drive.
struct PaneroActivitySource {
    enum State { UpToDate, Syncing, Paused, Offline, Error };
    QString id;      ///< "files", or the cloud drive's id
    QString label;   ///< "Files", "OneDrive", "Google Drive"
    QIcon icon;
    State state = UpToDate;
    QString status;  ///< "Up to date", "Syncing 3 files"
    QString detail;  ///< "Last synced 14:02", "2 operations running"
};

/// What the Activity shows: sources, transfers and the history.
struct PaneroActivityData {
    QList<PaneroActivitySource> sources;
    QList<PaneroActivityTransfer> transfers;
    QList<PaneroActivityEntry> history;
    /// Sample data for the B5 prototypes (no real history is recorded yet).
    static PaneroActivityData sample();
};

/**
 * B5 Activity prototypes (D-046 C1/D1, D-047). Design "a": a flyout under the
 * toolbar's Activity button (as OneDrive's on Windows); design "b": a window with
 * the sources on the left, status, queue and history on the right.
 */
class PaneroActivityView : public QFrame
{
    Q_OBJECT
public:
    PaneroActivityView(const QString &design, const PaneroActivityData &data, QWidget *parent);
    /// The design chosen by PANERO_ACTIVITY ("a" or "b"); empty: the jobs menu as before.
    static QString design();
    /// Shows the prototype for @p anchor (the toolbar button) or centred on @p window.
    static void showPrototype(QWidget *anchor, QWidget *window);

private:
    void buildFlyout();
    void buildWindow();
    void showSource(const QString &id);
    QWidget *statusCard(const PaneroActivitySource &source, bool large);
    QWidget *transferRow(const PaneroActivityTransfer &transfer);
    QWidget *historyRow(const PaneroActivityEntry &entry);
    QList<PaneroActivitySource> visibleSources(const QString &id) const;

    QString m_design;
    PaneroActivityData m_data;
    QVBoxLayout *m_content = nullptr; ///< the part that changes with the tab or source
    QButtonGroup *m_tabs = nullptr;
    QListWidget *m_sourceList = nullptr;
};

#endif // PANEROACTIVITYWINDOW_H
