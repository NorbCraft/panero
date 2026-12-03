/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerothumbstrip.h"
#include "paneroimagedecoder.h"
#include "panerothumbnailcache.h"
#include "../FileSystem/paneroslowpaths.h"

#include <QAbstractListModel>
#include <QApplication>
#include <QCache>
#include <QFileInfo>
#include <QIcon>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSet>
#include <QStyledItemDelegate>
#include <QStyleOptionButton>
#include <QTimer>
#include <QtConcurrentRun>

#include <functional>

namespace
{
constexpr int Cell = 76; // square thumbnail, logical pixels
constexpr int Gap = 6;

/// The centre square of @p image, so thumbnails fill their cell.
QImage squareCrop(const QImage &image)
{
    const int side = qMin(image.width(), image.height());
    return image.copy((image.width() - side) / 2, (image.height() - side) / 2, side, side);
}

class Thumbnails : public QAbstractListModel
{
public:
    /// @p visible tells whether a row is on screen (or close to it).
    Thumbnails(const QStringList &paths, const std::function<bool(int)> &visible, QObject *parent)
        : QAbstractListModel(parent)
        , m_paths(paths)
        , m_visible(visible)
    {
        // Square thumbnails at the screen's resolution, about 32 MB at most.
        m_pixmaps.setMaxCost(32 * 1024);
        connect(&m_watcher, &QFutureWatcher<QImage>::finished, this, [this]() {
            const QString path = m_active;
            m_active.clear();
            m_requested.remove(path);
            const QImage image = m_watcher.result();
            if (image.isNull()) {
                m_unavailable.insert(path);
            } else {
                const qreal ratio = qApp->devicePixelRatio();
                QPixmap pixmap = QPixmap::fromImage(squareCrop(image).scaled(QSize(Cell, Cell) * ratio, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
                pixmap.setDevicePixelRatio(ratio);
                m_pixmaps.insert(path, new QPixmap(pixmap), pixmap.width() * pixmap.height() * 4 / 1024 + 1);
            }
            changed(path);
            loadNext();
        });
    }

    int rowCount(const QModelIndex &parent) const override
    {
        return parent.isValid() ? 0 : m_paths.size();
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid())
            return {};

        const QString &path = m_paths.at(index.row());
        if (role == Qt::CheckStateRole && !m_marks.isEmpty())
            return m_marks.contains(path) ? Qt::Checked : Qt::Unchecked;
        if (role == Qt::ToolTipRole)
            return QFileInfo(path).fileName();
        if (role == Qt::DecorationRole) {
            if (const QPixmap *cached = m_pixmaps.object(path))
                return *cached;
            if (!m_unavailable.contains(path) && m_requested.size() < 24 && !m_requested.contains(path)) {
                m_requested.insert(path);
                // Let the view finish painting before starting another decode.
                auto *self = const_cast<Thumbnails *>(this);
                QTimer::singleShot(0, self, [self, path]() {
                    self->m_pending.append(path);
                    self->loadNext();
                });
            }
            return QIcon::fromTheme(QStringLiteral("image-x-generic"));
        }
        return {};
    }

    void setPaths(const QStringList &paths)
    {
        beginResetModel();
        m_paths = paths;
        endResetModel();
    }

    /// A frame the viewer decoded anyway (D-046: cloud photos, whose thumbnails are never
    /// read on their own) becomes the thumbnail when there is none yet.
    void offer(const QString &path, const QImage &image)
    {
        if (image.isNull() || !m_paths.contains(path) || m_pixmaps.object(path))
            return;
        const qreal ratio = qApp->devicePixelRatio();
        QPixmap pixmap = QPixmap::fromImage(squareCrop(image).scaled(QSize(Cell, Cell) * ratio, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        pixmap.setDevicePixelRatio(ratio);
        m_pixmaps.insert(path, new QPixmap(pixmap), pixmap.width() * pixmap.height() * 4 / 1024 + 1);
        m_unavailable.remove(path);
        changed(path);
    }

    void refresh(const QString &path)
    {
        m_pixmaps.remove(path);
        m_unavailable.remove(path);
        changed(path);
    }

    void setMarks(const QSet<QString> &marks)
    {
        if (m_marks == marks)
            return;
        m_marks = marks;
        if (!m_paths.isEmpty())
            Q_EMIT dataChanged(index(0), index(m_paths.size() - 1), {Qt::CheckStateRole});
    }

private:
    void changed(const QString &path)
    {
        const int row = m_paths.indexOf(path);
        if (row >= 0)
            Q_EMIT dataChanged(index(row), index(row), {Qt::DecorationRole});
    }

    void loadNext()
    {
        while (m_active.isEmpty() && !m_pending.isEmpty()) {
            const QString path = m_pending.takeFirst();
            const int row = m_paths.indexOf(path);
            // Scrolled away (or deleted) since it was asked for: asked again when shown.
            if (row < 0 || !m_visible(row)) {
                m_requested.remove(path);
                continue;
            }
            m_active = path;
            // D-047: a cloud photo already completely downloaded (rclone's local cache; only
            // that cache is looked at here, not the cloud drive) is read like a local one;
            // the others are never downloaded for a thumbnail
            const bool downloaded = PaneroSlowPaths::isSlowPath(path) && PaneroSlowPaths::isAvailableLocally(path, -1);
            m_watcher.setFuture(QtConcurrent::run([path, downloaded]() {
                // The shared cache first; a thumbnail made here is shared too.
                const QImage cached = PaneroThumbnailCache::load(path);
                if (!cached.isNull())
                    return cached;
                const auto frame = PaneroImageDecoder::decode(path, QSize(PaneroThumbnailCache::Size, PaneroThumbnailCache::Size), downloaded);
                if (frame.status != PaneroImageFrame::Status::Ready)
                    return QImage();
                PaneroThumbnailCache::store(path, frame.image);
                return frame.image;
            }));
        }
    }

    QStringList m_paths;
    std::function<bool(int)> m_visible;
    QSet<QString> m_marks;
    QSet<QString> m_unavailable;
    mutable QSet<QString> m_requested;
    mutable QCache<QString, QPixmap> m_pixmaps;
    QStringList m_pending;
    QString m_active;
    QFutureWatcher<QImage> m_watcher;
};

class ThumbnailDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(Cell + Gap, Cell + Gap);
    }
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const QRect picture = pictureRect(option.rect);
        const QVariant decoration = index.data(Qt::DecorationRole);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        QPainterPath rounded;
        rounded.addRoundedRect(QRectF(picture), 6, 6);
        painter->fillPath(rounded, option.palette.color(QPalette::AlternateBase));
        painter->setClipPath(rounded);
        if (decoration.userType() == QMetaType::QPixmap)
            painter->drawPixmap(picture, decoration.value<QPixmap>());
        else
            decoration.value<QIcon>().paint(painter, picture.adjusted(Cell / 4, Cell / 4, -Cell / 4, -Cell / 4));
        painter->setClipping(false);
        if (option.state & QStyle::State_Selected) {
            painter->setPen(QPen(option.palette.color(QPalette::Highlight), 2.5));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(QRectF(picture).adjusted(-1.5, -1.5, 1.5, 1.5), 7, 7);
        }
        const QVariant checked = index.data(Qt::CheckStateRole);
        if (checked.isValid()) {
            QStyleOptionButton check;
            check.rect = checkboxRect(option.rect);
            check.palette = option.palette;
            check.palette.setColor(QPalette::Text, QColor(194, 31, 47));
            check.state = QStyle::State_Enabled | (checked.toInt() == Qt::Checked ? QStyle::State_On : QStyle::State_Off);
            option.widget->style()->drawPrimitive(QStyle::PE_IndicatorCheckBox, &check, painter, option.widget);
        }
        painter->restore();
    }
    static QRect pictureRect(const QRect &item)
    {
        return QRect(item.left() + Gap / 2, item.top() + Gap / 2, Cell, Cell);
    }
    static QRect checkboxRect(const QRect &item)
    {
        return QRect(item.left() + Gap / 2 + 4, item.top() + Gap / 2 + 4, 18, 18);
    }
};
}

