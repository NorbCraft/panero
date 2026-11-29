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
#include <QPainter>
#include <QSet>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QtConcurrentRun>

namespace
{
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
                m_icons.insert(row, new QIcon(QPixmap::fromImage(frame.image)));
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
        if (role == Qt::DisplayRole || role == Qt::ToolTipRole)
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

private:
    void loadNext()
    {
        if (m_active >= 0 || m_pending.isEmpty())
            return;
        m_active = m_pending.takeFirst();
        const QString path = m_paths.at(m_active);
        m_watcher.setFuture(QtConcurrent::run([path]() {
            return PaneroImageDecoder::decode(path, QSize(96, 62));
        }));
    }

    const QStringList m_paths;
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
        return QSize(118, 86);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const QRect box = option.rect.adjusted(1, 1, -1, -1);
        const QRect picture(box.left() + 6, box.top() + 3, box.width() - 12, 62);
        const QRect caption(box.left() + 6, picture.bottom() + 1, box.width() - 12, box.bottom() - picture.bottom());
        const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();

        painter->save();
        icon.paint(painter, picture);
        painter->setFont(option.font);
        painter->setPen(option.palette.color(QPalette::Text));
        painter->drawText(caption, Qt::AlignCenter,
            option.fontMetrics.elidedText(index.data().toString(), Qt::ElideMiddle, caption.width()));
        if (option.state & QStyle::State_Selected) {
            painter->setPen(QPen(option.palette.color(QPalette::Highlight), 2));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(box, 4, 4);
        }
        painter->restore();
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
    setIconSize(QSize(96, 62));
    setGridSize(QSize(120, 89));
    setFixedHeight(110);
    setTextElideMode(Qt::ElideMiddle);
    setModel(new Thumbnails(paths, this));
    setItemDelegate(new ThumbnailDelegate(this));
    connect(this, &QListView::clicked, this, [this](const QModelIndex &index) {
        Q_EMIT photoChosen(index.row());
    });
}

void PaneroThumbStrip::setCurrentPhoto(int row)
{
    const QModelIndex item = model()->index(row, 0);
    setCurrentIndex(item);
    scrollTo(item, QAbstractItemView::PositionAtCenter);
}
