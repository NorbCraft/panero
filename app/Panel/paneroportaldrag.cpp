/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroportaldrag.h"

#include <QCoreApplication>
#include <QMutex>
#include <QTimer>
#include <QWaitCondition>

#ifndef Q_OS_WIN
#include "../panerodocumentportal.h"

#include <QThreadPool>
#include <QtConcurrent/QtConcurrentRun>
#endif

struct PaneroPortalMimeData::State {
    QMutex mutex;
    QWaitCondition ready;
    bool done = false;
    QString key; ///< empty: the portal refused the files
};

#ifndef Q_OS_WIN
namespace
{
constexpr int KeepTransferMs = 60000; // a receiver may still read the files after the drop

/// Its own threads: the global pool may be busy with thumbnails, and a drop
/// must not wait behind them.
QThreadPool *registrationPool()
{
    static QThreadPool *pool = []() {
        auto *p = new QThreadPool(qApp);
        p->setMaxThreadCount(2);
        return p;
    }();
    return pool;
}
} // namespace
#endif

PaneroPortalMimeData::PaneroPortalMimeData(const QList<QUrl> &urls)
{
    setUrls(urls);
#ifndef Q_OS_WIN
    QStringList paths;
    for (const QUrl &url : urls) {
        if (url.isLocalFile())
            paths << url.toLocalFile();
    }
    if (paths.isEmpty() || paths.size() > PaneroDocumentPortal::MostFiles || !PaneroDocumentPortal::isAvailable())
        return;
    m_state = std::make_shared<State>();
    std::shared_ptr<State> state = m_state;
    QtConcurrent::run(registrationPool(), [state, paths]() {
        const QString key = PaneroDocumentPortal::startTransfer(paths);
        QMutexLocker lock(&state->mutex);
        state->key = key;
        state->done = true;
        state->ready.wakeAll();
    });
#endif
}

PaneroPortalMimeData::~PaneroPortalMimeData()
{
#ifndef Q_OS_WIN
    if (!m_state || !QCoreApplication::instance())
        return;
    // the drop (or paste) is over; the receiver may still be reading the files
    std::shared_ptr<State> state = m_state;
    QTimer::singleShot(KeepTransferMs, QCoreApplication::instance(), [state]() {
        QMutexLocker lock(&state->mutex);
        if (!state->key.isEmpty())
            PaneroDocumentPortal::stopTransfer(state->key);
    });
#endif
}

QStringList PaneroPortalMimeData::formats() const
{
    QStringList list = QMimeData::formats();
    if (m_state)
        list << QString::fromLatin1(PaneroPortalDrag::MimeType);
    return list;
}

bool PaneroPortalMimeData::hasFormat(const QString &mimeType) const
{
    return (m_state && mimeType == QLatin1String(PaneroPortalDrag::MimeType)) || QMimeData::hasFormat(mimeType);
}

QString PaneroPortalMimeData::portalKey(int timeoutMs) const
{
    if (!m_state)
        return QString();
    QMutexLocker lock(&m_state->mutex);
    if (!m_state->done)
        m_state->ready.wait(&m_state->mutex, timeoutMs);
    return m_state->key;
}

QVariant PaneroPortalMimeData::retrieveData(const QString &mimeType, QVariant::Type type) const
{
    if (m_state && mimeType == QLatin1String(PaneroPortalDrag::MimeType))
        return portalKey().toUtf8();
    return QMimeData::retrieveData(mimeType, type);
}

QMimeData *PaneroPortalDrag::createMimeData(const QList<QUrl> &urls)
{
    return new PaneroPortalMimeData(urls);
}

QMimeData *PaneroPortalDrag::wrap(QMimeData *base)
{
    auto *data = new PaneroPortalMimeData(base->urls());
    for (const QString &format : base->formats())
        data->setData(format, base->data(format));
    delete base;
    return data;
}
