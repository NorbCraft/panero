/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERORECENTFILES_H
#define PANERORECENTFILES_H

#include <functional>

class QListWidget;
class QWidget;

/**
 * The recent files on a tool's start page. The list is made only when the page is
 * shown, and the files are looked at in the background: one of them on a drive that
 * does not answer must not hold the window, and with it Panero (review 6-5, D-018).
 */
namespace PaneroRecentFiles
{
/// Calls @p fill each time @p page is shown.
void fillWhenShown(QWidget *page, const std::function<void()> &fill);
/// Takes the entries of @p list whose file (its path in Qt::UserRole) is gone out of
/// the list, one by one as that is known; @p changed follows each. A file that
/// cannot be looked at (its drive does not answer) stays.
void dropGone(QListWidget *list, const std::function<void()> &changed);
}

#endif // PANERORECENTFILES_H
