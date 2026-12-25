/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfview.h"
#include "../ToolKit/panerotoolicons.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFutureWatcher>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QScrollBar>
#include <QtConcurrent/QtConcurrentRun>

#include <KLocalizedString>

#include <algorithm>
#include <cmath>

namespace
{
constexpr int Margin = 16;
constexpr int Gap = 12;
constexpr qreal MaxPixels = 16.0 * 1024 * 1024; ///< one page's picture at most (64 MB)
constexpr qreal NeighbourPixels = 4.0 * 1024 * 1024; ///< pages off screen are rendered ahead up to this size
const qreal ZoomSteps[] = {0.25, 0.33, 0.5, 0.67, 0.75, 0.9, 1.0, 1.1, 1.25, 1.5, 1.75, 2.0, 2.5, 3.0, 4.0};

/// A normalized rectangle of the page as displayed, on the page turned by @p turns quarter turns.
QRectF turnRect(const QRectF &r, int turns)
{
    switch (turns) {
    case 1:
        return QRectF(1 - r.bottom(), r.left(), r.height(), r.width());
    case 2:
        return QRectF(1 - r.right(), 1 - r.bottom(), r.width(), r.height());
    case 3:
        return QRectF(r.top(), 1 - r.right(), r.height(), r.width());
    default:
        return r;
    }
}

/// The point of the page as displayed for a normalized point on the turned page.
QPointF unturnPoint(const QPointF &p, int turns)
{
    switch (turns) {
    case 1:
        return QPointF(p.y(), 1 - p.x());
    case 2:
        return QPointF(1 - p.x(), 1 - p.y());
    case 3:
        return QPointF(1 - p.y(), p.x());
    default:
        return p;
    }
}

struct PageInfo {
    QList<PaneroPdfDocument::Word> words;
    QList<PaneroPdfDocument::Link> links;
};
}

PaneroPdfView::PaneroPdfView(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    setObjectName(QStringLiteral("paneroPdfView"));
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    viewport()->setMouseTracking(true);
    viewport()->setAttribute(Qt::WA_OpaquePaintEvent);
    m_work.setSingleShot(true);
    m_work.setInterval(0);
    connect(&m_work, &QTimer::timeout, this, &PaneroPdfView::startWork);
    verticalScrollBar()->setSingleStep(40);
    horizontalScrollBar()->setSingleStep(40);
}

PaneroPdfView::~PaneroPdfView() = default;

void PaneroPdfView::setDocument(const std::shared_ptr<PaneroPdfDocument> &document)
{
    m_document = document;
    ++m_generation;
    m_pages.clear();
    m_rendering.clear();
    m_words.clear();
    m_links.clear();
    m_infoLoading.clear();
    m_hits.clear();
    m_hitPage = -1;
    m_selection.clear();
    m_currentPage = 0;
    relayout(false);
    verticalScrollBar()->setValue(0);
    updateCurrentPage();
    scheduleWork();
    viewport()->update();
}

// ---- geometry ---------------------------------------------------------------

qreal PaneroPdfView::scale() const
{
    if (m_fit != Fit::None)
        return fitScale(m_fit);
    return m_zoom * qBound(72, logicalDpiX(), 300) / 72.0;
}

qreal PaneroPdfView::fitScale(Fit fit) const
{
    if (!m_document)
        return 1;
    qreal widest = 1, tallest = 1;
    for (int page = 0; page < m_document->pageCount(); ++page) {
        const QSizeF size = displayedSize(page);
        widest = qMax(widest, size.width());
        tallest = qMax(tallest, size.height());
    }
    const qreal width = qMax(50, viewport()->width() - 2 * Margin) / widest;
    if (fit == Fit::Width)
        return width;
    return qMin(width, qMax(50, viewport()->height() - 2 * Gap) / tallest);
}

QSizeF PaneroPdfView::displayedSize(int page) const
{
    const QSizeF size = m_document ? m_document->pageSize(page) : QSizeF();
    return m_rotation % 2 ? size.transposed() : size;
}

