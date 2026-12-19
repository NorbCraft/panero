/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROJOBWINDOW_H
#define PANEROJOBWINDOW_H

#include <QDialog>
#include <QElapsedTimer>
#include <QPair>
#include <QPointer>
#include <QVector>
#include <QWidgetAction>

#include "paneroactivitylooks.h"


class KJob;
class KrJob;
class QLabel;
class QMenu;
class QProgressBar;
class QPushButton;
class QTimer;
class QToolButton;

/**
 * Progress window of one file operation (copy, move, delete, pack ...), D-022: as in
 * Krusader every job gets its own window, shown when the job runs longer than a moment:
 * what and where, a progress bar, amount done, speed, time left; Pause/Resume,
 * "Keep in Background" (also the window's close button and Esc) and Cancel. A window kept
 * in the background is reopened from the jobs button on the toolbar; when such a job
 * ends, a short notice appears (finishedInBackground()).
 */
class PaneroJobWindow : public QDialog
{
    Q_OBJECT
public:
    PaneroJobWindow(KrJob *job, QWidget *parent, bool background);

    /// "Copying 3 items to Documents", "Moving report.pdf to Archive", "Deleting 2 items"
    static QString summary(KrJob *job);
    /// The Activity's title of a job, with folder names as people say it: "Copying 3 items
    /// from Downloads to Documents" (summary() when the items come from several folders);
    /// @p paths gets the whole folders for the tooltip ("From: …", "To: …").
    static QString activityTitle(KrJob *job, QString *paths);
    /// "1:05" / "1:02:03"
    static QString formatDuration(qint64 seconds);
    /// Desktop notice (KNotification on Linux, a tray message on Windows)
    static void notify(const QString &title, const QString &text, bool failed);

    /// show and raise the window (jobs button menu)
    void showNow();
    bool keptInBackground() const { return m_background; }

Q_SIGNALS:
    void finishedInBackground(const QString &title, const QString &text, bool failed);

protected:
    void reject() override;
    void closeEvent(QCloseEvent *event) override;

private:
    void attach(KJob *job);
    void terminated();
    void keepInBackground();
    void togglePause();
    void tick();

    QPointer<KrJob> m_job;
    QPointer<KJob> m_kjob;
    QString m_summary;
    bool m_background = false;
    bool m_notifyInBackground = false;
    bool m_cancelled = false;
    QPair<QString, QString> m_field1, m_field2;

    QLabel *m_badge;
    QLabel *m_title;
    QLabel *m_percent;
    QLabel *m_fromCaption, *m_from, *m_toCaption, *m_to;
    QProgressBar *m_bar;
    QLabel *m_amount;
    QLabel *m_speed;
    QPushButton *m_pause;
    QPushButton *m_hide;
    QPushButton *m_cancel;
    QTimer *m_timer;
    QTimer *m_showTimer;
    QElapsedTimer m_clock;
    QVector<QPair<qint64, qulonglong>> m_samples; // (ms, bytes done)
};

/**
 * The Activity button on the main toolbar (D-022, D-048): its icon has a ring with the
 * overall progress of the file operations; a click opens the Activity flyout.
 */
class PaneroJobsAction : public QWidgetAction
{
    Q_OBJECT
public:
    explicit PaneroJobsAction(QObject *parent);
    /// Opens the Activity flyout under the button (nothing when it is open).
    void popup();
    /// A copy or move started: the button shows it; only without a visible button
    /// the flyout opens, and closes by itself when done.
    void popupForNewJob();
    /// overall progress 0..100 and number of jobs
    void setProgress(int percent, int jobs);
    /// The button's look was changed in Settings › Look.
    void reloadLook();
    /// the icon: a theme icon in the middle, a progress ring around it (file jobs), a
    /// turning quarter for cloud transfers only, a red dot when something needs attention
    static QIcon ringIcon(int percent, int jobs, int cloud = 0, bool attention = false);

protected:
    QWidget *createWidget(QWidget *parent) override;

private:
    void showFlyout(bool forNewJob);
    void updateLook();

    int m_percent = -1;
    int m_jobs = -1;
    int m_cloud = 0;          ///< cloud uploads and downloads running (PaneroActivity)
    bool m_attention = false; ///< a cloud drive reports a problem
    QString m_attentionText;
    PaneroActivityLooks::RateMeter m_meter;    ///< the wider looks' time left
};

#endif // PANEROJOBWINDOW_H
