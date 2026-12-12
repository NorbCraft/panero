/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMPORTRUN_H
#define PANEROIMPORTRUN_H

#include "paneroimportscan.h"

#include <QStringList>
#include <QVector>

#include <functional>

class QWidget;

/**
 * The copying of an import (PH-2, TOOLS-SPEC §4.1). One file at a time (a
 * phone answers one request at a time): staged in the destination, the
 * bytes hashed as they are read and the copy read back and compared (files
 * up to 2 GB; larger ones by their size), put into the month folder of the
 * date taken (Pictures/YYYY-MM, D-057 PH1) under a free name, with the
 * device's file date. Nothing is overwritten. Shown in Activity with Stop;
 * one Undo moves the copies to the Trash. When asked, deletes the copied
 * files from the device afterwards, after Panero's question.
 */
namespace PaneroImportRun
{
struct Result {
    QStringList written; ///< the copies
    QVector<int> copied; ///< the items' indexes, as given
    QStringList refused; ///< "name: why"
    bool cancelled = false;
    int deleted = -1; ///< deleted from the device; -1: not asked
};

/// Copies @p items into @p destination; @p deviceName names the device in
/// texts. @p deleteAfter asks to delete the copied ones from the device.
/// @p done gets the result on the GUI thread (also when @p window is gone).
void start(QWidget *window, const QVector<PaneroImportItem> &items, const QString &destination, const QString &deviceName, bool deleteAfter,
           const std::function<void(const Result &)> &done);
}

#endif // PANEROIMPORTRUN_H
