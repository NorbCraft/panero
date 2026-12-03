/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGEINFO_H
#define PANEROIMAGEINFO_H

#include "paneroimagemetadata.h"

#include <QDockWidget>
#include <QFutureWatcher>

class QLabel;
class QStackedWidget;
class QTabWidget;

class PaneroImageInfo : public QDockWidget
{
public:
    explicit PaneroImageInfo(QWidget *parent);
    void setPhoto(const QString &path, bool allowSlowRead);

private:
    void startRead();
    QStackedWidget *m_pages;
    QLabel *m_message;
    QTabWidget *m_tabs = nullptr;
    QString m_tabName;
    QString m_path;
    bool m_allowSlowRead = false;
    bool m_reading = false;
    quint64 m_revision = 0;
    quint64 m_readRevision = 0;
    QFutureWatcher<PaneroImageMetadata::Properties> m_reader;
};

#endif // PANEROIMAGEINFO_H