void PaneroPdfView::relayout(bool keepPosition)
{
    const qreal oldScroll = verticalScrollBar()->value();
    const int anchor = qBound(0, m_currentPage, qMax(0, m_layout.size() - 1));
    const qreal anchorFraction = keepPosition && anchor < m_layout.size() && m_layout.at(anchor).height() > 0
        ? (oldScroll - m_layout.at(anchor).top()) / m_layout.at(anchor).height()
        : 0;
    const qreal horizontalFraction = horizontalScrollBar()->maximum() > 0 ? qreal(horizontalScrollBar()->value()) / horizontalScrollBar()->maximum() : 0.5;

    m_layout.clear();
    const int count = m_document ? m_document->pageCount() : 0;
    const qreal s = scale();
    int widest = 0;
    QVector<QSize> sizes;
    sizes.reserve(count);
    for (int page = 0; page < count; ++page) {
        const QSizeF size = displayedSize(page) * s;
        sizes << QSize(qMax(1, qRound(size.width())), qMax(1, qRound(size.height())));
        widest = qMax(widest, sizes.last().width());
    }
    const int contentWidth = qMax(viewport()->width(), widest + 2 * Margin);
    int y = Margin;
    m_layout.reserve(count);
    for (const QSize &size : qAsConst(sizes)) {
        m_layout << QRect(QPoint((contentWidth - size.width()) / 2, y), size);
        y += size.height() + Gap;
    }
    m_contentSize = QSize(contentWidth, count ? y - Gap + Margin : 0);

    verticalScrollBar()->setRange(0, qMax(0, m_contentSize.height() - viewport()->height()));
    verticalScrollBar()->setPageStep(viewport()->height());
    horizontalScrollBar()->setRange(0, qMax(0, m_contentSize.width() - viewport()->width()));
    horizontalScrollBar()->setPageStep(viewport()->width());
    if (keepPosition && anchor < m_layout.size())
        verticalScrollBar()->setValue(qRound(m_layout.at(anchor).top() + anchorFraction * m_layout.at(anchor).height()));
    horizontalScrollBar()->setValue(qRound(horizontalFraction * horizontalScrollBar()->maximum()));
    updateCurrentPage();
    scheduleWork();
    viewport()->update();
    Q_EMIT layoutChanged();
}

QRect PaneroPdfView::pageRect(int page) const
{
    if (page < 0 || page >= m_layout.size())
        return QRect();
    return m_layout.at(page).translated(-horizontalScrollBar()->value(), -verticalScrollBar()->value());
}

QRectF PaneroPdfView::mapToView(int page, const QRectF &normalized) const
{
    const QRectF turned = turnRect(normalized, m_rotation);
    const QRect r = pageRect(page);
    return QRectF(r.x() + turned.x() * r.width(), r.y() + turned.y() * r.height(), turned.width() * r.width(), turned.height() * r.height());
}

QPointF PaneroPdfView::mapToView(int page, const QPointF &normalized) const
{
    return mapToView(page, QRectF(normalized, QSizeF(0, 0))).topLeft();
}

bool PaneroPdfView::mapFromView(const QPoint &point, int *page, QPointF *normalized, bool nearest) const
{
    const Place place = placeAt(point, nearest);
    if (place.page < 0)
        return false;
    if (page)
        *page = place.page;
    if (normalized)
        *normalized = place.point;
    return true;
}

void PaneroPdfView::setLayer(PaneroPdfViewLayer *layer)
{
    m_layer = layer;
    if (layer && !m_overlay) {
        m_overlay = new LayerOverlay(this);
        m_overlay->setGeometry(viewport()->rect());
    }
    if (m_overlay) {
        m_overlay->setVisible(layer != nullptr);
        m_overlay->raise();
    }
    viewport()->update();
}

void PaneroPdfView::paintLayer(QPainter &painter, const QRect &area)
{
    if (!m_layer || !m_document)
        return;
    const QPair<int, int> visible = visiblePages();
    for (int page = visible.first; page <= visible.second; ++page) {
        const QRect r = pageRect(page);
        if (!r.adjusted(-40, -40, 40, 40).intersects(area))
            continue;
        painter.save();
        m_layer->paintPage(painter, page, r);
        painter.restore();
    }
}

QList<QPair<int, QRectF>> PaneroPdfView::selectionBoxes() const
{
    QList<QPair<int, QRectF>> boxes;
    for (const WordRef &ref : m_selection) {
        const auto words = m_words.constFind(ref.page);
        if (words != m_words.constEnd() && ref.index < words->size())
            boxes.append(qMakePair(ref.page, words->at(ref.index).box));
    }
    return boxes;
}

