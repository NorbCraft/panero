/*
    SPDX-FileCopyrightText: 2009 Jan Lepper <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2009-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "krpreviews.h"
#include "PanelView/krinterthumbnailview.h"
#include "../FileSystem/paneroslowpaths.h"
#ifdef Q_OS_WIN
#include "../FileSystem/panerocloudfiles.h"
#endif
#include "krpreviewjob.h"

#include "krcolorcache.h"
#include "PanelView/krview.h"
#include "PanelView/krviewitem.h"
#include "../FileSystem/fileitem.h"
#include "../defaults.h"

#include <stdio.h>

#define ASSERT(what) if(!(what)) abort();


KrPreviews::KrPreviews(KrView *view) :  _job(nullptr), _view(view)
{
    _dim = KrColorCache::getColorCache().getDimSettings(_dimColor, _dimFactor);
    connect(&KrColorCache::getColorCache(), &KrColorCache::colorsRefreshed, this, &KrPreviews::slotRefreshColors);
}

KrPreviews::~KrPreviews()
{
    clear();
}

void KrPreviews::clear()
{
    _updatePending = false;
    if(_job) {
        _job->kill(KJob::EmitResult);
        _job = nullptr;
    }
    _previews.clear();
    _previewsInactive.clear();
}

void KrPreviews::update()
{
    if (_job && !_view->isVeryLarge()) {
        _updatePending = true;
        return;
    }
    // (in a very large folder what the view has come to is added to the running job)
    const QList<KrViewItem *> items = _view->previewItems();
    for (KrViewItem *item : items) {
        if (!_previews.contains(item->getFileItem()))
            updatePreview(item);
    }
}

void KrPreviews::updateSoon()
{
    if (_updateSoon)
        return;
    _updateSoon = true;
    QTimer::singleShot(0, this, [this]() {
        _updateSoon = false;
        update();
    });
}

void KrPreviews::deletePreview(KrViewItem *item)
{
    if(_job) {
        _job->removeItem(item);
    }
    removePreview(item->getFileItem());
}

void KrPreviews::updatePreview(KrViewItem *item)
{
    const QUrl url = item->getFileItem()->getUrl();
#ifdef Q_OS_WIN
    // Panero: no previews of cloud placeholders (making one downloads the file, D-020)
    if (url.isLocalFile() && PaneroCloudFiles::avoidReading(url.toLocalFile()))
        return;
#else
    if (url.isLocalFile() && PaneroSlowPaths::isSlowPath(url.toLocalFile())) {
        // D-030: explicitly choosing Thumbnail View allows visible cloud
        // images to download. Details, network shares and directories keep icons.
        const auto *file = item->getFileItem();
        if (!dynamic_cast<KrInterThumbnailView *>(_view) || file->isDir()
            || !PaneroSlowPaths::isCloudRoot(PaneroSlowPaths::mountRoot(url.toLocalFile()))
            || !_view->widget()->rect().intersects(item->itemRect())
            || file->getSize() > 32 * 1024 * 1024
            || !const_cast<FileItem *>(file)->getMime().startsWith(QLatin1String("image/")))
            return;
    }
#endif
    if(!_job) {
        _job = new KrPreviewJob(this);
        connect(_job, &KrPreviewJob::result, this, &KrPreviews::slotJobResult);
        _view->op()->emitPreviewJobStarted(_job);
    }
    _job->scheduleItem(item);
}

bool KrPreviews::getPreview(const FileItem *file, QPixmap &pixmap, bool active)
{
    if(active || !_dim)
        pixmap = _previews.value(file);
    else
        pixmap = _previewsInactive.value(file);

    return !pixmap.isNull();
}

void KrPreviews::slotJobResult(KJob *job)
{
    (void) job;
    _job = nullptr;
    if (_updatePending) {
        _updatePending = false;
        QTimer::singleShot(0, this, [this]() { update(); });
    }
}

void KrPreviews::slotRefreshColors()
{
    clear();
    _dim = KrColorCache::getColorCache().getDimSettings(_dimColor, _dimFactor);
    update();
}

void KrPreviews::addPreview(const FileItem *file, const QPixmap &preview)
{
    QPixmap active, inactive;

    if(preview.isNull()) {
        active = KrView::getIcon(const_cast<FileItem *>(file), true, _view->fileIconSize());
        if(_dim)
            inactive = KrView::getIcon(const_cast<FileItem *>(file), false, _view->fileIconSize());
    } else {
        active = KrView::processIcon(preview, false, _dimColor, _dimFactor, file->isSymLink());
        if(_dim)
            inactive = KrView::processIcon(preview, true, _dimColor, _dimFactor, file->isSymLink());
    }

    _previews.insert(file, active);
    if(_dim)
        _previewsInactive.insert(file, inactive);
}

void KrPreviews::removePreview(const FileItem *file)
{
    _previews.remove(file);
    _previewsInactive.remove(file);
}
