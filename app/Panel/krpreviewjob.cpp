/*
    SPDX-FileCopyrightText: 2009 Jan Lepper <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2009-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "krpreviewjob.h"
#include "../ToolKit/paneroimagefile.h"

#include "krpreviews.h"
#include "PanelView/krview.h"
#include "PanelView/krviewitem.h"
#include "../FileSystem/fileitem.h"
#include "../FileSystem/paneroslowpaths.h"
#include "../icon.h"
#include "../defaults.h"
#include "../../plugins/krarc/paneroarchivebus.h"
#include "../ImageViewer/paneroimageviewer.h"
#include "../ImageViewer/panerothumbnailjob.h"
#include "../Tools/panerotools.h"

#include <stdio.h>

// QtWidgets
#include <QWidget>
#include <QDirIterator>
#include <QImageReader>
#include <QMimeDatabase>
#include <QPainter>
#include <QPainterPath>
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
    if(!_job && !_folderJob && !_ownJob)
        _timer.start();
}

void KrPreviewJob::removeItem(KrViewItem *item)
{
    setTotalAmount(KJob::Files, totalAmount(KJob::Files) - _scheduled.removeAll(item));
    if(_job || _folderJob || _ownJob) {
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
    auto *watcher = new QFutureWatcher<QList<QImage>>(this);
    _folderJob = watcher;
    _cancelFolder = std::make_shared<std::atomic_bool>(false);
    const auto cancelled = _cancelFolder;
    connect(watcher, &QFutureWatcher<QList<QImage>>::finished, this, [this, watcher, item, size]() {
        const QList<QImage> photos = watcher->result();
        _folderJob = nullptr;
        _cancelFolder.reset();
        watcher->deleteLater();
        QPixmap preview;
        if (!photos.isEmpty()) {
            auto *file = const_cast<FileItem *>(item->getFileItem());
            preview = Icon(file->getIcon(), Icon(QStringLiteral("inode-directory"))).pixmap(size);
            QPainter painter(&preview);
            painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
            const qreal ratio = preview.devicePixelRatio();
            const qreal w = preview.width() / ratio;
            const qreal h = preview.height() / ratio;
            const auto drawPhoto = [&](const QImage &photo, const QRectF &frame) {
                const qreal radius = w * 0.025;
                const qreal scale = qMax(frame.width() / photo.width(), frame.height() / photo.height());
                const QSizeF crop(frame.width() / scale, frame.height() / scale);
                const QRectF source((photo.width() - crop.width()) / 2, (photo.height() - crop.height()) / 2,
                                    crop.width(), crop.height());
                QPainterPath clip;
                clip.addRoundedRect(frame, radius, radius);
                painter.save();
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(0, 0, 0, 44));
                painter.drawRoundedRect(frame.translated(0, w * 0.018), radius, radius);
                painter.setClipPath(clip);
                painter.drawImage(frame, photo, source);
                painter.restore();
            };
            if (photos.size() > 1) {
                drawPhoto(photos.at(1), QRectF(w * 0.49, h * 0.43, w * 0.36, h * 0.35));
                drawPhoto(photos.first(), QRectF(w * 0.14, h * 0.48, w * 0.53, h * 0.38));
            } else {
                drawPhoto(photos.first(), QRectF(w * 0.17, h * 0.45, w * 0.66, h * 0.40));
            }
        }
        finishItem(item, preview);
        if (_scheduled.isEmpty())
            emitResult();
        else
            _timer.start();
    });
    watcher->setFuture(QtConcurrent::run([path, size, cancelled]() {
        QList<QImage> photos;
        QDirIterator files(path, QDir::Files | QDir::NoSymLinks | QDir::Readable);
        const QMimeDatabase mime;
        const int photoLimit = size >= 112 ? 2 : 1;
        for (int scanned = 0; scanned < 512 && !*cancelled && photos.size() < photoLimit && files.hasNext(); ++scanned) {
            const QString file = files.next();
            const QMimeType type = mime.mimeTypeForFile(file, QMimeDatabase::MatchExtension);
            if (!type.name().startsWith(QLatin1String("image/")) || files.fileInfo().size() > 32 * 1024 * 1024)
                continue;
            QImageReader reader(file);
            paneroPrepareReader(reader, file);
            const QSize dimensions = reader.size();
            if (dimensions.isEmpty() || qint64(dimensions.width()) * dimensions.height() > 48 * 1024 * 1024)
                continue;
            const QSize scaled = dimensions.scaled(size * 2, size * 2, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
            reader.setScaledSize(dimensions.boundedTo(scaled));
            reader.setAutoTransform(true);
            const QImage image = reader.read();
            if (!image.isNull())
                photos.append(image);
        }
        return photos;
    }));
}

bool KrPreviewJob::ownThumbnails()
{
#ifdef Q_OS_WIN
    return true;
#else
    return qEnvironmentVariableIsSet("PANERO_OWN_THUMBNAILS");
#endif
}

PaneroThumbnailJob *KrPreviewJob::startThumbnails(const KFileItemList &files, int size, QWidget *parent)
{
    QVector<PaneroThumbnailJob::File> list;
    for (const KFileItem &file : files)
        list.append({file.isDir() ? QString() : file.url().toLocalFile(), file.mimetype()});
    PaneroThumbnailJob::Engines engines{nullptr, nullptr};
    if (PaneroThumbnailJob::needsMedia(list))
        engines.media = PaneroImageViewer::mediaProvider();
    if (PaneroThumbnailJob::needsPages(list))
        engines.pages = PaneroTools::self()->pageRenderer(QStringLiteral("pdf"));
    return new PaneroThumbnailJob(list, size, parent->devicePixelRatioF(), engines, parent);
}

void KrPreviewJob::startOwnPreviews(int size)
{
    KFileItemList files;
    QVector<KrViewItem *> items;
    // four at a time: the other cores are for the rest of Panero
    for (KrViewItem *item : qAsConst(_scheduled)) {
        auto *file = const_cast<FileItem *>(item->getFileItem()); // getMime() caches
        if (items.size() == 4 || (!items.isEmpty() && file->isDir() && size >= 48))
            break;
        files.append(KFileItem(file->getUrl(), file->getMime(), file->getMode()));
        items.append(item);
    }
    _ownJob = startThumbnails(files, size, _parent->_view->widget());
    connect(_ownJob, &PaneroThumbnailJob::made, this, [this, items](int index, const QImage &image) {
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            fprintf(stderr, "ui: own thumbnail %s %s\n", image.isNull() ? "none" : "made", qPrintable(items.at(index)->getFileItem()->getName()));
        finishItem(items.at(index), QPixmap::fromImage(image));
    });
    connect(_ownJob, &PaneroThumbnailJob::finished, this, [this]() {
        _ownJob->deleteLater();
        _ownJob = nullptr;
        if (_scheduled.isEmpty())
            emitResult();
        else
            _timer.start();
    });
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
    if (ownThumbnails()) {
        startOwnPreviews(size);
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
    _job->setScaleType(KIO::PreviewJob::ScaledAndCached);
    _job->addMetaData(QLatin1String(PaneroArchiveBus::MayAsk), QStringLiteral("0")); // nobody asked for these pictures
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
    delete _ownJob;
    _ownJob = nullptr;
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
