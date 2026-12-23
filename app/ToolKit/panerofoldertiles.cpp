/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerofoldertiles.h"

#include "../FileSystem/paneroslowpaths.h"
#include "panerofolderlist.h"

#include <KFileItem>
#include <KIO/PreviewJob>

#include <QApplication>
#include <QMimeDatabase>
#include <QPainter>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTextLayout>
#include <QTimer>
#include <QUrl>

#include <sys/stat.h>

namespace
{
constexpr int Chunk = 40; ///< files asked for at once: what is on the screen changes quickly
constexpr qint64 CloudLimit = 32 * 1024 * 1024; ///< as in the panels (D-030)

/// The panels' steps (KrView::thumbnailSizes)
const QVector<int> &sizes()
{
    static const QVector<int> all = {48, 56, 64, 72, 80, 96, 112, 128, 144, 160, 192, 224, 256, 320, 384};
    return all;
}

/// The picture on top, two lines of the whole name below, as the panels' tiles.
class Tile : public QStyledItemDelegate
{
public:
    explicit Tile(PaneroFolderTiles *view)
        : QStyledItemDelegate(view)
        , m_view(view)
    {
    }

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return m_view->gridSize() - QSize(2 * m_view->spacing(), 2 * m_view->spacing());
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const QString name = index.data(Qt::EditRole).toString();
        const QRect r = option.rect;
        painter->save();
        painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const bool selected = option.state & QStyle::State_Selected;
        const QPalette::ColorGroup group = option.state & QStyle::State_Active ? QPalette::Active : QPalette::Inactive;
        const QColor accent = option.palette.color(group, QPalette::Highlight);
        if (selected || option.state & QStyle::State_MouseOver) {
            QColor fill = accent;
            fill.setAlphaF(selected ? 0.28 : 0.10);
            painter->setPen(Qt::NoPen);
            painter->setBrush(fill);
            painter->drawRoundedRect(QRectF(r).adjusted(1, 1, -1, -1), 5, 5);
        }
        if (option.state & QStyle::State_HasFocus) { // where the keyboard is
            painter->setPen(QPen(accent, 1.5));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(QRectF(r).adjusted(1.5, 1.5, -1.5, -1.5), 5, 5);
        }

        const int side = m_view->thumbnailSize();
        const QRect area(r.left() + (r.width() - side) / 2, r.top() + 6, side, side);
        const QPixmap picture = m_view->thumbnail(name);
        if (picture.isNull()) {
            index.data(Qt::DecorationRole).value<QIcon>().paint(painter, area);
        } else {
            QSizeF size = QSizeF(picture.size()) / picture.devicePixelRatio();
            if (size.width() > side || size.height() > side)
                size.scale(side, side, Qt::KeepAspectRatio);
            const QPointF at(area.left() + (side - size.width()) / 2, area.top() + (side - size.height()) / 2);
            painter->drawPixmap(QRectF(at, size), picture, QRectF(picture.rect()));
        }

        const QRect text(r.left() + 4, area.bottom() + 4, r.width() - 8, r.bottom() - area.bottom() - 6);
        painter->setPen(option.palette.color(group, QPalette::Text));
        painter->setFont(option.font);
        const QFontMetrics &metrics = option.fontMetrics;
        QTextLayout layout(name, option.font);
        QTextOption wrap(Qt::AlignHCenter);
        wrap.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(wrap);
        layout.beginLayout();
        const int lines = qMax(1, text.height() / metrics.lineSpacing());
        for (int i = 0; i < lines; ++i) {
            QTextLine line = layout.createLine();
            if (!line.isValid())
                break;
            line.setLineWidth(text.width());
            const QString part = i == lines - 1 ? metrics.elidedText(name.mid(line.textStart()), Qt::ElideRight, text.width())
                                                : name.mid(line.textStart(), line.textLength());
            painter->drawText(QRect(text.left(), text.top() + i * metrics.lineSpacing(), text.width(), metrics.lineSpacing()),
                              Qt::AlignHCenter | Qt::AlignTop | Qt::TextSingleLine, part);
        }
        layout.endLayout();
        painter->restore();
    }

private:
    PaneroFolderTiles *m_view;
};
}

PaneroFolderTiles::PaneroFolderTiles(PaneroFolderList *files, QWidget *parent)
    : QListView(parent)
    , m_files(files)
    , m_rest(new QTimer(this))
{
    setModel(files);
    setViewMode(QListView::IconMode);
    setFlow(QListView::LeftToRight);
    setWrapping(true);
    setResizeMode(QListView::Adjust);
    setMovement(QListView::Static);
    setUniformItemSizes(true);
    setSpacing(4);
    setSelectionBehavior(QAbstractItemView::SelectRows); // one selection with the list of the columns
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setMouseTracking(true);
    setItemDelegate(new Tile(this));
    setThumbnailSize(DefaultSize);
    m_rest->setSingleShot(true);
    m_rest->setInterval(120);
    connect(m_rest, &QTimer::timeout, this, &PaneroFolderTiles::request);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, &PaneroFolderTiles::later);
    connect(files, &PaneroFolderList::modelReset, this, [this]() {
        if (m_folder != m_files->folder()) {
            stop();
            m_thumbnails.clear();
            m_folder = m_files->folder();
        }
        later();
    });
}

