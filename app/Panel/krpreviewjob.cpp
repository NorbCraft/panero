/*
    SPDX-FileCopyrightText: 2009 Jan Lepper <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2009-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "krpreviewjob.h"

#include "krpreviews.h"
#include "PanelView/krview.h"
#include "PanelView/krviewitem.h"
#include "../FileSystem/fileitem.h"
#include "../FileSystem/paneroslowpaths.h"
#include "../icon.h"
#include "../defaults.h"

#include <stdio.h>

// QtWidgets
#include <QWidget>
#include <QDirIterator>
#include <QImageReader>
#include <QMimeDatabase>
#include <QPainter>
#include <QtConcurrentRun>

#define ASSERT(what) if(!(what)) abort();

// how much items to process by a single job
// view becomes unresponsive during load if set too high
#define MAX_CHUNK_SIZE 50


KrPreviewJob::KrPreviewJob(KrPreviews *parent) : _job(nullptr), _parent(parent)
{
    _timer.setSingleShot(true);
    _timer.setInterval(0);
    connect(&_timer, &QTimer::timeout, this, &KrPreviewJob::slotStartJob);
}

KrPreviewJob::~KrPreviewJob()
{
    doKill();
}

void KrPreviewJob::scheduleItem(KrViewItem *item)
{
    if(!_scheduled.contains(item)) {
        _scheduled.append(item);
        setTotalAmount(KJob::Files, totalAmount(KJob::Files) + 1);
    }
    if(!_job && !_folderJob)
        _timer.start();
}

void KrPreviewJob::removeItem(KrViewItem *item)
{
    setTotalAmount(KJob::Files, totalAmount(KJob::Files) - _scheduled.removeAll(item));
    if(_job || _folderJob) {
        doKill();
        if(!_scheduled.isEmpty())
            _timer.start();
    }
    if(_scheduled.isEmpty())
        emitResult();
}

void KrPreviewJob::slotFailed(const KFileItem & item)
{
    slotGotPreview(item, QPixmap());
}

void KrPreviewJob::slotGotPreview(const KFileItem & item, const QPixmap & preview)
{
    KrViewItem *vi = _hash[item];
    ASSERT(vi);
    finishItem(vi, preview);
}

void KrPreviewJob::finishItem(KrViewItem *vi, const QPixmap &preview)
{
    _scheduled.removeOne(vi);

    const FileItem *file = vi->getFileItem();
    _parent->addPreview(file, preview);
    vi->redraw();

    setProcessedAmount(KJob::Files, processedAmount(KJob::Files) + 1);
    emitPercent(processedAmount(KJob::Files), totalAmount(KJob::Files));
}

void KrPreviewJob::startFolderPreview(KrViewItem *item, int size)
{
    const QString path = item->getFileItem()->getUrl().toLocalFile();
    auto *watcher = new QFutureWatcher<FolderTiles>(this);
    _folderJob = watcher;
    _cancelFolder = std::make_shared<std::atomic_bool>(false);
    const auto cancelled = _cancelFolder;
    connect(watcher, &QFutureWatcher<FolderTiles>::finished, this, [this, watcher, item, size]() {
        const FolderTiles tiles = watcher->result();
        _folderJob = nullptr;
        _cancelFolder.reset();
        watcher->deleteLater();
        QPixmap preview;
        if (!tiles.isEmpty()) {
            auto *file = const_cast<FileItem *>(item->getFileItem());
            preview = Icon(file->getIcon(), Icon(QStringLiteral("inode-directory"))).pixmap(size);
            QPainter painter(&preview);
            const qreal ratio = preview.devicePixelRatio();
            const int tile = qMax(10, qRound(preview.width() / ratio * .24));
            int x = qRound(preview.width() / ratio - tile * tiles.size()) / 2;
            const int y = qRound(preview.height() / ratio * .60);
            for (const auto &entry : tiles) {
                const QRect card(x, y, tile + 1, tile + 1);
                painter.fillRect(card, Qt::white);
                const QRect inset = card.adjusted(1, 1, -1, -1);
                if (entry.first.isNull()) {
                    Icon(entry.second, Icon(QStringLiteral("unknown"))).paint(&painter, inset);
                } else {
                    const QImage image = entry.first.scaled(inset.size() * ratio, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    const QSize display = image.size() / ratio;
                    const QRect target(inset.center() - QPoint(display.width() / 2, display.height() / 2), display);
                    painter.drawImage(target, image);
                }
                x += tile;
            }
        }
        finishItem(item, preview);
        if (_scheduled.isEmpty())
            emitResult();
        else
            _timer.start();
    });
    watcher->setFuture(QtConcurrent::run([path, cancelled]() {
        FolderTiles tiles;
        QDirIterator files(path, QDir::Files | QDir::NoSymLinks | QDir::Readable);
        const QMimeDatabase mime;
        while (!*cancelled && tiles.size() < 3 && files.hasNext()) {
            const QString file = files.next();
            const QMimeType type = mime.mimeTypeForFile(file, QMimeDatabase::MatchExtension);
            QImage image;
            if (type.name().startsWith(QLatin1String("image/")) && files.fileInfo().size() <= 32 * 1024 * 1024) {
                QImageReader reader(file);
                const QSize dimensions = reader.size();
                if (dimensions.isValid() && qint64(dimensions.width()) * dimensions.height() <= 48 * 1024 * 1024) {
                    reader.setScaledSize(dimensions.scaled(128, 128, Qt::KeepAspectRatio));
                    reader.setAutoTransform(true);
                    image = reader.read();
                }
            }
            tiles.append(qMakePair(image, type.iconName()));
        }
        return tiles;
    }));
}

void KrPreviewJob::slotStartJob()
{
    ASSERT(_job == nullptr);
    ASSERT(!_scheduled.isEmpty());

    _hash.clear();
    const auto slow = [](KrViewItem *item) {
        const QUrl url = item->getFileItem()->getUrl();
        return url.isLocalFile() && PaneroSlowPaths::isSlowPath(url.toLocalFile());
    };
    const auto folder = [](KrViewItem *item) {
        const FileItem *file = item->getFileItem();
        return file->isDir() && file->getUrl().isLocalFile();
    };
    const QRect viewport = _parent->_view->widget()->rect();
    for (auto it = _scheduled.begin(); it != _scheduled.end();) {
        if (slow(*it) && !viewport.intersects((*it)->itemRect())) {
            it = _scheduled.erase(it);
            setTotalAmount(KJob::Files, totalAmount(KJob::Files) - 1);
        } else {
            ++it;
        }
    }
    if (_scheduled.isEmpty()) {
        emitResult();
        return;
    }
    sort();

    int size = _parent->_view->fileIconSize();
    if (folder(_scheduled.first()) && !slow(_scheduled.first()) && size >= 48) {
        startFolderPreview(_scheduled.first(), size);
        return;
    }

    KFileItemList list;
    const int chunkSize = slow(_scheduled.first()) ? 1 : MAX_CHUNK_SIZE;
    for(int i = 0; i < _scheduled.count() && i < chunkSize; i++) {
        if (i > 0 && (slow(_scheduled[i]) || (folder(_scheduled[i]) && size >= 48)))
            break;
        // Panero: pass the type Panero already knows; with none, KFileItem reads
        // the start of every file again in the GUI thread to find it
        auto *file = const_cast<FileItem *>(_scheduled[i]->getFileItem()); // getMime() caches
        KFileItem fi(file->getUrl(), file->getMime(), file->getMode());
        list.append(fi);
        _hash.insert(fi, _scheduled[i]);
    }
    QStringList allPlugins = KIO::PreviewJob::availablePlugins();
    _job = new KIO::PreviewJob(list, QSize(size, size), &allPlugins);
    _job->setOverlayIconAlpha(0);
    _job->setOverlayIconSize(0);
    _job->setScaleType(KIO::PreviewJob::ScaledAndCached);
    connect(_job, &KIO::PreviewJob::gotPreview, this, &KrPreviewJob::slotGotPreview);
    connect(_job, &KIO::PreviewJob::failed, this, &KrPreviewJob::slotFailed);
    connect(_job, &KIO::PreviewJob::result, this, &KrPreviewJob::slotJobResult);
}

void KrPreviewJob::slotJobResult(KJob *job)
{
    (void) job;

    if(!disconnect(_job, nullptr, this, nullptr))
        abort();

    _job = nullptr;
    _hash.clear();

    if(_scheduled.isEmpty())
        emitResult();
    else
         _timer.start();
}

// move currently visible items to beginning of the list
void KrPreviewJob::sort()
{
    for(int i = 0, visible_end = 0; i < _scheduled.count(); i++) {
        KrViewItem *item = _scheduled[i];
        if(_parent->_view->widget()->rect().intersects(item->itemRect())) {
            if(i != visible_end)
                _scheduled.move(i, visible_end);
            visible_end++;
        }
    }
}

bool KrPreviewJob::doKill()
{
    _timer.stop();
    if (_folderJob) {
        *_cancelFolder = true;
        _folderJob->disconnect(this);
        _folderJob->deleteLater();
        _folderJob = nullptr;
        _cancelFolder.reset();
    }
    if(_job) {
        if(!disconnect(_job, nullptr, this, nullptr))
            abort();
        if(!_job->kill())
            abort();
        _job = nullptr;
    }
    _hash.clear();
    return true;
}