PaneroThumbStrip::PaneroThumbStrip(const QStringList &paths, QWidget *parent)
    : QListView(parent)
{
    setViewMode(QListView::IconMode);
    setMovement(QListView::Static);
    setWrapping(false);
    setUniformItemSizes(true);
    setLayoutMode(QListView::Batched);
    setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setIconSize(QSize(Cell, Cell));
    setGridSize(QSize(Cell + Gap, Cell + Gap));
    setFrameShape(QFrame::NoFrame);
    setSpacing(0);
    setFixedHeight(Cell + Gap + 14);
    setPhotos(paths);
    setItemDelegate(new ThumbnailDelegate(this));
    connect(this, &QListView::clicked, this, [this](const QModelIndex &index) {
        Q_EMIT photoChosen(index.row());
    });
}

void PaneroThumbStrip::setPhotos(const QStringList &paths)
{
    if (auto *thumbnails = static_cast<Thumbnails *>(model())) {
        thumbnails->setPaths(paths);
        return;
    }
    setModel(new Thumbnails(paths, [this](int row) {
        const QRect near = viewport()->rect().adjusted(-2 * Cell, 0, 2 * Cell, 0);
        return near.intersects(visualRect(model()->index(row, 0)));
    }, this));
}

void PaneroThumbStrip::refreshPhoto(const QString &path)
{
    static_cast<Thumbnails *>(model())->refresh(path);
}

void PaneroThumbStrip::offerThumbnail(const QString &path, const QImage &image)
{
    static_cast<Thumbnails *>(model())->offer(path, image);
}

void PaneroThumbStrip::setMarks(const QSet<QString> &marks)
{
    static_cast<Thumbnails *>(model())->setMarks(marks);
}

int PaneroThumbStrip::checkboxAt(const QPoint &point) const
{
    const QModelIndex index = indexAt(point);
    if (index.isValid() && index.data(Qt::CheckStateRole).isValid()
        && ThumbnailDelegate::checkboxRect(visualRect(index)).contains(point))
        return index.row();
    return -1;
}

void PaneroThumbStrip::mousePressEvent(QMouseEvent *event)
{
    m_markPressed = event->button() == Qt::LeftButton ? checkboxAt(event->pos()) : -1;
    if (m_markPressed < 0)
        QListView::mousePressEvent(event);
    else
        event->accept();
}

void PaneroThumbStrip::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_markPressed < 0) {
        QListView::mouseReleaseEvent(event);
        return;
    }
    const int row = m_markPressed;
    m_markPressed = -1;
    if (event->button() == Qt::LeftButton && checkboxAt(event->pos()) == row)
        Q_EMIT markRequested(row);
    event->accept();
}

void PaneroThumbStrip::setCurrentPhoto(int row)
{
    const QModelIndex item = model()->index(row, 0);
    setCurrentIndex(item);
    scrollTo(item, QAbstractItemView::PositionAtCenter);
}
