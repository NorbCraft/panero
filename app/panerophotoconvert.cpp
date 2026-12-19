/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerophotoconvert.h"
#include "ImageViewer/paneroimagemetadata.h"
#include "ImageViewer/paneroimagesaver.h"
#include "ImageViewer/paneroimageviewer.h"

#include "Dialogs/paneromessage.h"
#include "JobMan/paneroactivity.h"
#include "JobMan/paneroundo.h"

#include <KIO/CopyJob>
#include <KLocalizedString>

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPointer>
#include <QSet>
#include <QtConcurrentRun>

#include <atomic>
#include <memory>

namespace
{
bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

QString fileName(const QString &path)
{
    return QFileInfo(path).fileName();
}

/// Two photos at a time: a large photo decoded takes a few hundred MB.
const int workers = 2;

struct Plan {
    bool created = false; ///< Panero made the folder
    QString error;
    QStringList targets; ///< per photo: the file to write
};

Plan plan(const QStringList &paths, const PaneroConvert::Settings &settings, const QString &folder)
{
    Plan result;
    const QFileInfo info(folder);
    if (!info.exists()) {
        if (!QDir().mkpath(folder)) {
            result.error = i18n("The folder %1 could not be made.", folder);
            return result;
        }
        result.created = true;
    } else if (!info.isDir() || !info.isWritable()) {
        result.error = i18n("Panero cannot save in %1.", folder);
        return result;
    }
    const bool taken = PaneroConvert::namesUseDateTaken(settings);
    QSet<QString> used; // the same name twice gets -2, -3 … (case-blind for FAT drives)
    const QDir dir(folder);
    for (int i = 0; i < paths.size(); ++i) {
        const QFileInfo file(paths.at(i));
        QDateTime when;
        if (taken)
            when = PaneroImageMetadata::captureForListing(file.absoluteFilePath(), file.size(), file.lastModified().toSecsSinceEpoch()).clockTime;
        const QString name = PaneroConvert::outputName(settings, file.absoluteFilePath(), i + 1, int(paths.size()), when, file.lastModified());
        const QFileInfo named(name);
        QString unique = name;
        for (int n = 2; used.contains(unique.toLower()); ++n)
            unique = named.completeBaseName() + QLatin1Char('-') + QString::number(n) + QLatin1Char('.') + named.suffix();
        used.insert(unique.toLower());
        result.targets.append(dir.filePath(unique));
    }
    return result;
}

struct Converted {
    QString path;
    QString written;
    QString refused; ///< "name: why"
};

Converted convert(const QString &path, const QString &target, const PaneroConvert::Settings &settings)
{
    Converted result;
    result.path = path;
    const auto refuse = [&result, &path](const QString &reason) {
        result.refused = i18nc("file name: reason", "%1: %2", fileName(path), reason);
        return result;
    };
    const auto source = PaneroImageSave::inspect(path, false);
    if (source.path.isEmpty())
        return refuse(QFileInfo::exists(path) ? i18n("it is in a network or cloud folder") : i18n("it is no longer there"));
    PaneroImageSave::Options options;
    options.path = target;
    options.format = PaneroConvert::outputFormat(settings, path);
    // PNG and TIFF take "quality" as their compression: their own default
    options.quality = options.format == "jpeg" || options.format == "webp" ? settings.quality : -1;
    options.keepMetadata = true;
    options.removeLocation = settings.removeLocation;
    options.resize = [settings](const QSize &size) {
        return PaneroConvert::outputSize(settings, size);
    };
    const auto saved = PaneroImageSave::save(source, options, PaneroEditRecipe(), false);
    if (!saved.error.isEmpty())
        return refuse(QString(saved.error).replace(QLatin1Char('\n'), QLatin1Char(' ')));
    result.written = saved.path;
    return result;
}

void undoConvert(const QStringList &written, const QString &folder, bool created)
{
    QList<QUrl> urls;
    for (const QString &file : written) {
        if (QFileInfo::exists(file))
            urls.append(QUrl::fromLocalFile(file));
    }
    const auto finish = [folder, created](const QString &error, int moved) {
        // the folder Panero made goes when nothing else is in it
        const bool removed = created && QDir().rmdir(folder);
        if (tracing())
            qInfo("ui: convert undone trashed=%d folder=%s%s", moved, removed ? "removed" : "kept", error.isEmpty() ? "" : " failed");
        if (!error.isEmpty())
            PaneroMessage::errorList(QApplication::activeWindow(), i18n("Undo could not move the new files to the Trash:"), {error},
                                     i18n("Undo Convert"));
        else if (auto *viewer = qobject_cast<PaneroImageViewer *>(QApplication::activeWindow()))
            viewer->showMessage(i18np("Convert undone: %1 new file is in the Trash.", "Convert undone: %1 new files are in the Trash.", moved));
    };
    if (urls.isEmpty()) {
        finish(QString(), 0);
        return;
    }
    auto *job = KIO::trash(urls, KIO::HideProgressInfo);
    QObject::connect(job, &KJob::result, qApp, [finish, urls](KJob *job) {
        finish(job->error() ? job->errorString() : QString(), job->error() ? 0 : int(urls.size()));
    });
}

/// The work; deletes itself when done.
class Run : public QObject
{
public:
    Run(QWidget *window, const QStringList &paths, const PaneroConvert::Settings &settings, const QString &folder)
        : QObject(qApp)
        , m_window(window)
        , m_paths(paths)
        , m_settings(settings)
        , m_folder(folder)
        , m_cancelled(std::make_shared<std::atomic_bool>(false))
    {
        static int runs = 0;
        m_key = QStringLiteral("photo-convert:%1").arg(++runs);
    }

