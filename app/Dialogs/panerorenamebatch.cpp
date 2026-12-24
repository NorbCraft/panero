/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerorenamebatch.h"

#include "../JobMan/paneroopjournal.h"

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

PaneroRenameBatch::PaneroRenameBatch(const QUrl &folder, const Steps &steps, const Done &done, QObject *parent)
    : QObject(parent), m_folder(folder), m_steps(steps), m_finished(done)
{
}

void PaneroRenameBatch::start()
{
    // names on the way (a <-> b): a crash in the middle would leave a hidden file that
    // nobody finds again. The journal knows it, the next start gives it a name (review 1-22).
    if (m_folder.isLocalFile()) {
        QHash<QString, QString> last; // what a file is called in the end
        for (const auto &step : qAsConst(m_steps))
            last.insert(step.first, step.second);
        QList<QUrl> names;
        for (const auto &step : qAsConst(m_steps)) {
            if (last.contains(step.second) && step.second.startsWith(QLatin1String(".panero-rename-")))
                names << childUrl(m_folder, step.first) << childUrl(m_folder, step.second) << childUrl(m_folder, last.value(step.second));
        }
        if (!names.isEmpty())
            m_journal = PaneroOperationJournal::self()->begin(QStringLiteral("rename"), names, m_folder);
    }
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
        // (a file that kept its hidden name: the next start tries again)
        if (!m_journal.isEmpty() && m_stuck.filter(QStringLiteral(".panero-rename-")).isEmpty())
            PaneroOperationJournal::self()->end(m_journal, error.isEmpty() ? QStringLiteral("done") : QStringLiteral("failed"));
        if (m_finished)
            m_finished(error, m_stuck);
        return;
    }
    const auto step = m_steps.at(m_next++);
    Q_EMIT progress(m_next, m_steps.size(), m_rollingBack);
    KIO::SimpleJob *job = KIO::rename(childUrl(m_folder, step.first), childUrl(m_folder, step.second), KIO::HideProgressInfo);
    connect(job, &KJob::result, this, [this, step](KJob *j) {
        if (j->error()) {
            if (!m_rollingBack)
                m_error = j->errorString();
            else // (first: what it is called now, second: its old name)
                m_stuck << i18nc("@info old and new name of a file", "“%1” is now called “%2”.", step.second, step.first);
        } else if (!m_rollingBack) {
            m_done << step;
        }
        next();
    });
}
