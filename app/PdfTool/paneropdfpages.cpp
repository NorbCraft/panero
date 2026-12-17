/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfpages.h"

#include <QFutureWatcher>
#include <QGuiApplication>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QtConcurrent/QtConcurrentRun>

#include <KLocalizedString>

namespace
{
constexpr int NumberHeight = 18;
constexpr int Padding = 8;

/// A page picture with a thin edge and its number below; the current page has an accent ring.
class PageDelegate : public QStyledItemDelegate
{
public:
    PageDelegate(int side, QObject *parent)
        : QStyledItemDelegate(parent)
        , m_side(side)
    {
    }
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(m_side + 2 * Padding, m_side + NumberHeight + 2 * Padding);
    }
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QRect cell = option.rect;
        const QPixmap picture = index.data(Qt::DecorationRole).value<QPixmap>();
        QSize size = picture.isNull() ? index.data(Qt::UserRole).toSize() : picture.size() / picture.devicePixelRatio();
        if (size.isEmpty())
            size = QSize(m_side * 3 / 4, m_side);
        const QRect page(QPoint(cell.left() + (cell.width() - size.width()) / 2, cell.top() + Padding + (m_side - size.height()) / 2), size);
        const bool current = option.state & QStyle::State_Selected;
        if (current) {
            painter->setPen(QPen(option.palette.color(QPalette::Highlight), 3));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(QRectF(page).adjusted(-3.5, -3.5, 3.5, 3.5), 4, 4);
        }
        if (picture.isNull())
            painter->fillRect(page, Qt::white);
        else
            painter->drawPixmap(page, picture);
        painter->setPen(QColor(0, 0, 0, 60));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(QRectF(page).adjusted(-0.5, -0.5, 0.5, 0.5));
        QFont font = option.font;
        font.setBold(current);
        painter->setFont(font);
        painter->setPen(option.palette.color(current ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
        painter->drawText(QRect(cell.left(), cell.top() + Padding + m_side + 2, cell.width(), NumberHeight), Qt::AlignCenter,
                          index.data(Qt::DisplayRole).toString());
        painter->restore();
    }

private:
    int m_side;
};
}

PaneroPdfPageModel::PaneroPdfPageModel(int side, QObject *parent)
    : QAbstractListModel(parent)
    , m_side(side)
{
}

void PaneroPdfPageModel::setDocument(const std::shared_ptr<PaneroPdfDocument> &document)
{
    beginResetModel();
    m_document = document;
    ++m_generation;
    m_pictures.clear();
    m_queue.clear();
    m_running.clear();
    endResetModel();
}

int PaneroPdfPageModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() || !m_document ? 0 : m_document->pageCount();
}

QVariant PaneroPdfPageModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || !m_document)
        return QVariant();
    const int page = index.row();
    switch (role) {
    case Qt::DisplayRole:
        return QString::number(page + 1);
    case Qt::ToolTipRole:
        return i18n("Page %1", page + 1);
    case Qt::DecorationRole: {
        const auto picture = m_pictures.constFind(page);
        if (picture != m_pictures.constEnd())
            return *picture;
        request(page);
        return QVariant();
    }
    case Qt::UserRole: {
        // the page's shape before its picture exists
        const QSizeF size = m_document->pageSize(page);
        if (size.isEmpty())
            return QVariant();
        const qreal scale = m_side / qMax(size.width(), size.height());
        return QSize(qRound(size.width() * scale), qRound(size.height() * scale));
    }
    default:
        return QVariant();
    }
}

void PaneroPdfPageModel::request(int page) const
{
    if (m_running.contains(page))
        return;
    m_queue.removeAll(page);
    m_queue.append(page); // the most recent request goes first
    startNext();
}

void PaneroPdfPageModel::startNext() const
{
    while (m_running.size() < 2 && !m_queue.isEmpty()) {
        const int page = m_queue.takeLast();
        if (m_pictures.contains(page))
            continue;
        m_running.insert(page);
        const std::shared_ptr<PaneroPdfDocument> document = m_document;
        const qreal ratio = qGuiApp->devicePixelRatio();
        const int side = qRound(m_side * ratio);
        const quint64 generation = m_generation;
        auto *self = const_cast<PaneroPdfPageModel *>(this);
        auto *watcher = new QFutureWatcher<QImage>(self);
        connect(watcher, &QFutureWatcher<QImage>::finished, self, [self, watcher, page, ratio, generation]() {
            watcher->deleteLater();
            if (generation != self->m_generation)
                return;
            self->m_running.remove(page);
            QPixmap picture = QPixmap::fromImage(watcher->result());
            picture.setDevicePixelRatio(ratio);
            self->m_pictures.insert(page, picture);
            const QModelIndex index = self->index(page, 0);
            Q_EMIT self->dataChanged(index, index, {Qt::DecorationRole});
            self->startNext();
        });
        watcher->setFuture(QtConcurrent::run([document, page, side]() {
            return document->thumbnail(page, side);
        }));
    }
    // pages asked for long ago (scrolled past) are forgotten
    while (m_queue.size() > 24)
        m_queue.removeFirst();
}

PaneroPdfPageColumn::PaneroPdfPageColumn(QWidget *parent)
    : QListView(parent)
    , m_model(new PaneroPdfPageModel(120, this))
{
    setObjectName(QStringLiteral("paneroPdfPageColumn"));
    setModel(m_model);
    setItemDelegate(new PageDelegate(m_model->side(), this));
    setUniformItemSizes(true);
    setLayoutMode(QListView::Batched);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setFrameShape(QFrame::NoFrame);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setFocusPolicy(Qt::NoFocus);
    setFixedWidth(m_model->side() + 2 * Padding + 14);
    connect(this, &QListView::clicked, this, [this](const QModelIndex &index) {
        Q_EMIT pageChosen(index.row());
    });
}

void PaneroPdfPageColumn::setDocument(const std::shared_ptr<PaneroPdfDocument> &document)
{
    m_model->setDocument(document);
}

void PaneroPdfPageColumn::setCurrentPage(int page)
{
    const QModelIndex index = m_model->index(page, 0);
    if (!index.isValid())
        return;
    setCurrentIndex(index);
    scrollTo(index, QAbstractItemView::EnsureVisible);
}
