/*
    SPDX-FileCopyrightText: 2006 Csaba Karai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2006-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "synchronizertask.h"
#include "../Dialogs/paneromessage.h"

// QtCore
#include <QTimer>
#include <QFile>

#include <KI18n/KLocalizedString>

#include "synchronizer.h"
#include "synchronizerfileitem.h"
#include "synchronizerdirlist.h"
#include "../FileSystem/filesystem.h"
#include "../ToolKit/panerowork.h"

namespace
{
enum Compared { Same, Different, LeftUnreadable, RightUnreadable, Stopped };

/// Compares two local files on a worker; @p read counts the bytes, @p stop ends it.
Compared compareFiles(const QString &left, const QString &right, QAtomicInteger<qint64> &read, const QAtomicInt &stop)
{
    QFile leftFile(left), rightFile(right);
    if (!leftFile.open(QIODevice::ReadOnly | QIODevice::Unbuffered))
        return LeftUnreadable;
    if (!rightFile.open(QIODevice::ReadOnly | QIODevice::Unbuffered))
        return RightUnreadable;
    const int part = 256 * 1024;
    // a drive may give less than was asked for: read() until the part is full or the file ends
    const auto fill = [part](QFile &file, QByteArray &buffer) {
        int have = 0;
        while (have < part) {
            const qint64 got = file.read(buffer.data() + have, part - have);
            if (got < 0)
                return -1;
            if (got == 0)
                break;
            have += int(got);
        }
        return have;
    };
    QByteArray leftPart(part, Qt::Uninitialized), rightPart(part, Qt::Uninitialized);
    while (!stop.loadRelaxed()) {
        const int leftBytes = fill(leftFile, leftPart);
        if (leftBytes < 0)
            return LeftUnreadable;
        const int rightBytes = fill(rightFile, rightPart);
        if (rightBytes < 0)
            return RightUnreadable;
        if (leftBytes != rightBytes || memcmp(leftPart.constData(), rightPart.constData(), size_t(leftBytes)) != 0)
            return Different;
        if (leftBytes < part)
            return Same;
        read.fetchAndAddRelaxed(leftBytes);
    }
    return Stopped;
}
}

CompareTask::CompareTask(SynchronizerFileItem *parentIn, const QString &leftURL,
                         const QString &rightURL, const QString &leftDir,
                         const QString &rightDir, bool hidden) :  m_parent(parentIn),
        m_url(leftURL), m_dir(leftDir), m_otherUrl(rightURL),
        m_otherDir(rightDir), m_duplicate(true),
        m_dirList(nullptr), m_otherDirList(nullptr)
{
    ignoreHidden = hidden;
}

CompareTask::CompareTask(SynchronizerFileItem *parentIn, const QString &urlIn,
                         const QString &dirIn, bool isLeftIn, bool hidden) :
        m_parent(parentIn), m_url(urlIn), m_dir(dirIn),
        m_isLeft(isLeftIn), m_duplicate(false),
        m_dirList(nullptr), m_otherDirList(nullptr)
{
    ignoreHidden = hidden;
}

CompareTask::~CompareTask()
{
    if (m_dirList) {
        delete m_dirList;
        m_dirList = nullptr;
    }
    if (m_otherDirList) {
        delete m_otherDirList;
        m_otherDirList = nullptr;
    }
}

void CompareTask::start()
{
    if (m_state == ST_STATE_NEW) {
        m_state = ST_STATE_PENDING;
        m_loadFinished = m_otherLoadFinished = false;

        m_dirList = new SynchronizerDirList(parentWidget, ignoreHidden);
        connect(m_dirList, &SynchronizerDirList::finished, this, &CompareTask::slotFinished);
        m_dirList->load(m_url);

        if (m_duplicate) {
            m_otherDirList = new SynchronizerDirList(parentWidget, ignoreHidden);
            connect(m_otherDirList, &SynchronizerDirList::finished, this, &CompareTask::slotOtherFinished);
            m_otherDirList->load(m_otherUrl);
        }
    }
}

void CompareTask::slotFinished(bool result)
{
    if (!result) {
        m_state = ST_STATE_ERROR;
        return;
    }
    m_loadFinished = true;

    if (m_otherLoadFinished || !m_duplicate)
        m_state = ST_STATE_READY;
}


void CompareTask::slotOtherFinished(bool result)
{
    if (!result) {
        m_state = ST_STATE_ERROR;
        return;
    }
    m_otherLoadFinished = true;

    if (m_loadFinished)
        m_state = ST_STATE_READY;
}

CompareContentTask::CompareContentTask(Synchronizer *syn, SynchronizerFileItem *itemIn, const QUrl &leftURLIn,
                                       const QUrl &rightURLIn, KIO::filesize_t sizeIn) :
        leftURL(leftURLIn), rightURL(rightURLIn),
        size(sizeIn), errorPrinted(false), leftReadJob(nullptr),
        rightReadJob(nullptr), compareArray(), owner(-1), item(itemIn), timer(nullptr),
        received(0), sync(syn)
{
}

CompareContentTask::~CompareContentTask()
{
    abortContentComparing();

    if (timer)
        delete timer;
}

void CompareContentTask::start()
{
    m_state = ST_STATE_PENDING;

    if (leftURL.isLocalFile() && rightURL.isLocalFile()) {
        timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, &CompareContentTask::sendStatusMessage);
        timer->setSingleShot(true);
        timer->start(1000);

        local = QSharedPointer<Progress>::create();
        const QSharedPointer<Progress> progress = local;
        const QString left = leftURL.toLocalFile(), right = rightURL.toLocalFile();
        PaneroWork::run(this, [left, right, progress]() { return int(compareFiles(left, right, progress->read, progress->stop)); },
                        [this](int answer) { localFilesCompared(answer); });
    } else {
        leftReadJob = KIO::get(leftURL, KIO::NoReload, KIO::HideProgressInfo);
        rightReadJob = KIO::get(rightURL, KIO::NoReload, KIO::HideProgressInfo);

        connect(leftReadJob, &KIO::TransferJob::data, this, &CompareContentTask::slotDataReceived);
        connect(rightReadJob, &KIO::TransferJob::data, this, &CompareContentTask::slotDataReceived);
        connect(leftReadJob, &KIO::TransferJob::result, this, &CompareContentTask::slotFinished);
        connect(rightReadJob, &KIO::TransferJob::result, this, &CompareContentTask::slotFinished);

        rightReadJob->suspend();

        timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, &CompareContentTask::sendStatusMessage);
        timer->setSingleShot(true);
        timer->start(1000);
    }
}

void CompareContentTask::localFilesCompared(int answer)
{
    timer->stop();
    if (answer == LeftUnreadable || answer == RightUnreadable) {
        PaneroMessage::error(parentWidget, i18n("Error at opening %1.", (answer == LeftUnreadable ? leftURL : rightURL).path()));
        m_state = ST_STATE_ERROR;
        return;
    }
    sync->compareContentResult(item, answer == Same);
    m_state = ST_STATE_READY;
}

void CompareContentTask::slotDataReceived(KIO::Job *job, const QByteArray &data)
{
    int jobowner = (job == leftReadJob) ? 1 : 0;
    int bufferLen = compareArray.size();
    int dataLen   = data.size();

    if (job == leftReadJob)
        received += dataLen;

    if (jobowner == owner) {
        compareArray.append(data);
        return;
    }

    do {
        if (bufferLen == 0) {
            compareArray = QByteArray(data.data(), dataLen);
            owner = jobowner;
            break;
        }

        int minSize   = (dataLen < bufferLen) ? dataLen : bufferLen;

        for (int i = 0; i != minSize; i++)
            if (data[i] != compareArray[i]) {
                abortContentComparing();
                return;
            }

        if (minSize == bufferLen) {
            compareArray = QByteArray(data.data() + bufferLen, dataLen - bufferLen);
            if (dataLen == bufferLen) {
                owner = -1;
                return;
            }
            owner = jobowner;
            break;
        } else {
            compareArray = QByteArray(compareArray.data() + dataLen, bufferLen - dataLen);
            return;
        }

    } while (false);

    KIO::TransferJob *otherJob = (job == leftReadJob) ? rightReadJob : leftReadJob;

    if (otherJob == nullptr) {
        if (compareArray.size())
            abortContentComparing();
    } else {
        if (!(qobject_cast<KIO::TransferJob *>(job))->isSuspended()) {
            (qobject_cast<KIO::TransferJob *>(job))->suspend();
            otherJob->resume();
        }
    }
}

void CompareContentTask::slotFinished(KJob *job)
{
    KIO::TransferJob *otherJob = (job == leftReadJob) ? rightReadJob : leftReadJob;

    if (job == leftReadJob)
        leftReadJob = nullptr;
    else
        rightReadJob = nullptr;

    if (otherJob)
        otherJob->resume();

    if (job->error()) {
        timer->stop();
        abortContentComparing();
    }

    if (job->error() && job->error() != KIO::ERR_USER_CANCELED && !errorPrinted) {
        errorPrinted = true;
        PaneroMessage::error(parentWidget, i18n("I/O error while comparing file %1 with %2.",
                                              leftURL.toDisplayString(QUrl::PreferLocalFile),
                                              rightURL.toDisplayString(QUrl::PreferLocalFile)));
    }

    if (leftReadJob == nullptr && rightReadJob == nullptr) {
        if (!compareArray.size())
            sync->compareContentResult(item, true);
        else
            sync->compareContentResult(item, false);

        m_state = ST_STATE_READY;
    }
}

void CompareContentTask::abortContentComparing()
{
    if (timer)
        timer->stop();
    if (local)
        local->stop.storeRelaxed(1);

    if (leftReadJob)
        leftReadJob->kill(KJob::EmitResult);
    if (rightReadJob)
        rightReadJob->kill(KJob::EmitResult);

    if (item->task() >= TT_UNKNOWN)
        sync->compareContentResult(item, false);

    m_state = ST_STATE_READY;
}

void CompareContentTask::sendStatusMessage()
{
    if (local)
        received = KIO::filesize_t(local->read.loadRelaxed());
    double perc = (size == 0) ? 1. : (double)received / (double)size;
    auto percent = (int)(perc * 10000. + 0.5);
    QString statstr = QString("%1.%2%3").arg(percent / 100).arg((percent / 10) % 10).arg(percent % 10) + '%';
    setStatusMessage(i18n("Comparing file %1 (%2)…", leftURL.fileName(), statstr));
    timer->setSingleShot(true);
    timer->start(500);
}

