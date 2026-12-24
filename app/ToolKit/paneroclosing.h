/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCLOSING_H
#define PANEROCLOSING_H

#include <QVariant>
#include <QWidget>

/**
 * A tool that is asked to close while it writes a file refuses, finishes the file and closes
 * by itself. It says so here (@p later true; false when the file is written or could not be),
 * so Quit waits for it and goes on instead of ending without a word (review 3-24).
 */
namespace PaneroClosing
{
inline void setLater(QWidget *document, bool later)
{
    document->window()->setProperty("paneroClosesLater", later);
}
inline bool isLater(const QWidget *window)
{
    return window->property("paneroClosesLater").toBool();
}
}

#endif // PANEROCLOSING_H
