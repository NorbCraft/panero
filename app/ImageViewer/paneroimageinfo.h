/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGEINFO_H
#define PANEROIMAGEINFO_H

class QString;
class QWidget;

void openPaneroImageInfo(const QString &path, bool allowSlowRead, QWidget *parent);

#endif // PANEROIMAGEINFO_H
