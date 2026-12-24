/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerorenamebatch.h"

#include <KI18n/KLocalizedString>
#include <KIO/SimpleJob>

namespace
{
QUrl childUrl(const QUrl &folder, const QString &name)
{
    QUrl u = folder;
    u.setPath(u.path().endsWith(QLatin1Char('/')) ? u.path() + name : u.path() + QLatin1Char('/') + name);
    return u;
}
}

PaneroRenameBatch::PaneroRenameBatch(const QUrl &folder, const Steps &steps, const std::function<void(const QString &)> &done, QObject *parent)
    : QObject(parent), m_folder(folder), m_steps(steps), m_finished(done)
{
}

void PaneroRenameBatch::start()
{
    next();
}

void PaneroRenameBatch::next()
{
    if (!m_rollingBack && (m_cancel || !m_error.isEmpty()) && !m_done.isEmpty()) {
        // put back what was renamed so far, newest first
        if (m_error.isEmpty())
            m_error = i18n("Cancelled.");
        Steps back;
        for (int i = m_done.size() - 1; i >= 0; --i)
            back << qMakePair(m_done.at(i).second, m_done.at(i).first);
        m_steps = back;
        m_next = 0;
        m_rollingBack = true;
    }
    if (m_next >= m_steps.size() || (!m_rollingBack && (m_cancel || !m_error.isEmpty()))) {
        const QString error = m_cancel && m_error.isEmpty() ? i18n("Cancelled.") : m_error;
        deleteLater();
        if (m_finished)
            m_finished(error);
        return;
    }
    const auto step = m_steps.at(m_next++);
    Q_EMIT progress(m_next, m_steps.size(), m_rollingBack);
    KIO::SimpleJob *job = KIO::rename(childUrl(m_folder, step.first), childUrl(m_folder, step.second), KIO::HideProgressInfo);
    connect(job, &KJob::result, this, [this, step](KJob *j) {
        if (j->error()) {
            if (!m_rollingBack)
                m_error = j->errorString();
        } else if (!m_rollingBack) {
            m_done << step;
        }
        next();
    });
}