    void start()
    {
        showProgress();
        auto *watcher = new QFutureWatcher<Plan>(this);
        connect(watcher, &QFutureWatcher<Plan>::finished, this, [this, watcher]() {
            m_plan = watcher->result();
            watcher->deleteLater();
            if (!m_plan.error.isEmpty()) {
                m_refused.append(m_plan.error);
                conclude();
                return;
            }
            for (int i = 0; i < workers; ++i)
                next();
        });
        const QStringList paths = m_paths;
        const auto settings = m_settings;
        const QString folder = m_folder;
        watcher->setFuture(QtConcurrent::run([paths, settings, folder]() {
            return plan(paths, settings, folder);
        }));
    }

private:
    void showProgress()
    {
        PaneroActivityTransfer transfer;
        transfer.key = m_key;
        transfer.name = i18np("Converting %1 photo into %2", "Converting %1 photos into %2", m_paths.size(), QDir(m_folder).dirName());
        transfer.source = QStringLiteral("files");
        transfer.percent = int(100 * m_done / qMax(1, int(m_paths.size())));
        transfer.filesDone = m_done;
        transfer.filesTotal = m_paths.size();
        const auto cancelled = m_cancelled;
        transfer.cancel = [cancelled]() {
            *cancelled = true;
        };
        PaneroActivity::self()->setTransfer(transfer);
    }

    void next()
    {
        if (*m_cancelled || m_next >= m_paths.size()) {
            if (m_running == 0)
                conclude();
            return;
        }
        const int index = m_next++;
        ++m_running;
        const QString path = m_paths.at(index);
        const QString target = m_plan.targets.at(index);
        const auto settings = m_settings;
        auto *watcher = new QFutureWatcher<Converted>(this);
        connect(watcher, &QFutureWatcher<Converted>::finished, this, [this, watcher]() {
            const Converted result = watcher->result();
            watcher->deleteLater();
            --m_running;
            ++m_done;
            if (result.refused.isEmpty()) {
                m_written.append(result.written);
                if (tracing())
                    qInfo("ui: convert wrote %s", qPrintable(fileName(result.written)));
            } else {
                m_refused.append(result.refused);
            }
            showProgress();
            next();
        });
        watcher->setFuture(QtConcurrent::run([path, target, settings]() {
            return convert(path, target, settings);
        }));
    }

    void conclude()
    {
        if (m_concluded)
            return;
        m_concluded = true;
        PaneroActivity::self()->removeTransfer(m_key);
        const bool cancelled = *m_cancelled && m_done < m_paths.size();
        const int written = int(m_written.size());
        if (tracing())
            qInfo("ui: convert done written=%d refused=%d%s", written, int(m_refused.size()), cancelled ? " cancelled" : "");
        if (written > 0) {
            const QStringList files = m_written;
            const QString folder = m_folder;
            const bool created = m_plan.created;
            const QString text = written == 1 ? i18nc("@action undo", "Und&o: Convert %1", fileName(files.first()))
                                               : i18nc("@action undo", "Und&o: Convert %1 Photos", written);
            PaneroUndo::self()->recordCommand(text, [files, folder, created]() {
                undoConvert(files, folder, created);
            });
        } else if (m_plan.created) {
            QDir().rmdir(m_folder); // nothing went into it
        }

        PaneroActivityEntry entry;
        entry.action = PaneroActivityEntry::Created;
        entry.name = written == 1 ? fileName(m_written.first()) : i18np("%1 photo", "%1 photos", written);
        entry.multiple = written > 1;
        entry.source = QStringLiteral("files");
        entry.when = QDateTime::currentDateTime();
        entry.where = i18nc("history: folder", "in %1", QDir(m_folder).dirName());
        entry.show = QUrl::fromLocalFile(written == 1 ? m_written.first() : m_folder);
        entry.result = cancelled ? PaneroActivityEntry::Canceled : written == 0 ? PaneroActivityEntry::Failed : PaneroActivityEntry::Done;
        entry.detail = m_refused.join(QLatin1Char('\n'));
        PaneroActivity::self()->record(entry);

        if (auto *viewer = qobject_cast<PaneroImageViewer *>(m_window.data())) {
            QString message = written == 0 ? i18n("No photo was converted.")
                                            : i18np("%1 photo converted into %2.", "%1 photos converted into %2.", written, QDir(m_folder).dirName());
            if (cancelled)
                message = i18n("Stopped.") + QLatin1Char(' ') + message;
            viewer->showMessage(message);
        }
        if (!m_refused.isEmpty())
            PaneroMessage::errorList(m_window ? m_window.data() : QApplication::activeWindow(),
                                     i18np("This photo was not converted:", "These photos were not converted:", m_refused.size()), m_refused,
                                     i18n("Convert & Resize"));
        deleteLater();
    }

    QPointer<QWidget> m_window;
    const QStringList m_paths;
    const PaneroConvert::Settings m_settings;
    const QString m_folder;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    QString m_key;
    Plan m_plan;
    int m_next = 0;
    int m_running = 0;
    int m_done = 0;
    bool m_concluded = false;
    QStringList m_written;
    QStringList m_refused;
};
}

void PaneroPhotoConvert::start(QWidget *window, const QStringList &paths, const PaneroConvert::Settings &settings, const QString &folder)
{
    if (paths.isEmpty() || folder.isEmpty())
        return;
    if (tracing())
        qInfo("ui: convert started photos=%d folder=%s settings=%s", int(paths.size()), qPrintable(QDir(folder).dirName()),
              qPrintable(settings.toString()));
    auto *run = new Run(window, paths, settings, folder);
    run->start();
}
