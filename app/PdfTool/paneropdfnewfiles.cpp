/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfnewfiles.h"

#include "paneropdfdocument.h"

#include "../ToolKit/panerosavepopup.h"
#include "../Tools/panerotoolhost.h"

#include <KIO/CopyJob>
#include <KLocalizedString>

#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>

namespace
{
bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

void trace(const QString &text)
{
    if (tracing())
        qInfo("ui: pdf new files %s", qPrintable(text));
}

struct Staged {
    QStringList files;
    QString error;
};

void removeAll(const QStringList &files)
{
    for (const QString &file : files)
        QFile::remove(file);
}

QList<QUrl> urlsOf(const QStringList &paths)
{
    QList<QUrl> urls;
    for (const QString &path : paths)
        urls << QUrl::fromLocalFile(path);
    return urls;
}

int s_jobs = 0;
}

PaneroPdfNewFiles::PaneroPdfNewFiles(const QList<Output> &outputs, bool keepExisting, PaneroToolHost *host, const QString &name, QObject *parent)
    : QObject(parent)
    , m_outputs(outputs)
    , m_keepExisting(keepExisting)
    , m_host(host)
    , m_name(name)
    , m_stop(std::make_shared<std::atomic<bool>>(false))
{
    m_key = QStringLiteral("pdf-new:%1").arg(++s_jobs);
}

PaneroPdfNewFiles::~PaneroPdfNewFiles()
{
    // a window closed while qpdf runs: the worker stops and removes what it wrote
    *m_stop = true;
}

void PaneroPdfNewFiles::start()
{
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    if (qpdf.isEmpty()) {
        done({}, i18n("This needs the qpdf program. Install the package qpdf."));
        return;
    }
    if (m_host) {
        const auto stop = m_stop;
        m_host->showActivity(m_key, m_name, -1, [stop]() {
            *stop = true;
        });
    }
    const QList<Output> outputs = m_outputs;
    const auto stop = m_stop;
    trace(QStringLiteral("start %1 outputs").arg(outputs.size()));
    auto *watcher = new QFutureWatcher<Staged>(this);
    connect(watcher, &QFutureWatcher<Staged>::finished, this, [this, watcher]() {
        const Staged result = watcher->result();
        watcher->deleteLater();
        staged(result.files, result.error);
    });
    watcher->setFuture(QtConcurrent::run([qpdf, outputs, stop]() {
        Staged result;
        for (const Output &output : outputs) {
            const QString folder = QFileInfo(output.target).absolutePath();
            QTemporaryFile file(folder + QStringLiteral("/.panero-pdf-XXXXXX.pdf"));
            file.setAutoRemove(false);
            if (!file.open()) {
                result.error = i18n("Panero cannot write in %1.", folder);
                break;
            }
            const QString written = file.fileName();
            file.close();
            result.files << written;
            QStringList arguments = output.arguments;
            arguments.last() = written;
            QProcess process;
            process.setProgram(qpdf);
            process.setArguments(arguments);
            process.setStandardInputFile(QProcess::nullDevice());
            process.start();
            if (!process.waitForStarted()) {
                result.error = i18n("qpdf could not be started.");
                break;
            }
            while (!process.waitForFinished(100)) {
                if (*stop) {
                    process.kill();
                    process.waitForFinished();
                    break;
                }
            }
            if (*stop) {
                result.error = i18n("It was stopped.");
                break;
            }
            // 3: written with warnings (a slightly damaged input that qpdf repaired)
            if (process.exitStatus() != QProcess::NormalExit || (process.exitCode() != 0 && process.exitCode() != 3)) {
                result.error = i18n("qpdf could not write the file.") + QLatin1Char('\n') + QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
                break;
            }
            // put in place only once it opens and has the pages it should
            PaneroPdfDocument::Status status = PaneroPdfDocument::Status::Damaged;
            const auto document = PaneroPdfDocument::open(written, QByteArray(), &status);
            if (!document || status != PaneroPdfDocument::Status::Ok) {
                result.error = i18n("The new file cannot be read.");
                break;
            }
            if (document->pageCount() != output.pages) {
                result.error = i18n("The new file has %1 pages instead of %2.", document->pageCount(), output.pages);
                break;
            }
        }
        if (!result.error.isEmpty()) {
            removeAll(result.files);
            result.files.clear();
        }
        return result;
    }));
}