PaneroFolderTiles::~PaneroFolderTiles()
{
    stop();
}

void PaneroFolderTiles::setThumbnailSize(int size)
{
    size = qBound(sizes().first(), size, sizes().last());
    const QFontMetrics metrics(font());
    setIconSize(QSize(size, size));
    // the panels' tile (KrInterThumbnailView::updateGridSize)
    setGridSize(QSize(qMax(size + 24, metrics.averageCharWidth() * 14), size + 2 * metrics.lineSpacing() + 16 + 2 * spacing() + 2));
    // pictures of another size: asked for again, the old ones stay until then
    stop();
    for (Thumbnail &thumbnail : m_thumbnails)
        thumbnail.modified = -2;
    later();
}

bool PaneroFolderTiles::zoom(int direction)
{
    int next = 0;
    if (direction > 0) {
        for (int size : sizes()) {
            if (size > thumbnailSize()) {
                next = size;
                break;
            }
        }
    } else {
        for (int size : sizes()) {
            if (size < thumbnailSize())
                next = size;
        }
    }
    if (!next)
        return false;
    setThumbnailSize(next);
    return true;
}

QPixmap PaneroFolderTiles::thumbnail(const QString &name) const
{
    return m_thumbnails.value(name).picture;
}

void PaneroFolderTiles::showEvent(QShowEvent *event)
{
    QListView::showEvent(event);
    later();
}

void PaneroFolderTiles::resizeEvent(QResizeEvent *event)
{
    QListView::resizeEvent(event);
    later();
}

void PaneroFolderTiles::later()
{
    if (isVisible())
        m_rest->start();
}

void PaneroFolderTiles::stop()
{
    if (m_job)
        m_job->kill();
    m_job = nullptr;
}

void PaneroFolderTiles::keep(const QString &name, const QPixmap &picture)
{
    const PaneroFolderList::Entry *entry = m_files->find(name);
    if (!entry)
        return;
    m_thumbnails.insert(name, Thumbnail{entry->modified, entry->size, picture});
    viewport()->update();
}

void PaneroFolderTiles::request()
{
    if (!isVisible() || m_job)
        return; // the end of the running job asks again
    const QString mount = PaneroSlowPaths::isSlowPath(m_folder) ? PaneroSlowPaths::mountRoot(m_folder) : QString();
    const bool slow = PaneroSlowPaths::isSlowPath(m_folder);
    if (slow && !PaneroSlowPaths::isCloudRoot(mount))
        return; // a phone or a network drive
    const QMimeDatabase types;
    KFileItemList wanted;
    const QRect screen = viewport()->rect();
    for (int row = 0; row < m_files->rowCount() && wanted.size() < (slow ? 1 : Chunk); ++row) {
        const QModelIndex index = m_files->index(row, 0);
        const QRect place = visualRect(index);
        if (place.top() > screen.bottom())
            break;
        const PaneroFolderList::Entry *entry = m_files->entry(index);
        if (!entry || entry->dir || place.bottom() < screen.top())
            continue;
        const auto known = m_thumbnails.constFind(entry->name);
        if (known != m_thumbnails.constEnd() && known->modified == entry->modified && known->size == entry->size)
            continue;
        const QString type = types.mimeTypeForFile(entry->name, QMimeDatabase::MatchExtension).name(); // the name only
        if (type == QLatin1String("application/octet-stream")
            || (slow && (!type.startsWith(QLatin1String("image/")) || entry->size > CloudLimit))) {
            m_thumbnails.insert(entry->name, Thumbnail{entry->modified, entry->size, QPixmap()});
            continue;
        }
        // with its type: KFileItem does not read the file to find it
        wanted.append(KFileItem(QUrl::fromLocalFile(m_files->path(index)), type, S_IFREG));
    }
    if (wanted.isEmpty())
        return;
    const qreal ratio = devicePixelRatioF();
    const QStringList programs = KIO::PreviewJob::availablePlugins();
    auto *job = new KIO::PreviewJob(wanted, iconSize() * ratio, &programs);
    m_job = job;
    job->setScaleType(KIO::PreviewJob::ScaledAndCached);
    job->setUiDelegate(nullptr); // no message for a file that has no picture
    connect(job, &KIO::PreviewJob::gotPreview, this, [this, ratio](const KFileItem &item, const QPixmap &picture) {
        QPixmap sharp = picture;
        sharp.setDevicePixelRatio(ratio);
        keep(item.url().fileName(), sharp);
    });
    connect(job, &KIO::PreviewJob::failed, this, [this](const KFileItem &item) {
        keep(item.url().fileName(), QPixmap());
    });
    connect(job, &KJob::result, this, [this, wanted]() {
        m_job = nullptr;
        // a file the job said nothing about is not asked for again
        int pictures = 0;
        for (const KFileItem &item : wanted) {
            const QString name = item.url().fileName();
            const PaneroFolderList::Entry *entry = m_files->find(name);
            if (entry && m_thumbnails.value(name, Thumbnail{-3, 0, QPixmap()}).modified != entry->modified)
                keep(name, thumbnail(name));
            pictures += int(!thumbnail(name).isNull());
        }
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: chooser thumbnails %d of %d", pictures, int(wanted.size()));
        later();
    });
}