PaneroPdfView::Place PaneroPdfView::placeAt(const QPoint &point, bool nearest) const
{
    Place place;
    int page = pageAt(point.y());
    if (page < 0) {
        if (!nearest || m_layout.isEmpty())
            return place;
        page = point.y() < pageRect(0).top() ? 0 : m_layout.size() - 1;
    }
    const QRect r = pageRect(page);
    if (!nearest && !r.contains(point))
        return place;
    QPointF turned((point.x() - r.x()) / qreal(r.width()), (point.y() - r.y()) / qreal(r.height()));
    if (nearest)
        turned = QPointF(qBound(0.0, turned.x(), 1.0), qBound(0.0, turned.y(), 1.0));
    place.page = page;
    place.point = unturnPoint(turned, m_rotation);
    return place;
}

int PaneroPdfView::pageAt(int y) const
{
    const int content = y + verticalScrollBar()->value();
    // the first page whose bottom (with its gap) is below the point
    auto it = std::lower_bound(m_layout.constBegin(), m_layout.constEnd(), content, [](const QRect &r, int value) {
        return r.bottom() + Gap < value;
    });
    if (it == m_layout.constEnd())
        return -1;
    const int page = int(it - m_layout.constBegin());
    return content >= m_layout.at(page).top() - Gap ? page : -1;
}

QPair<int, int> PaneroPdfView::visiblePages() const
{
    if (m_layout.isEmpty())
        return qMakePair(0, -1);
    const int top = verticalScrollBar()->value();
    const int bottom = top + viewport()->height();
    auto first = std::lower_bound(m_layout.constBegin(), m_layout.constEnd(), top, [](const QRect &r, int value) {
        return r.bottom() < value;
    });
    auto last = std::lower_bound(m_layout.constBegin(), m_layout.constEnd(), bottom, [](const QRect &r, int value) {
        return r.top() <= value;
    });
    const int from = qBound(0, int(first - m_layout.constBegin()), m_layout.size() - 1);
    const int to = qBound(from, int(last - m_layout.constBegin()) - 1, m_layout.size() - 1);
    return qMakePair(from, to);
}

void PaneroPdfView::updateCurrentPage()
{
    if (m_layout.isEmpty())
        return;
    // the page at a third of the height: the one being read
    const int line = verticalScrollBar()->value() + viewport()->height() / 3;
    int page = 0;
    for (int i = visiblePages().first; i < m_layout.size(); ++i) {
        if (m_layout.at(i).top() - Gap > line)
            break;
        page = i;
    }
    if (verticalScrollBar()->value() >= verticalScrollBar()->maximum() && verticalScrollBar()->maximum() > 0)
        page = visiblePages().second; // at the end, the last page shown
    if (page != m_currentPage) {
        m_currentPage = page;
        Q_EMIT currentPageChanged(page);
    }
}

void PaneroPdfView::goToPage(int page, qreal top)
{
    if (m_layout.isEmpty())
        return;
    page = qBound(0, page, m_layout.size() - 1);
    const QRect r = m_layout.at(page);
    // a destination inside the page keeps a little room above it
    const int y = top > 0 ? qRound(r.top() + turnRect(QRectF(0, top, 1, 0), m_rotation).top() * r.height()) - 24 : r.top() - Margin;
    verticalScrollBar()->setValue(y);
    if (m_currentPage != page) {
        m_currentPage = page;
        Q_EMIT currentPageChanged(page);
    }
    viewport()->update();
}

QRect PaneroPdfView::globalPageRect(int page) const
{
    const QRect r = pageRect(page);
    return r.isNull() ? r : QRect(viewport()->mapToGlobal(r.topLeft()), r.size());
}

// ---- zoom and turn ----------------------------------------------------------

void PaneroPdfView::setFit(Fit fit)
{
    if (fit == Fit::None)
        m_zoom = scale() * 72.0 / qBound(72, logicalDpiX(), 300);
    m_fit = fit;
    relayout();
    Q_EMIT zoomChanged();
}

void PaneroPdfView::setZoom(qreal zoom)
{
    m_zoom = qBound(ZoomSteps[0], zoom, ZoomSteps[sizeof(ZoomSteps) / sizeof(ZoomSteps[0]) - 1]);
    m_fit = Fit::None;
    relayout();
    Q_EMIT zoomChanged();
}

int PaneroPdfView::zoomPercent() const
{
    return qRound(scale() * 72.0 / qBound(72, logicalDpiX(), 300) * 100);
}

void PaneroPdfView::zoomIn()
{
    const qreal current = zoomPercent() / 100.0;
    for (qreal step : ZoomSteps) {
        if (step > current * 1.01) {
            setZoom(step);
            return;
        }
    }
}

