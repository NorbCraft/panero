/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerorecentfiles.h"
#include "../FileSystem/paneroslowpaths.h"

#include <QCoreApplication>
#include <QEvent>
#include <QFileInfo>
#include <QListWidget>
#include <QPointer>
#include <QThread>

namespace
{
class ShowFilter : public QObject
{
public:
    ShowFilter(QWidget *page, const std::function<void()> &fill)
        : QObject(page)
        , m_fill(fill)
    {
        page->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Show && !event->spontaneous())
            m_fill();
        return QObject::eventFilter(watched, event);
    }

private:
    std::function<void()> m_fill;
};
}

void PaneroRecentFiles::fillWhenShown(QWidget *page, const std::function<void()> &fill)
{
    new ShowFilter(page, fill);
}

void PaneroRecentFiles::dropGone(QListWidget *list, const std::function<void()> &changed)
{
    QStringList files;
    for (int row = 0; row < list->count(); ++row) {
        const QString file = list->item(row)->data(Qt::UserRole).toString();
        // a network address or a cloud drive: its file is looked for when it is opened
        if (!file.contains(QLatin1String("://")) && !PaneroSlowPaths::isSlowPath(file))
            files << file;
    }
    if (files.isEmpty())
        return;
    // The answers come through a helper that lives in the window's thread. The thread has no
    // owner: one that waits for a drive must not hold anything up, not even Panero's end.
    auto *answers = new QObject;
    const QPointer<QListWidget> guard(list);
    QThread *thread = QThread::create([files, answers, guard, changed]() {
        for (const QString &file : files) {
            if (QFileInfo(file).isFile())
                continue;
            QMetaObject::invokeMethod(answers, [file, guard, changed]() {
                if (!guard)
                    return;
                bool dropped = false;
                for (int row = guard->count() - 1; row >= 0; --row) {
                    if (guard->item(row)->data(Qt::UserRole).toString() == file) {
                        delete guard->takeItem(row);
                        dropped = true;
                    }
                }
                if (dropped)
                    changed();
            }, Qt::QueuedConnection);
        }
        answers->deleteLater();
    });
    QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start(QThread::LowPriority);
}
