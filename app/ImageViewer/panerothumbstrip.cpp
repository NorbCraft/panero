/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerothumbstrip.h"
#include "paneroimagedecoder.h"

#include <QAbstractListModel>
#include <QBitArray>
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
    Thumbnails(const QStringList &paths, QObject *parent)
        : QAbstractListModel(parent)
        , m_paths(paths)
        , m_unavailable(paths.size())
    {
        connect(&m_watcher, &QFutureWatcher<PaneroImageFrame>::finished, this, [this]() {
            const int row = m_active;
            m_active = -1;
            m_requested.remove(row);
            const auto frame = m_watcher.result();
            if (frame.status == PaneroImageFrame::Status::Ready)
                m_icons.insert(row, new QIcon(QPixmap::fromImage(squareCrop(frame.image))));
            else
                m_unavailable.setBit(row);
            const QModelIndex item = index(row);
            Q_EMIT dataChanged(item, item, {Qt::DecorationRole});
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

        const int row = index.row();
        if (role == Qt::CheckStateRole && !m_marks.isEmpty())
            return m_marks.contains(m_paths.at(row)) ? Qt::Checked : Qt::Unchecked;
        if (role == Qt::ToolTipRole)
            return QFileInfo(m_paths.at(row)).fileName();
        if (role == Qt::DecorationRole) {
            if (const QIcon *cached = m_icons.object(row))
                return *cached;
            if (!m_unavailable.testBit(row) && m_requested.size() < 24 && !m_requested.contains(row)) {
                m_requested.insert(row);
                // Let the view finish painting before starting another decode.
                auto *self = const_cast<Thumbnails *>(this);
                QTimer::singleShot(0, self, [self, row]() {
                    self->m_pending.append(row);
                    self->loadNext();
                });
            }
            return QIcon::fromTheme(QStringLiteral("image-x-generic"));
        }
        return {};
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
    void loadNext()
    {
        if (m_active >= 0 || m_pending.isEmpty())
            return;
        m_active = m_pending.takeFirst();
        const QString path = m_paths.at(m_active);
        m_watcher.setFuture(QtConcurrent::run([path]() {
            // Large enough to fill a square cell on HiDPI screens.
            return PaneroImageDecoder::decode(path, QSize(256, 256));
        }));
    }

    const QStringList m_paths;
    QSet<QString> m_marks;
    QBitArray m_unavailable;
    mutable QSet<int> m_requested;
    mutable QCache<int, QIcon> m_icons{64};
    QList<int> m_pending;
    int m_active = -1;
    QFutureWatcher<PaneroImageFrame> m_watcher;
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
        const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        QPainterPath rounded;
        rounded.addRoundedRect(QRectF(picture), 6, 6);
        painter->fillPath(rounded, option.palette.color(QPalette::AlternateBase));
        painter->setClipPath(rounded);
        icon.paint(painter, picture);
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
    QAbstractItemModel *oldModel = model();
    QItemSelectionModel *oldSelection = selectionModel();
    setModel(new Thumbnails(paths, this));
    if (oldSelection)
        oldSelection->deleteLater();
    if (oldModel)
        oldModel->deleteLater();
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
