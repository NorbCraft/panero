/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROACTIVITYLOOKS_H
#define PANEROACTIVITYLOOKS_H

#include <QElapsedTimer>
#include <QPair>
#include <QString>
#include <QUrl>
#include <QVector>

#include <functional>

class QMainWindow;
class QToolBar;
class QWidget;
struct PaneroActivityTransfer;

/**
 * Prototypes for the owner's dev.3 wish: show the state of a copy a bit bigger
 * (options with pictures on a page; the chosen one stays, the others go).
 * PANERO_ACTIVITY_LOOK picks one:
 *   a (default)  the Activity button as before: a thin ring around its icon;
 *   b, c, d      the button itself grows (PaneroJobsButton, panerojobwindow.cpp);
 *   e            a thin progress line along the toolbar's bottom edge;
 *   f            the status row of the panel the files go to fills up and says
 *                what runs, the percentage and the time left;
 *   g            a small card at the window's bottom right while something runs
 *                (Pause, Cancel, ×);
 *   h            outside Panero: the percentage in the window title, and the
 *                taskbar's progress (com.canonical.Unity.LauncherEntry: a bar on
 *                Ubuntu's dock and KDE's taskbar, a count on Zorin's).
 * e–h keep the button of a.
 */
namespace PaneroActivityLooks
{
char look();
/// the button's own look: b, c or d, else a
char buttonLook();

/// The time left from the bytes done over the last few seconds (KIO reports no
/// speed for a copy of many small files).
class RateMeter
{
public:
    /// -1: not known yet
    qint64 secondsLeft(qint64 done, qint64 total, bool paused);
    void reset() { m_samples.clear(); }

private:
    QElapsedTimer m_clock;
    QVector<QPair<qint64, qint64>> m_samples; ///< (ms, bytes done)
};

/// What the file operations do now, together (the running ones, or those @p accept takes).
struct Summary {
    int running = 0;
    QString what;      ///< the one operation's title, or "2 file operations"
    qint64 done = 0;   ///< bytes, of those that know them
    qint64 total = 0;
    int percent = 0;
    bool paused = false;
    QString key;       ///< the first operation's key
    std::function<void()> pauseResume, cancel, details; ///< of the one operation
};
Summary summarize(const std::function<bool(const PaneroActivityTransfer &)> &accept = {});

/// e, g, h: what the main window shows besides its toolbar button (once per window).
void attach(QToolBar *bar);
/// f: the progress over a panel's status row (@p left and @p right are its labels;
/// @p folder gives the panel's folder). Does nothing for the other looks.
void attachPanelRow(QWidget *panel, QWidget *left, QWidget *right, const std::function<QUrl()> &folder);
}

#endif // PANEROACTIVITYLOOKS_H
