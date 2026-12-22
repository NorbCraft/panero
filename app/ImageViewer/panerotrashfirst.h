/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTRASHFIRST_H
#define PANEROTRASHFIRST_H

#include <QStringList>

#include <functional>

class QObject;

/// A file Photos replaces (Save a Copy, Print's and Photo Sheet's Save) goes to
/// the Trash first, as in Panero PDF (W2 of the Phase 26 page): @p then gets an
/// empty text when @p files are in the Trash (or none was there), else the
/// error. Runs as a KIO job; @p then is not called once @p context is gone.
void paneroTrashFirst(QObject *context, const QStringList &files, const std::function<void(const QString &error)> &then);

#endif // PANEROTRASHFIRST_H
