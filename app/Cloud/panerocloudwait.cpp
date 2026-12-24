/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerocloudwait.h"

#include <QEventLoop>
#include <QFutureWatcher>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <KI18n/KLocalizedString>

#include <cstdio>

PaneroCloudWait::PaneroCloudWait(QWidget *parent, const QString &text, const QString &name)
    : m_window(text, i18n("Cancel"), 0, 0, parent)
{
    m_window.setObjectName(name);
    m_window.setWindowTitle(i18n("Cloud Drive"));
    m_window.setWindowModality(Qt::ApplicationModal);
    m_window.setMinimumDuration(0);
    m_window.setAutoClose(false);
    m_window.setAutoReset(false);
    QObject::connect(&m_window, &QProgressDialog::canceled, [this]() { m_cancelled = true; });
}

void PaneroCloudWait::setText(const QString &text)
{
    if (m_window.labelText() != text)
        m_window.setLabelText(text);
}

bool PaneroCloudWait::until(const std::function<bool()> &over)
{
    if (over() || m_cancelled)
        return !m_cancelled;
    if (!m_window.isVisible()) {
        m_window.show();
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            fprintf(stderr, "ui: waiting %s\n", qPrintable(m_window.objectName()));
    }
    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&]() {
        if (m_cancelled || over())
            loop.quit();
    });
    poll.start(100);
    loop.exec();
    return !m_cancelled;
}

void PaneroCloudWait::inWorker(QWidget *parent, const QString &text, const std::function<void()> &work)
{
    QProgressDialog progress(text, QString(), 0, 0, parent);
    progress.setWindowTitle(i18n("Cloud Drive"));
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setCancelButton(nullptr);
    progress.setMinimumDuration(300);
    QEventLoop loop;
    QFutureWatcher<void> watcher;
    QObject::connect(&watcher, &QFutureWatcher<void>::finished, &loop, &QEventLoop::quit);
    watcher.setFuture(QtConcurrent::run(work));
    if (!watcher.isFinished())
        loop.exec(QEventLoop::ExcludeUserInputEvents);
}