void PaneroPdfView::zoomOut()
{
    const qreal current = zoomPercent() / 100.0;
    for (int i = int(sizeof(ZoomSteps) / sizeof(ZoomSteps[0])) - 1; i >= 0; --i) {
        if (ZoomSteps[i] < current * 0.99) {
            setZoom(ZoomSteps[i]);
            return;
        }
    }
}

void PaneroPdfView::rotateView(int quarterTurns)
{
    m_rotation = (((m_rotation + quarterTurns) % 4) + 4) % 4;
    const int page = m_currentPage;
    relayout(false);
    goToPage(page);
    Q_EMIT zoomChanged();
}

// ---- rendering --------------------------------------------------------------

void PaneroPdfView::scheduleWork()
{
    if (m_document && !m_work.isActive())
        m_work.start();
}

void PaneroPdfView::startWork()
{
    if (!m_document || m_layout.isEmpty())
        return;
    const QPair<int, int> visible = visiblePages();
    const qreal s = scale();
    const qreal ratio = devicePixelRatioF();
    QList<int> wanted;
    for (int page = visible.first; page <= visible.second; ++page)
        wanted << page;
    for (int step = 1; step <= 2; ++step)
        wanted << visible.second + step << visible.first - step;

    // pages far from the view are dropped
    for (auto it = m_pages.begin(); it != m_pages.end();) {
        if (it.key() < visible.first - 3 || it.key() > visible.second + 3)
            it = m_pages.erase(it);
        else
            ++it;
    }
    if (m_words.size() > 40) {
        QSet<int> keep;
        for (const WordRef &word : qAsConst(m_selection))
            keep.insert(word.page);
        for (auto it = m_words.begin(); it != m_words.end();) {
            if (!keep.contains(it.key()) && (it.key() < visible.first - 10 || it.key() > visible.second + 10)) {
                m_links.remove(it.key());
                it = m_words.erase(it);
            } else {
                ++it;
            }
        }
    }

    for (int page : qAsConst(wanted)) {
        if (page < 0 || page >= m_layout.size())
            continue;
        if (page >= visible.first && page <= visible.second)
            requestPageInfo(page);
        if (m_rendering.size() >= 2)
            break;
        const auto cached = m_pages.constFind(page);
        if (m_rendering.contains(page)
            || (cached != m_pages.constEnd() && qAbs(cached->scale - s) < 0.001 && cached->rotation == m_rotation))
            continue;
        const QSize size = m_layout.at(page).size() * ratio;
        const qreal pixels = qreal(size.width()) * size.height();
        const bool onScreen = page >= visible.first && page <= visible.second;
        if (!onScreen && pixels > NeighbourPixels)
            continue;
        // very large zoom: the picture is capped and drawn larger (a sharper tile view is later work)
        const qreal cap = pixels > MaxPixels ? std::sqrt(MaxPixels / pixels) : 1.0;
        const qreal dpi = s * 72.0 * ratio * cap;
        const int rotation = m_rotation;
        const quint64 generation = m_generation;
        const std::shared_ptr<PaneroPdfDocument> document = m_document;
        m_rendering.insert(page);
        auto *watcher = new QFutureWatcher<QImage>(this);
        connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, page, s, rotation, generation, ratio, cap]() {
            watcher->deleteLater();
            if (generation != m_generation)
                return;
            m_rendering.remove(page);
            QImage image = watcher->result();
            if (!image.isNull()) {
                image.setDevicePixelRatio(ratio * cap);
                Rendered rendered;
                rendered.image = image;
                rendered.scale = s;
                rendered.rotation = rotation;
                m_pages.insert(page, rendered);
                viewport()->update(pageRect(page));
                Q_EMIT pageRendered(page);
            }
            scheduleWork();
        });
        watcher->setFuture(QtConcurrent::run([document, page, dpi, rotation]() {
            return document->render(page, dpi, rotation);
        }));
    }
}

void PaneroPdfView::requestPageInfo(int page)
{
    if (m_words.contains(page) || m_infoLoading.contains(page))
        return;
    m_infoLoading.insert(page);
    const quint64 generation = m_generation;
    const std::shared_ptr<PaneroPdfDocument> document = m_document;
    auto *watcher = new QFutureWatcher<PageInfo>(this);
    connect(watcher, &QFutureWatcher<PageInfo>::finished, this, [this, watcher, page, generation]() {
        watcher->deleteLater();
        if (generation != m_generation)
            return;
        m_infoLoading.remove(page);
        const PageInfo info = watcher->result();
        m_words.insert(page, info.words);
        m_links.insert(page, info.links);
        if (m_selectAllPage == page) {
            m_selectAllPage = -1;
            selectPageText();
        }
        updateCursor(viewport()->mapFromGlobal(QCursor::pos()));
    });
    watcher->setFuture(QtConcurrent::run([document, page]() {
        PageInfo info;
        info.words = document->words(page);
        info.links = document->links(page);
        return info;
    }));
}

