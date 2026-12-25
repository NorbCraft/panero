/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerostrip.h"
#include "panerotoolicons.h"

#include <QAbstractListModel>
#include <QApplication>
#include <QCache>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyledItemDelegate>
#include <QStyleOptionButton>
#include <QTimer>

namespace
{
constexpr int Cell = 76; // square thumbnail, logical pixels
constexpr int Gap = 6;
constexpr int ChooseRole = Qt::UserRole + 1; ///< the strip chooses items (Print's photos)
constexpr int CopiesRole = Qt::UserRole + 2;
constexpr int AdjustedRole = Qt::UserRole + 3; ///< adjusted by the user, for example cropped for the print (D-053 S4)
constexpr int RatingRole = Qt::UserRole + 4; ///< stars 0–5 (PH-7)

/// @p image as a cell's picture: its centre square, or all of it on a cell-sized canvas.
QPixmap cellPixmap(const QImage &image, bool fill)
{
    const qreal ratio = qApp->devicePixelRatio();
    const QSize cell = QSize(Cell, Cell) * ratio;
    QPixmap pixmap;
    if (fill) {
        const int side = qMin(image.width(), image.height());
        const QImage square = image.copy((image.width() - side) / 2, (image.height() - side) / 2, side, side);
        pixmap = QPixmap::fromImage(square.scaled(cell, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    } else {
        pixmap = QPixmap::fromImage(image.scaled(cell, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    pixmap.setDevicePixelRatio(ratio);
    return pixmap;
}

class Thumbnails : public QAbstractListModel
{
public:
    /// @p visible tells whether a row is on screen (or close to it).
    Thumbnails(PaneroStripProvider *provider, const QStringList &keys, const std::function<bool(int)> &visible, QObject *parent)
        : QAbstractListModel(parent)
        , m_provider(provider)
        , m_keys(keys)
        , m_visible(visible)
    {
        // Thumbnails at the screen's resolution, about 32 MB at most.
        m_pixmaps.setMaxCost(32 * 1024);
    }

    int rowCount(const QModelIndex &parent) const override
    {
        return parent.isValid() ? 0 : m_keys.size();
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid())
            return {};

        const QString &key = m_keys.at(index.row());
        if (role == Qt::CheckStateRole)
            return !m_markable && !m_choosing ? QVariant() : m_marks.contains(key) ? Qt::Checked : Qt::Unchecked;
        if (role == ChooseRole)
            return m_choosing;
        if (role == CopiesRole)
            return m_copies.value(key, 0);
        if (role == AdjustedRole)
            return m_adjusted.contains(key);
        if (role == RatingRole)
            return m_ratings.value(key, 0);
        if (role == Qt::ToolTipRole)
            return m_provider->toolTip(key);
        if (role == Qt::DecorationRole) {
            if (const QPixmap *cached = m_pixmaps.object(key))
                return *cached;
            // (as many as the widest screen shows: a cell that is not asked for here is not painted again, 5-14)
            if (!m_unavailable.contains(key) && m_requested.size() < 256 && !m_requested.contains(key)) {
                m_requested.insert(key);
                // Let the view finish painting before starting another read.
                auto *self = const_cast<Thumbnails *>(this);
                QTimer::singleShot(0, self, [self, key]() {
                    self->m_pending.append(key);
                    self->loadNext();
                });
            }
            return m_provider->placeholder(key);
        }
        return {};
    }

    const QStringList &keys() const
    {
        return m_keys;
    }

    void setKeys(const QStringList &keys)
    {
        beginResetModel();
        m_keys = keys;
        endResetModel();
    }

    void offer(const QString &key, const QImage &image)
    {
        if (image.isNull() || !m_keys.contains(key) || m_pixmaps.object(key))
            return;
        store(key, image);
        m_unavailable.remove(key);
        changed(key);
    }

    void refresh(const QString &key)
    {
        m_pixmaps.remove(key);
        m_unavailable.remove(key);
        changed(key);
    }

    void setMarks(const QSet<QString> &marks)
    {
        if (m_marks == marks)
            return;
        m_marks = marks;
        if (!m_keys.isEmpty())
            Q_EMIT dataChanged(index(0), index(m_keys.size() - 1), {Qt::CheckStateRole});
    }

    void setMarkable(bool markable)
    {
        if (m_markable == markable)
            return;
        m_markable = markable;
        if (!m_keys.isEmpty())
            Q_EMIT dataChanged(index(0), index(m_keys.size() - 1), {Qt::CheckStateRole});
    }

    void setRatings(const QHash<QString, int> &ratings)
    {
        if (m_ratings == ratings)
            return;
        m_ratings = ratings;
        if (!m_keys.isEmpty())
            Q_EMIT dataChanged(index(0), index(m_keys.size() - 1), {RatingRole});
    }

    void setChoosing(bool on, const QSet<QString> &chosen, const QHash<QString, int> &copies, const QSet<QString> &adjusted)
    {
        m_choosing = on;
        m_marks = chosen;
        m_copies = copies;
        m_adjusted = adjusted;
        if (!m_keys.isEmpty())
            Q_EMIT dataChanged(index(0), index(m_keys.size() - 1), {Qt::CheckStateRole, ChooseRole, CopiesRole, AdjustedRole});
    }

private:
    void store(const QString &key, const QImage &image)
    {
        const QPixmap pixmap = cellPixmap(image, m_provider->fillCell());
        m_pixmaps.insert(key, new QPixmap(pixmap), pixmap.width() * pixmap.height() * 4 / 1024 + 1);
    }

    void changed(const QString &key)
    {
        const int row = m_keys.indexOf(key);
        if (row >= 0)
            Q_EMIT dataChanged(index(row), index(row), {Qt::DecorationRole});
    }

    void finished(const QString &key, const QImage &image)
    {
        if (key != m_active)
            return;
        m_active.clear();
        m_requested.remove(key);
        if (image.isNull())
            m_unavailable.insert(key);
        else
            store(key, image);
        changed(key);
        loadNext();
    }

    void loadNext()
    {
        while (m_active.isEmpty() && !m_pending.isEmpty()) {
            const QString key = m_pending.takeFirst();
            const int row = m_keys.indexOf(key);
            // Scrolled away (or deleted) since it was asked for: asked again when shown.
            if (row < 0 || !m_visible(row)) {
                m_requested.remove(key);
                continue;
            }
            m_active = key;
            m_provider->requestThumbnail(key, this, [this, key](const QImage &image) {
                finished(key, image);
            });
        }
    }

    PaneroStripProvider *m_provider;
    QStringList m_keys;
    std::function<bool(int)> m_visible;
    QSet<QString> m_marks;
    bool m_markable = true; ///< false: no mark circles (the Player has nothing to mark)
    bool m_choosing = false;
    QHash<QString, int> m_copies;
    QSet<QString> m_adjusted;
    QHash<QString, int> m_ratings;
    QSet<QString> m_unavailable;
    mutable QSet<QString> m_requested;
    mutable QCache<QString, QPixmap> m_pixmaps;
    QStringList m_pending;
    QString m_active;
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
        const bool choosing = index.data(ChooseRole).toBool();
        const bool chosen = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        // Choosing (D-052): items that are not chosen are faded.
        if (choosing && !chosen)
            painter->setOpacity(0.5);
        QPainterPath rounded;
        rounded.addRoundedRect(QRectF(picture), 6, 6);
        painter->fillPath(rounded, option.palette.color(QPalette::AlternateBase));
        painter->setClipPath(rounded);
        if (decoration.userType() == QMetaType::QPixmap) {
            const QPixmap pixmap = decoration.value<QPixmap>();
            QRect target(QPoint(), pixmap.size() / pixmap.devicePixelRatio());
            target.moveCenter(picture.center());
            painter->drawPixmap(target, pixmap);
        } else {
            decoration.value<QIcon>().paint(painter, picture.adjusted(Cell / 4, Cell / 4, -Cell / 4, -Cell / 4));
        }
        painter->setClipping(false);
        painter->setOpacity(1);
        if (option.state & QStyle::State_Selected) {
            painter->setPen(QPen(option.palette.color(QPalette::Highlight), 2.5));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(QRectF(picture).adjusted(-1.5, -1.5, 1.5, 1.5), 7, 7);
        }
        const int stars = index.data(RatingRole).toInt();
        if (stars > 0 && !choosing)
            paintRating(painter, picture, stars);
        if (choosing)
            paintChooseBadge(painter, option, badgeRect(option.rect, true), chosen, index.data(AdjustedRole).toBool(), index.data(CopiesRole).toInt());
        else if (index.data(Qt::CheckStateRole).isValid() && (chosen || (option.state & QStyle::State_MouseOver)))
            paintMarkBadge(painter, option, badgeRect(option.rect), chosen);
        painter->restore();
    }
    static QRect pictureRect(const QRect &item)
    {
        return QRect(item.left() + Gap / 2, item.top() + Gap / 2, Cell, Cell);
    }
    static QRect badgeRect(const QRect &item, bool choosing = false)
    {
        // A round badge at the top right; choosing's is larger to hit.
        if (choosing)
            return QRect(item.left() + Gap / 2 + Cell - 26, item.top() + Gap / 2 + 4, 22, 22);
        return QRect(item.left() + Gap / 2 + Cell - 27, item.top() + Gap / 2 + 3, 24, 24);
    }

    /// PH-7: "★ 4" in a dark pill at the bottom left of the picture.
    static void paintRating(QPainter *painter, const QRect &picture, int stars)
    {
        QFont font = painter->font();
        font.setPixelSize(11);
        font.setBold(true);
        painter->setFont(font);
        const QString text = QString(QChar(0x2605)) + QChar(0x2009) + QString::number(stars);
        const QFontMetrics metrics(font);
        const QRectF pill(picture.left() + 4, picture.bottom() - 4 - 16, metrics.horizontalAdvance(text) + 10, 16);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(0, 0, 0, 150));
        painter->drawRoundedRect(pill, 8, 8);
        painter->setPen(QColor(255, 214, 10)); // star yellow, readable on the dark pill in both themes
        painter->drawText(pill, Qt::AlignCenter, text);
    }

    /// K-2: a marked item has a filled circle with a tick; on hover an unmarked
    /// one shows the empty circle to click. D-065: the mark colour (red, as the
    /// file manager's marked rows), larger, with a white ring and a soft shadow,
    /// so it stands out on any photo.
    static void paintMarkBadge(QPainter *painter, const QStyleOptionViewItem &option, const QRect &badge, bool marked)
    {
        Q_UNUSED(option)
        const QRectF circle = QRectF(badge).adjusted(1, 1, -1, -1);
        const QPointF c = circle.center();
        const qreal r = circle.width() / 2;
        if (marked) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(0, 0, 0, 60));
            painter->drawEllipse(circle.adjusted(-1, 0, 1, 2));
            painter->setPen(QPen(Qt::white, 2));
            painter->setBrush(PaneroToolIcons::markColor());
            painter->drawEllipse(circle);
            painter->setPen(QPen(Qt::white, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        } else {
            painter->setPen(QPen(QColor(255, 255, 255, 235), 1.75));
            painter->setBrush(QColor(0, 0, 0, 70));
            painter->drawEllipse(circle.adjusted(0.5, 0.5, -0.5, -0.5));
            painter->setPen(QPen(QColor(255, 255, 255, 200), 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        }
        painter->setBrush(Qt::NoBrush);
        painter->drawPolyline(QVector<QPointF>{c + QPointF(-0.45 * r, 0.05 * r), c + QPointF(-0.13 * r, 0.37 * r), c + QPointF(0.45 * r, -0.3 * r)});
    }

    /// D-053 S4: + on white when the item is not chosen, a hollow ✓ (white
    /// with an accent ring) when it is, a filled green ✓ when the user
    /// adjusted it; more than one copy shows "2×" at the bottom left.
    static void paintChooseBadge(QPainter *painter, const QStyleOptionViewItem &option, const QRect &badge, bool chosen, bool adjusted,
                                 int copies)
    {
        const QRectF circle = QRectF(badge).adjusted(0.5, 0.5, -0.5, -0.5);
        const QColor green(39, 174, 96);
        const QColor accent = option.palette.color(QPalette::Highlight);
        if (chosen && adjusted) {
            painter->setPen(QPen(QColor(0, 0, 0, 60), 1));
            painter->setBrush(green);
            painter->drawEllipse(circle);
        } else if (chosen) {
            painter->setPen(QPen(accent, 2));
            painter->setBrush(QColor(255, 255, 255, 240));
            painter->drawEllipse(circle.adjusted(0.5, 0.5, -0.5, -0.5));
        } else {
            painter->setPen(QPen(QColor(0, 0, 0, 60), 1));
            painter->setBrush(QColor(255, 255, 255, 235));
            painter->drawEllipse(circle);
        }
        const QPointF c = circle.center();
        if (chosen) {
            painter->setPen(QPen(adjusted ? QColor(Qt::white) : accent, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter->drawPolyline(QVector<QPointF>{c + QPointF(-5, 0.5), c + QPointF(-1.5, 4), c + QPointF(5, -3.5)});
        } else {
            painter->setPen(QPen(QColor(40, 48, 58), 2.2, Qt::SolidLine, Qt::RoundCap));
            painter->drawLine(c + QPointF(-5, 0), c + QPointF(5, 0));
            painter->drawLine(c + QPointF(0, -5), c + QPointF(0, 5));
        }
        if (chosen && copies > 1) {
            const QString text = QStringLiteral("%1×").arg(copies);
            QFont font = option.font;
            font.setPointSizeF(font.pointSizeF() * 0.85);
            font.setBold(true);
            painter->setFont(font);
            const int w = QFontMetrics(font).horizontalAdvance(text) + 10;
            const QRectF pill(badge.right() + 1 - Cell + 6, badge.top() - 4 + Cell - 22, w, 18);
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(0, 0, 0, 170));
            painter->drawRoundedRect(pill, 9, 9);
            painter->setPen(Qt::white);
            painter->drawText(pill, Qt::AlignCenter, text);
        }
    }
};
}

PaneroStrip::PaneroStrip(PaneroStripProvider *provider, const QStringList &keys, QWidget *parent)
    : QListView(parent)
    , m_provider(provider)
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
    // The round mark badge shows on hover (K-2).
    setMouseTracking(true);
    viewport()->setAttribute(Qt::WA_Hover);
    // The margins that centre a short row are painted like the strip.
    setAutoFillBackground(true);
    setModel(new Thumbnails(m_provider.get(), keys, [this](int row) {
        const QRect near = viewport()->rect().adjusted(-2 * Cell, 0, 2 * Cell, 0);
        return near.intersects(visualRect(model()->index(row, 0)));
    }, this));
    setItemDelegate(new ThumbnailDelegate(this));
    connect(this, &QListView::clicked, this, [this](const QModelIndex &index) {
        Q_EMIT itemChosen(index.row());
    });
    connect(model(), &QAbstractItemModel::modelReset, this, &PaneroStrip::centreRow);
}

void PaneroStrip::centreRow()
{
    // K-2: a row shorter than the strip sits in its middle; a longer one
    // scrolls so that the current item is in the middle (setCurrentRow).
    const int content = model()->rowCount() * gridSize().width();
    const int free = qMax(0, width() - content);
    setViewportMargins(free / 2, 0, free - free / 2, 0);
}

void PaneroStrip::resizeEvent(QResizeEvent *event)
{
    QListView::resizeEvent(event);
    centreRow();
}

// The model, which uses the provider, goes first (it is a child).
int PaneroStrip::cellSide()
{
    return Cell;
}

PaneroStrip::~PaneroStrip()
{
    delete model();
}

void PaneroStrip::setKeys(const QStringList &keys)
{
    static_cast<Thumbnails *>(model())->setKeys(keys);
}

void PaneroStrip::setRatings(const QHash<QString, int> &ratings)
{
    static_cast<Thumbnails *>(model())->setRatings(ratings);
}

void PaneroStrip::setHiddenKeys(const QSet<QString> &hidden)
{
    const QStringList &keys = static_cast<Thumbnails *>(model())->keys();
    for (int row = 0; row < keys.size(); ++row)
        setRowHidden(row, hidden.contains(keys.at(row)));
}

void PaneroStrip::refreshKey(const QString &key)
{
    static_cast<Thumbnails *>(model())->refresh(key);
}

void PaneroStrip::offerThumbnail(const QString &key, const QImage &image)
{
    static_cast<Thumbnails *>(model())->offer(key, image);
}

void PaneroStrip::setMarks(const QSet<QString> &marks)
{
    // While choosing the badges show the choice; the marks come back after it.
    m_marks = marks;
    if (!m_choosing)
        static_cast<Thumbnails *>(model())->setMarks(marks);
}

void PaneroStrip::setMarkable(bool markable)
{
    static_cast<Thumbnails *>(model())->setMarkable(markable);
}

void PaneroStrip::setChooseMode(bool on, const QSet<QString> &chosen, const QHash<QString, int> &copies, const QSet<QString> &adjusted)
{
    m_choosing = on;
    static_cast<Thumbnails *>(model())->setChoosing(on, on ? chosen : m_marks, on ? copies : QHash<QString, int>(), on ? adjusted : QSet<QString>());
}

int PaneroStrip::badgeAt(const QPoint &point) const
{
    const QModelIndex index = indexAt(point);
    if (index.isValid() && index.data(Qt::CheckStateRole).isValid()
        && ThumbnailDelegate::badgeRect(visualRect(index), index.data(ChooseRole).toBool()).contains(point))
        return index.row();
    return -1;
}

void PaneroStrip::mousePressEvent(QMouseEvent *event)
{
    m_markPressed = event->button() == Qt::LeftButton ? badgeAt(event->pos()) : -1;
    if (m_markPressed < 0)
        QListView::mousePressEvent(event);
    else
        event->accept();
}

void PaneroStrip::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_markPressed < 0) {
        QListView::mouseReleaseEvent(event);
        return;
    }
    const int row = m_markPressed;
    m_markPressed = -1;
    if (event->button() == Qt::LeftButton && badgeAt(event->pos()) == row)
        Q_EMIT markRequested(row);
    event->accept();
}

void PaneroStrip::setCurrentRow(int row)
{
    const QModelIndex item = model()->index(row, 0);
    setCurrentIndex(item);
    scrollTo(item, QAbstractItemView::PositionAtCenter);
}