void PaneroPdfNewFiles::staged(const QStringList &files, const QString &error)
{
    if (!error.isEmpty()) {
        done({}, error);
        return;
    }
    trace(QStringLiteral("verified %1").arg(files.size()));
    m_staged = files;
    // Files of the same names go to the Trash first (local folders only: on a slow
    // drive they stay and the new files get free names).
    QStringList replaced;
    if (!m_keepExisting) {
        for (const Output &output : qAsConst(m_outputs)) {
            if (QFileInfo::exists(output.target))
                replaced << output.target;
        }
    }
    if (replaced.isEmpty()) {
        place();
        return;
    }
    trace(QStringLiteral("replacing %1").arg(replaced.join(QLatin1Char('|'))));
    auto *job = KIO::trash(urlsOf(replaced), KIO::HideProgressInfo);
    QPointer<PaneroPdfNewFiles> self(this);
    connect(job, &KJob::result, this, [self](KJob *job) {
        if (!self)
            return;
        if (job->error()) {
            removeAll(self->m_staged);
            self->done({}, i18n("The file of the same name could not be moved to the Trash, so it was not replaced.") + QLatin1Char('\n') + job->errorString());
            return;
        }
        self->place();
    });
}

void PaneroPdfNewFiles::place()
{
    const QStringList staged = m_staged;
    QStringList targets;
    for (const Output &output : qAsConst(m_outputs))
        targets << output.target;
    const bool keep = m_keepExisting;
    auto *watcher = new QFutureWatcher<Staged>(this);
    connect(watcher, &QFutureWatcher<Staged>::finished, this, [this, watcher]() {
        const Staged result = watcher->result();
        watcher->deleteLater();
        done(result.files, result.error);
    });
    watcher->setFuture(QtConcurrent::run([staged, targets, keep]() {
        Staged result;
        for (int i = 0; i < staged.size(); ++i) {
            const QFileInfo target(targets.value(i));
            const QString path = keep ? PaneroSavePopup::freeName(target.absolutePath(), target.completeBaseName(), target.suffix()) : target.absoluteFilePath();
            if (!QFile::rename(staged.at(i), path)) {
                result.error = i18n("%1 could not be put in place.", target.fileName());
                removeAll(staged.mid(i));
                break;
            }
            result.files << path;
        }
        return result;
    }));
}

void PaneroPdfNewFiles::done(const QStringList &written, const QString &error)
{
    if (error.isEmpty())
        trace(QStringLiteral("written %1").arg(written.join(QLatin1Char('|'))));
    else
        trace(QStringLiteral("error %1").arg(QString(error).replace(QLatin1Char('\n'), QLatin1Char(' '))));
    if (m_host) {
        QString name = written.isEmpty() ? m_name : QFileInfo(written.first()).fileName();
        if (written.size() > 1)
            name = i18nc("@info first … last file name", "%1 … %2", QFileInfo(written.first()).fileName(), QFileInfo(written.last()).fileName());
        m_host->endActivity(m_key, false, name, written.value(0), error);
        if (!written.isEmpty() && error.isEmpty()) {
            const QString undo = written.size() == 1 ? i18n("Und&o: Create %1", QFileInfo(written.first()).fileName())
                                                     : i18n("Und&o: Create %1 Files", written.size());
            const QList<QUrl> urls = urlsOf(written);
            m_host->recordUndo(undo, [urls]() {
                // the new files go to the Trash (a file they replaced is there too)
                KIO::trash(urls, KIO::HideProgressInfo);
                trace(QStringLiteral("undo trashed %1").arg(urls.size()));
            });
        }
    }
    Q_EMIT finished(written, error);
    deleteLater();
}