// ---- painting ---------------------------------------------------------------

PaneroPdfView::LayerOverlay::LayerOverlay(PaneroPdfView *view)
    : QWidget(view->viewport())
    , m_view(view)
{
    // the layer's drawing lies over the mode's field editors; the mouse goes through
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setFocusPolicy(Qt::NoFocus);
}

void PaneroPdfView::LayerOverlay::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    m_view->paintLayer(painter, event->rect());
}

QColor PaneroPdfView::backgroundColour() const
{
    const QColor window = palette().color(QPalette::Window);
    return window.lightness() < 128 ? window.darker(140) : window.darker(112);
}

void PaneroPdfView::paintEvent(QPaintEvent *event)
{
    QPainter painter(viewport());
    painter.fillRect(event->rect(), backgroundColour());
    if (!m_document)
        return;
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const QColor highlight = palette().color(QPalette::Highlight);
    QColor selection = highlight;
    selection.setAlpha(90);
    // laid on like a highlighter pen: the letters stay black (review 10-6)
    const QColor hit(255, 230, 145);
    const QColor currentHit(255, 170, 80);
    const QPair<int, int> visible = visiblePages();
    QHash<int, QList<int>> selected;
    for (const WordRef &word : qAsConst(m_selection))
        selected[word.page] << word.index;
    for (int page = visible.first; page <= visible.second; ++page) {
        const QRect r = pageRect(page);
        if (!r.intersects(event->rect()))
            continue;
        painter.fillRect(r.adjusted(1, 1, 1, 1), QColor(0, 0, 0, 40)); // a thin shadow
        const auto rendered = m_pages.constFind(page);
        if (rendered != m_pages.constEnd() && rendered->rotation == m_rotation)
            painter.drawImage(QRectF(r), rendered->image);
        else
            painter.fillRect(r, Qt::white);
        painter.setCompositionMode(QPainter::CompositionMode_Multiply);
        for (const QRectF &h : m_hits.value(page))
            painter.fillRect(mapToView(page, h), hit);
        if (page == m_hitPage && !m_hit.isNull()) {
            const QRectF h = mapToView(page, m_hit).adjusted(-1, -1, 1, 1);
            painter.fillRect(h, currentHit);
        }
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        const auto words = m_words.constFind(page);
        if (words != m_words.constEnd()) {
            for (int index : selected.value(page)) {
                if (index >= 0 && index < words->size())
                    painter.fillRect(mapToView(page, words->at(index).box), selection);
            }
        }
        if (page < m_printed.size() && !m_printed[page]) {
            QColor faded = backgroundColour();
            faded.setAlpha(185);
            painter.fillRect(r, faded);
        }
    }
}

void PaneroPdfView::setPrintedPages(const QVector<bool> &printed)
{
    if (printed == m_printed)
        return;
    m_printed = printed;
    viewport()->update();
}

void PaneroPdfView::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    if (m_overlay)
        m_overlay->setGeometry(viewport()->rect());
    relayout();
    if (m_fit != Fit::None)
        Q_EMIT zoomChanged();
}

void PaneroPdfView::scrollContentsBy(int dx, int dy)
{
    Q_UNUSED(dx)
    Q_UNUSED(dy)
    updateCurrentPage();
    scheduleWork();
    viewport()->update();
    Q_EMIT layoutChanged();
}

void PaneroPdfView::changeEvent(QEvent *event)
{
    QAbstractScrollArea::changeEvent(event);
    if (event->type() == QEvent::PaletteChange)
        viewport()->update();
}

// ---- hits -------------------------------------------------------------------

void PaneroPdfView::setHits(const QHash<int, QList<QRectF>> &hits)
{
    m_hits = hits;
    if (hits.isEmpty())
        m_hitPage = -1;
    viewport()->update();
}

