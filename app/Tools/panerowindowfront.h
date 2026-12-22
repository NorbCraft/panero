/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROWINDOWFRONT_H
#define PANEROWINDOWFRONT_H

#include <QString>

class QWidget;

/**
 * A window of Panero that is open already comes to the front. On Wayland a program
 * may not do that by itself: QWidget::activateWindow() does nothing there, and the
 * window stays behind the others (owner, 0.12.0~dev.1: F3 on a second text file
 * seemed to do nothing). The desktop wants an activation token: the one the program
 * that asked sent along, or one Panero gets for the user's last key or click.
 */
namespace PaneroWindowFront
{
/// Shows @p window (restored when it is minimised) in front, with the keyboard focus.
/// @p token: the asking program's Wayland activation token or X11 startup id, if it sent one.
void bring(QWidget *window, const QString &token = QString());

/// While it lives, windows that tools open or bring to the front use @p token: another
/// program (or the desktop) asked for them. Reaches the tools' plugins too.
class Launch
{
public:
    explicit Launch(const QString &token);
    ~Launch();
    Launch(const Launch &) = delete;
    Launch &operator=(const Launch &) = delete;
};
QString launchToken();
}

#endif // PANEROWINDOWFRONT_H
