/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCLOUDBUTTON_H
#define PANEROCLOUDBUTTON_H

#include "paneroactivity.h"

#include <QWidgetAction>

/**
 * The Cloud button on the main toolbar (D-064), next to the Activity button: the
 * state of the cloud drives, as the OneDrive or Dropbox icon on other desktops.
 *
 * It shows only once a cloud drive is set up: with one drive that drive's own icon,
 * with several a cloud. Around it the same ring as on the Activity button: while
 * uploads or downloads run, the accent arc shows how far they are (a turning quarter
 * when the size is not known). A badge in the corner says the rest, in the shapes and
 * colours of the Activity's places: a tick when up to date, pause, a red "!" when
 * a drive needs attention; a drive not connected yet (it connects when opened) only
 * greys the icon.
 *
 * A click opens the Cloud Drives flyout (PaneroActivityView, Scope::Cloud): each
 * drive's state, its transfers and history, "Open in a Window".
 */
class PaneroCloudAction : public QWidgetAction
{
    Q_OBJECT
public:
    explicit PaneroCloudAction(QObject *parent);
    /// Opens the Cloud Drives flyout under the button (nothing when it is open).
    void popup();

protected:
    QWidget *createWidget(QWidget *parent) override;

private:
    void update();

    PaneroActivitySource m_state;
    int m_drives = -1;
    int m_running = 0; ///< cloud uploads and downloads running
    int m_percent = -1; ///< of those whose size is known; -1 none
};

#endif // PANEROCLOUDBUTTON_H