void PaneroPdfView::setCurrentHit(int page, const QRectF &hit)
{
    m_hitPage = page;
    m_hit = hit;
    if (page >= 0 && page < m_layout.size()) {
        const QRectF shown = mapToView(page, hit);
        if (!viewport()->rect().contains(shown.toAlignedRect())) {
            verticalScrollBar()->setValue(verticalScrollBar()->value() + qRound(shown.top() - viewport()->height() / 3.0));
            const QRectF again = mapToView(page, hit);
            if (again.left() < 0 || again.right() > viewport()->width())
                horizontalScrollBar()->setValue(horizontalScrollBar()->value() + qRound(again.center().x() - viewport()->width() / 2.0));
        }
    }
    viewport()->update();
}

// ---- selection and links ----------------------------------------------------

int PaneroPdfView::wordAt(const Place &place, bool nearest) const
{
    const auto words = m_words.constFind(place.page);
    if (place.page < 0 || words == m_words.constEnd() || words->isEmpty())
        return -1;
    const QPointF p = place.point;
    int best = -1;
    qreal bestDistance = 0;
    for (int i = 0; i < words->size(); ++i) {
        const QRectF box = words->at(i).box;
        if (box.adjusted(-0.002, -0.002, 0.002, 0.002).contains(p))
            return i;
        if (!nearest)
            continue;
        // the same line counts first: vertical distance weighs more
        const qreal dx = p.x() < box.left() ? box.left() - p.x() : (p.x() > box.right() ? p.x() - box.right() : 0);
        const qreal dy = p.y() < box.top() ? box.top() - p.y() : (p.y() > box.bottom() ? p.y() - box.bottom() : 0);
        const qreal distance = dx + 4 * dy;
        if (best < 0 || distance < bestDistance) {
            best = i;
            bestDistance = distance;
        }
    }
    return best;
}

void PaneroPdfView::selectRange(const WordRef &from, const WordRef &to)
{
    WordRef first = from, last = to;
    if (last.page < first.page || (last.page == first.page && last.index < first.index))
        std::swap(first, last);
    m_selection.clear();
    for (int page = first.page; page <= last.page; ++page) {
        const auto words = m_words.constFind(page);
        if (words == m_words.constEnd()) {
            requestPageInfo(page);
            continue;
        }
        const int start = page == first.page ? first.index : 0;
        const int end = page == last.page ? last.index : words->size() - 1;
        for (int index = start; index <= end; ++index)
            m_selection << WordRef{page, index};
    }
    viewport()->update();
    Q_EMIT selectionChanged();
}

QString PaneroPdfView::selectedText() const
{
    QString text;
    int lastPage = -1;
    for (const WordRef &ref : m_selection) {
        const auto words = m_words.constFind(ref.page);
        if (words == m_words.constEnd() || ref.index >= words->size())
            continue;
        if (lastPage >= 0 && ref.page != lastPage && !text.endsWith(QLatin1Char('\n')))
            text += QLatin1Char('\n');
        lastPage = ref.page;
        const PaneroPdfDocument::Word &word = words->at(ref.index);
        text += word.text;
        if (word.lineEnd)
            text += QLatin1Char('\n');
        else if (word.spaceAfter)
            text += QLatin1Char(' ');
    }
    return text.trimmed();
}

void PaneroPdfView::copySelection() const
{
    const QString text = selectedText();
    if (text.isEmpty())
        return;
    QApplication::clipboard()->setText(text);
    if (QApplication::clipboard()->supportsSelection())
        QApplication::clipboard()->setText(text, QClipboard::Selection);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: pdf copied %d characters: %s", int(text.size()), qPrintable(text.left(60).replace(QLatin1Char('\n'), QLatin1Char('|'))));
}

void PaneroPdfView::clearSelection()
{
    if (m_selection.isEmpty())
        return;
    m_selection.clear();
    viewport()->update();
    Q_EMIT selectionChanged();
}

const PaneroPdfDocument::Link *PaneroPdfView::linkAt(const QPoint &point) const
{
    const Place place = placeAt(point, false);
    const auto links = m_links.constFind(place.page);
    if (place.page < 0 || links == m_links.constEnd())
        return nullptr;
    for (const PaneroPdfDocument::Link &link : *links) {
        if (link.area.contains(place.point))
            return &link;
    }
    return nullptr;
}

void PaneroPdfView::updateCursor(const QPoint &point)
{
    if (!viewport()->rect().contains(point)) {
        return;
    }
    if (m_panning)
        viewport()->setCursor(Qt::ClosedHandCursor);
    else if (linkAt(point))
        viewport()->setCursor(Qt::PointingHandCursor);
    else if (m_pointer == Pointer::Hand)
        viewport()->setCursor(Qt::OpenHandCursor);
    else if (wordAt(placeAt(point, false), false) >= 0)
        viewport()->setCursor(Qt::IBeamCursor);
    else
        viewport()->unsetCursor();
}

