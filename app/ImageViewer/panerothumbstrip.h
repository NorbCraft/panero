/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTHUMBSTRIP_H
#define PANEROTHUMBSTRIP_H

#include <QListView>

class PaneroThumbStrip : public QListView
{
    Q_OBJECT

public:
    explicit PaneroThumbStrip(const QStringList &paths, QWidget *parent = nullptr);
    void setCurrentPhoto(int row);

Q_SIGNALS:
    void photoChosen(int row);
};

#endif // PANEROTHUMBSTRIP_H