void PaneroPdfView::setPointer(Pointer pointer)
{
    if (pointer == m_pointer)
        return;
    m_pointer = pointer;
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: pdf pointer %s", pointer == Pointer::Hand ? "hand" : "select");
    updateCursor(viewport()->mapFromGlobal(QCursor::pos()));
    Q_EMIT pointerChanged();
}

void PaneroPdfView::selectPageText()
{
    if (!m_document || m_currentPage < 0)
        return;
    const auto words = m_words.constFind(m_currentPage);
    if (words == m_words.constEnd()) {
        m_selectAllPage = m_currentPage; // when its words are read
        requestPageInfo(m_currentPage);
        return;
    }
    if (words->isEmpty())
        return;
    selectRange(WordRef{m_currentPage, 0}, WordRef{m_currentPage, int(words->size()) - 1});
    if (QApplication::clipboard()->supportsSelection())
        QApplication::clipboard()->setText(selectedText(), QClipboard::Selection);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: pdf selected the text of page %d: %d words", m_currentPage + 1, int(m_selection.size()));
}

void PaneroPdfView::mousePressEvent(QMouseEvent *event)
{
    if (m_layer && m_layer->mousePress(event))
        return;
    if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && m_pointer == Pointer::Hand)) {
        // the pages follow the pointer
        m_pressPoint = event->pos();
        m_panScroll = QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value());
        m_panning = true;
        m_dragged = false;
        updateCursor(event->pos());
        return;
    }
    if (event->button() != Qt::LeftButton) {
        QAbstractScrollArea::mousePressEvent(event);
        return;
    }
    m_pressPoint = event->pos();
    m_pressPlace = placeAt(event->pos(), true);
    m_selecting = true;
    m_dragged = false;
    if (m_pressPlace.page >= 0)
        requestPageInfo(m_pressPlace.page);
}

void PaneroPdfView::mouseMoveEvent(QMouseEvent *event)
{
    if (m_layer && m_layer->mouseMove(event))
        return;
    if (m_panning) {
        if (!m_dragged && (event->pos() - m_pressPoint).manhattanLength() < QApplication::startDragDistance())
            return;
        m_dragged = true;
        const QPoint moved = event->pos() - m_pressPoint;
        horizontalScrollBar()->setValue(m_panScroll.x() - moved.x());
        verticalScrollBar()->setValue(m_panScroll.y() - moved.y());
        return;
    }
    if (!m_selecting || !(event->buttons() & Qt::LeftButton)) {
        updateCursor(event->pos());
        return;
    }
    if (!m_dragged && (event->pos() - m_pressPoint).manhattanLength() < QApplication::startDragDistance())
        return;
    m_dragged = true;
    const Place end = placeAt(event->pos(), true);
    const int from = wordAt(m_pressPlace, true);
    const int to = wordAt(end, true);
    if (from >= 0 && to >= 0)
        selectRange(WordRef{m_pressPlace.page, from}, WordRef{end.page, to});
}

void PaneroPdfView::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_layer && m_layer->mouseRelease(event))
        return;
    if (m_panning && (event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton)) {
        m_panning = false;
        updateCursor(event->pos());
        if (m_dragged) {
            if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                qInfo("ui: pdf moved the pages to %d,%d", horizontalScrollBar()->value(), verticalScrollBar()->value());
            return;
        }
        if (event->button() == Qt::MiddleButton)
            return;
        // the Hand follows a link that is clicked, as Select does
    } else if (event->button() != Qt::LeftButton || !m_selecting) {
        QAbstractScrollArea::mouseReleaseEvent(event);
        return;
    }
    m_selecting = false;
    if (m_dragged) {
        // X11: the selection is also the middle-click clipboard
        if (QApplication::clipboard()->supportsSelection() && hasSelection())
            QApplication::clipboard()->setText(selectedText(), QClipboard::Selection);
        if (hasSelection())
            Q_EMIT selectionFinished();
        return;
    }
    if (const PaneroPdfDocument::Link *link = linkAt(event->pos())) {
        if (link->page >= 0) {
            if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                qInfo("ui: pdf link to page %d", link->page + 1);
            goToPage(link->page, link->top);
        } else {
            // after this mouse event: the window asks with a pop-up of its own
            const QString url = link->url;
            QTimer::singleShot(0, this, [this, url]() {
                Q_EMIT linkActivated(url);
            });
        }
        return;
    }
    clearSelection();
}

void PaneroPdfView::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (m_layer && m_layer->mousePress(event))
        return;
    if (m_pointer == Pointer::Hand || event->button() != Qt::LeftButton)
        return;
    const Place place = placeAt(event->pos(), false);
    const int word = wordAt(place, false);
    if (word >= 0) {
        selectRange(WordRef{place.page, word}, WordRef{place.page, word});
        if (QApplication::clipboard()->supportsSelection())
            QApplication::clipboard()->setText(selectedText(), QClipboard::Selection);
        Q_EMIT selectionFinished();
    }
}

void PaneroPdfView::contextMenuEvent(QContextMenuEvent *event)
{
    if (!m_document)
        return;
    QMenu menu(this);
    QAction *copy = menu.addAction(PaneroToolIcons::icon(QStringLiteral("edit-copy")), i18n("Copy"), this, &PaneroPdfView::copySelection);
    copy->setShortcut(QKeySequence::Copy);
    copy->setEnabled(hasSelection());
    QAction *all = menu.addAction(i18n("Select All on This Page"), this, &PaneroPdfView::selectPageText);
    all->setShortcut(QKeySequence::SelectAll);
    menu.addSeparator();
    QAction *select = menu.addAction(PaneroToolIcons::icon(QStringLiteral("panero-select")), i18n("Select Text"), this, [this]() {
        setPointer(Pointer::Select);
    });
    select->setShortcut(QKeySequence(Qt::Key_V));
    select->setCheckable(true);
    select->setChecked(m_pointer == Pointer::Select);
    QAction *hand = menu.addAction(PaneroToolIcons::icon(QStringLiteral("panero-hand")), i18n("Hand"), this, [this]() {
        setPointer(Pointer::Hand);
    });
    hand->setShortcut(QKeySequence(Qt::Key_H));
    hand->setCheckable(true);
    hand->setChecked(m_pointer == Pointer::Hand);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: pdf context menu copy=%d", int(copy->isEnabled()));
    menu.exec(event->globalPos());
}

// ---- keys and wheel ---------------------------------------------------------

void PaneroPdfView::wheelEvent(QWheelEvent *event)
{
    if (event->modifiers() & Qt::ControlModifier) {
        if (event->angleDelta().y() > 0)
            zoomIn();
        else if (event->angleDelta().y() < 0)
            zoomOut();
        event->accept();
        return;
    }
    QAbstractScrollArea::wheelEvent(event);
}

void PaneroPdfView::keyPressEvent(QKeyEvent *event)
{
    if (m_layer && m_layer->keyPress(event))
        return;
    QScrollBar *bar = verticalScrollBar();
    if (event->matches(QKeySequence::Copy)) {
        copySelection();
        return;
    }
    if (event->matches(QKeySequence::SelectAll)) {
        selectPageText();
        return;
    }
    if (!(event->modifiers() & ~Qt::KeypadModifier) && (event->key() == Qt::Key_H || event->key() == Qt::Key_V)) {
        setPointer(event->key() == Qt::Key_H ? Pointer::Hand : Pointer::Select);
        return;
    }
    switch (event->key()) {
    case Qt::Key_PageDown:
    case Qt::Key_Space:
        if (event->key() == Qt::Key_Space && (event->modifiers() & Qt::ShiftModifier))
            bar->setValue(bar->value() - viewport()->height() + 40);
        else
            bar->setValue(bar->value() + viewport()->height() - 40);
        return;
    case Qt::Key_PageUp:
    case Qt::Key_Backspace:
        bar->setValue(bar->value() - viewport()->height() + 40);
        return;
    case Qt::Key_Home:
        if (event->modifiers() & Qt::ControlModifier || !event->modifiers()) {
            goToPage(0);
            return;
        }
        break;
    case Qt::Key_End:
        if (event->modifiers() & Qt::ControlModifier || !event->modifiers()) {
            bar->setValue(bar->maximum());
            return;
        }
        break;
    case Qt::Key_Left:
        if (horizontalScrollBar()->maximum() == 0) {
            goToPage(m_currentPage - 1);
            return;
        }
        break;
    case Qt::Key_Right:
        if (horizontalScrollBar()->maximum() == 0) {
            goToPage(m_currentPage + 1);
            return;
        }
        break;
    default:
        break;
    }
    QAbstractScrollArea::keyPressEvent(event);
}
