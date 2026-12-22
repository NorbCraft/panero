/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroprintsheetview.h"
#include "../compat/paneroqtcompat.h"

#include <KLocalizedString>

#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QToolButton>
#include <QWheelEvent>

#include <cmath>
#include <cstdio>

namespace
{
constexpr int padding = 28; ///< around and between the sheets
constexpr int barRoom = 64; ///< below the last sheet, so the bar covers nothing
constexpr double maximumZoom = 6;

/// The sheet bar's rounded background, as the viewer's floating panels.
class SheetBar : public QWidget
{
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QColor fill = palette().color(QPalette::Window);
        fill.setAlpha(240);
        QColor border = palette().color(QPalette::WindowText);
        border.setAlpha(45);
        painter.setPen(QPen(border, 1));
        painter.setBrush(fill);
        const double radius = height() / 2.0;
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    }
};
}

PaneroPrintSheetView::PaneroPrintSheetView(PaneroPrintLayout *layout, QWidget *parent)
    : QAbstractScrollArea(parent)
    , m_layout(layout)
{
    setFrameShape(QFrame::NoFrame);
    setMinimumSize(320, 360);
    setFocusPolicy(Qt::StrongFocus);
    viewport()->setMouseTracking(true);
    setAccessibleName(i18n("Sheets"));
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    // ‹ Sheet 1 of 2 ›, large enough to be seen (owner, 0.5.0~dev.2 test).
    m_bar = new SheetBar(viewport());
    auto *row = new QHBoxLayout(m_bar);
    row->setContentsMargins(6, 4, 6, 4);
    row->setSpacing(6);
    auto button = [this](const QString &icon, const QString &name) {
        auto *b = new QToolButton(m_bar);
        b->setIcon(QIcon::fromTheme(icon));
        b->setIconSize(QSize(22, 22));
        b->setFixedSize(40, 40);
        b->setAutoRaise(true);
        b->setAccessibleName(name);
        b->setToolTip(name);
        return b;
    };
    m_previous = button(QStringLiteral("go-previous"), i18n("Previous sheet"));
    m_next = button(QStringLiteral("go-next"), i18n("Next sheet"));
    m_barLabel = new QLabel(m_bar);
    QFont font = m_barLabel->font();
    font.setBold(true);
    m_barLabel->setFont(font);
    row->addWidget(m_previous);
    row->addWidget(m_barLabel);
    row->addWidget(m_next);
    m_bar->hide();
    connect(m_previous, &QToolButton::clicked, this, [this]() { showSheet(sheet() - 1); });
    connect(m_next, &QToolButton::clicked, this, [this]() { showSheet(sheet() + 1); });
}

void PaneroPrintSheetView::setImages(const PaneroPrintRender::Images &images)
{
    m_images = images;
    viewport()->update();
}

void PaneroPrintSheetView::setPreviewImage(int item, const QImage &image)
{
    if (image.isNull())
        m_images.byItem.remove(item);
    else
        m_images.byItem.insert(item, image);
    viewport()->update();
}

void PaneroPrintSheetView::setEmptyText(const QString &text)
{
    m_emptyText = text;
    viewport()->update();
}

void PaneroPrintSheetView::layoutChanged()
{
    if (m_selected >= m_layout->placements.size())
        m_selected = -1;
    updateScrollRange();
    updateBar();
    viewport()->update();
}

double PaneroPrintSheetView::scale() const
{
    const QSizeF paper = m_layout->paperMm();
    if (paper.isEmpty())
        return 1;
    const double fit = std::min((viewport()->width() - 2.0 * padding) / paper.width(),
                                (viewport()->height() - 2.0 * padding - barRoom / 2.0) / paper.height());
    return std::max(0.05, fit) * m_zoom;
}

QSizeF PaneroPrintSheetView::contentSize() const
{
    const QSizeF page = m_layout->paperMm() * scale();
    const int sheets = std::max(1, m_layout->sheets);
    return QSizeF(page.width() + 2 * padding, sheets * (page.height() + padding) + padding + (sheets > 1 ? barRoom : 0));
}

QPointF PaneroPrintSheetView::sheetOrigin(int sheet) const
{
    const QSizeF page = m_layout->paperMm() * scale();
    const QSizeF content = contentSize();
    const double x = content.width() <= viewport()->width() ? (viewport()->width() - page.width()) / 2
                                                             : padding - horizontalScrollBar()->value();
    const double top = content.height() <= viewport()->height() ? (viewport()->height() - content.height()) / 2
                                                                 : -verticalScrollBar()->value();
    return QPointF(x, top + padding + sheet * (page.height() + padding));
}

void PaneroPrintSheetView::updateScrollRange()
{
    const QSizeF content = contentSize();
    const QSize area = viewport()->size();
    horizontalScrollBar()->setRange(0, std::max(0, int(std::ceil(content.width() - area.width()))));
    verticalScrollBar()->setRange(0, std::max(0, int(std::ceil(content.height() - area.height()))));
    horizontalScrollBar()->setPageStep(area.width());
    verticalScrollBar()->setPageStep(area.height());
    horizontalScrollBar()->setSingleStep(40);
    verticalScrollBar()->setSingleStep(40);
}

int PaneroPrintSheetView::sheet() const
{
    // The sheet nearest the middle of the view.
    const double middle = viewport()->height() / 2.0;
    const double pageHeight = m_layout->paperMm().height() * scale();
    int best = 0;
    double distance = 1e18;
    for (int i = 0; i < std::max(1, m_layout->sheets); ++i) {
        const double centre = sheetOrigin(i).y() + pageHeight / 2;
        if (std::fabs(centre - middle) < distance) {
            distance = std::fabs(centre - middle);
            best = i;
        }
    }
    return best;
}

void PaneroPrintSheetView::showSheet(int sheet)
{
    sheet = std::max(0, std::min(sheet, m_layout->sheets - 1));
    const double pageHeight = m_layout->paperMm().height() * scale();
    const double target = sheetOrigin(sheet).y() + verticalScrollBar()->value() + pageHeight / 2 - viewport()->height() / 2.0;
    verticalScrollBar()->setValue(int(std::lround(target)));
    updateBar();
    viewport()->update();
}

void PaneroPrintSheetView::updateBar()
{
    const int sheets = m_layout->sheets;
    m_bar->setVisible(sheets > 1);
    if (sheets <= 1)
        return;
    const int shown = sheet();
    m_barLabel->setText(i18nc("@info", "Sheet %1 of %2", shown + 1, sheets));
    m_previous->setEnabled(shown > 0);
    m_next->setEnabled(shown + 1 < sheets);
    m_bar->adjustSize();
    m_bar->move((viewport()->width() - m_bar->width()) / 2, viewport()->height() - m_bar->height() - 12);
    m_bar->raise();
    if (shown != m_shownSheet) {
        m_shownSheet = shown;
        Q_EMIT sheetChanged(shown);
    }
}

int PaneroPrintSheetView::selectedItem() const
{
    if (m_selected < 0 || m_selected >= m_layout->placements.size())
        return 0;
    return m_layout->placements[m_selected].item;
}

void PaneroPrintSheetView::selectItem(int item)
{
    // The copy chosen on the sheet stays selected.
    if (m_selected >= 0 && m_selected < m_layout->placements.size() && item && m_layout->placements[m_selected].item == item) {
        viewport()->update();
        return;
    }
    m_selected = -1;
    for (int i = 0; i < m_layout->placements.size() && item; ++i) {
        if (m_layout->placements[i].item == item) {
            m_selected = i;
            break;
        }
    }
    if (m_selected >= 0) {
        // Shown when it is not on screen.
        const QRectF r = widgetRect(m_selected);
        if (!QRectF(viewport()->rect()).intersects(r))
            showSheet(m_layout->placements[m_selected].sheet);
    }
    viewport()->update();
}

QRectF PaneroPrintSheetView::widgetRect(int index) const
{
    if (index < 0 || index >= m_layout->placements.size())
        return QRectF();
    const auto &p = m_layout->placements[index];
    const QRectF mm = m_layout->rectMm(p);
    return QRectF(sheetOrigin(p.sheet) + mm.topLeft() * scale(), mm.size() * scale());
}

int PaneroPrintSheetView::sheetAt(const QPointF &position) const
{
    const QSizeF page = m_layout->paperMm() * scale();
    for (int i = 0; i < std::max(1, m_layout->sheets); ++i)
        if (QRectF(sheetOrigin(i), page).contains(position))
            return i;
    return -1;
}

int PaneroPrintSheetView::placementAt(const QPointF &position) const
{
    // The one painted last (on top) wins.
    for (int i = m_layout->placements.size() - 1; i >= 0; --i)
        if (widgetRect(i).contains(position))
            return i;
    return -1;
}

void PaneroPrintSheetView::paintEvent(QPaintEvent *)
{
    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing);
    // The viewer's canvas, a little darker so the white paper stands out.
    painter.fillRect(viewport()->rect(), palette().color(QPalette::Window).darker(106));
    const double s = scale();
    const QSizeF paperMm = m_layout->paperMm();
    const QRectF printable = m_layout->printableMm();
    const QRectF visible = QRectF(viewport()->rect());

    for (int sheet = 0; sheet < std::max(1, m_layout->sheets); ++sheet) {
        const QPointF o = sheetOrigin(sheet);
        const QRectF paper(o, paperMm * s);
        if (!paper.adjusted(-6, -6, 6, 6).intersects(visible))
            continue;
        // The paper with a soft shadow.
        for (int i = 1; i <= 4; ++i)
            painter.fillRect(paper.translated(0, i).adjusted(-i / 2.0, 0, i / 2.0, 0), QColor(0, 0, 0, 14));
        painter.fillRect(paper, Qt::white);

        painter.save();
        painter.translate(o);
        painter.scale(s, s);
        // What the printer cannot reach, lightly shaded.
        QPainterPath outside;
        outside.addRect(QRectF(QPointF(0, 0), paperMm));
        outside.addRect(printable);
        outside.setFillRule(Qt::OddEvenFill);
        painter.fillPath(outside, QColor(0, 0, 0, 18));
        if (printable.size() != paperMm) {
            painter.setPen(QPen(QColor(0, 0, 0, 60), 0, Qt::DashLine));
            painter.drawRect(printable);
        }

        PaneroPrintRender::paintSheet(painter, *m_layout, sheet, m_images);

        // Problems in red, the selection as a frame only (owner, dev.2:
        // nothing lighter), a warning mark on low resolution.
        for (int i = 0; i < m_layout->placements.size(); ++i) {
            const auto &p = m_layout->placements[i];
            if (p.sheet != sheet)
                continue;
            const QRectF r = m_layout->rectMm(p);
            if (m_images.byItem.value(p.item).isNull())
                painter.fillRect(r, QColor(0, 0, 0, 25));
            const PaneroPrintItem *item = m_layout->item(p.item);
            if (item && item->fit) {
                painter.setPen(QPen(QColor(0, 0, 0, 40), 0));
                painter.drawRect(r);
            }
            if (m_layout->problems(i) != PaneroPrintLayout::None) {
                painter.setPen(QPen(QColor(220, 40, 40), 2 / s));
                painter.setBrush(Qt::NoBrush);
                painter.drawRect(r);
            }
            if (i == m_selected) {
                painter.setPen(QPen(palette().color(QPalette::Highlight), 3 / s));
                painter.setBrush(Qt::NoBrush);
                painter.drawRect(r.adjusted(-1.5 / s, -1.5 / s, 1.5 / s, 1.5 / s));
            }
            if (item && item->ppi() > 0 && item->ppi() < PaneroPrintLayout::softPpi) {
                const double size = 18 / s;
                const QRectF badge(r.right() - size - 2 / s, r.top() + 2 / s, size, size);
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(255, 255, 255, 220));
                painter.drawEllipse(badge.adjusted(-1 / s, -1 / s, 1 / s, 1 / s));
                painter.drawPixmap(badge, QIcon::fromTheme(QStringLiteral("data-warning")).pixmap(QSize(18, 18) * devicePixelRatioF()),
                                   QRectF());
            }
        }
        painter.restore();
        if (m_layout->placements.isEmpty() && !m_emptyText.isEmpty()) {
            painter.setPen(palette().color(QPalette::PlaceholderText));
            painter.drawText(paper.adjusted(16, 16, -16, -16), Qt::AlignCenter | Qt::TextWordWrap, m_emptyText);
        }
    }
}

void PaneroPrintSheetView::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    const int shown = sheet();
    updateScrollRange();
    if (m_layout->sheets > 1 && !qFuzzyCompare(m_zoom, 1.0))
        showSheet(shown);
    updateBar();
}

void PaneroPrintSheetView::scrollContentsBy(int, int)
{
    // Everything is painted at its scrolled place; the bar stays.
    updateBar();
    viewport()->update();
}

void PaneroPrintSheetView::zoomAt(double factor, const QPointF &position)
{
    const double before = scale();
    const QPointF content(position.x() + horizontalScrollBar()->value(), position.y() + verticalScrollBar()->value());
    const QPointF originBefore = sheetOrigin(0) + QPointF(horizontalScrollBar()->value(), verticalScrollBar()->value());
    m_zoom = std::max(1.0, std::min(maximumZoom, m_zoom * factor));
    updateScrollRange();
    // The point under the pointer stays there.
    const double ratio = scale() / before;
    const QPointF originAfter = sheetOrigin(0) + QPointF(horizontalScrollBar()->value(), verticalScrollBar()->value());
    const QPointF wanted = originAfter + (content - originBefore) * ratio;
    horizontalScrollBar()->setValue(int(std::lround(wanted.x() - position.x())));
    verticalScrollBar()->setValue(int(std::lround(wanted.y() - position.y())));
    updateBar();
    viewport()->update();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: print sheet zoom=%s\n", qPrintable(QString::number(m_zoom, 'f', 2)));
}

void PaneroPrintSheetView::wheelEvent(QWheelEvent *event)
{
    // Ctrl+wheel zooms at the pointer; the wheel scrolls through the sheets.
    if (event->modifiers() & Qt::ControlModifier) {
        const int delta = event->angleDelta().y();
        if (delta != 0)
            zoomAt(delta > 0 ? 1.25 : 0.8, event->position());
        event->accept();
        return;
    }
    QAbstractScrollArea::wheelEvent(event);
}

void PaneroPrintSheetView::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_PageDown:
        showSheet(sheet() + 1);
        return;
    case Qt::Key_PageUp:
        showSheet(sheet() - 1);
        return;
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        zoomAt(1.25, QPointF(viewport()->width() / 2.0, viewport()->height() / 2.0));
        return;
    case Qt::Key_Minus:
        zoomAt(0.8, QPointF(viewport()->width() / 2.0, viewport()->height() / 2.0));
        return;
    case Qt::Key_0:
        m_zoom = 1;
        updateScrollRange();
        updateBar();
        viewport()->update();
        return;
    default:
        break;
    }
    QAbstractScrollArea::keyPressEvent(event);
}

void PaneroPrintSheetView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    setFocus();
    const int at = placementAt(PaneroQt::position(event));
    if (at != m_selected) {
        m_selected = at;
        viewport()->update();
        Q_EMIT selectionChanged(selectedItem());
    }
    if (at < 0)
        return;
    m_dragging = true;
    const auto &p = m_layout->placements[at];
    m_pressMm = (PaneroQt::position(event) - sheetOrigin(p.sheet)) / scale();
    m_startTopLeft = p.topLeftMm;
    viewport()->setCursor(Qt::SizeAllCursor);
}

void PaneroPrintSheetView::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragging || m_selected < 0) {
        const int at = placementAt(PaneroQt::position(event));
        viewport()->setCursor(at >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        return;
    }
    const auto &p = m_layout->placements[m_selected];
    const QPointF mm = (PaneroQt::position(event) - sheetOrigin(p.sheet)) / scale();
    m_layout->move(m_selected, m_startTopLeft + mm - m_pressMm, 6 / scale());
    viewport()->update();
}

void PaneroPrintSheetView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_dragging)
        return;
    m_dragging = false;
    viewport()->setCursor(Qt::PointingHandCursor);
    if (m_selected >= 0 && m_layout->placements[m_selected].topLeftMm != m_startTopLeft) {
        trace("moved");
        Q_EMIT moved();
    }
}

void PaneroPrintSheetView::mouseDoubleClickEvent(QMouseEvent *event)
{
    const int at = placementAt(PaneroQt::position(event));
    if (at < 0)
        return;
    m_dragging = false;
    Q_EMIT cropRequested(m_layout->placements[at].item);
}

void PaneroPrintSheetView::trace(const char *what) const
{
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        return;
    QString text = QString::fromLatin1("ui: print %1 sheet=%2/%3 selected=%4").arg(QLatin1String(what)).arg(sheet() + 1).arg(m_layout->sheets).arg(m_selected);
    if (m_selected >= 0 && m_selected < m_layout->placements.size()) {
        const auto &p = m_layout->placements[m_selected];
        const QRectF r = m_layout->rectMm(p);
        text += QString::fromLatin1(" rect=%1,%2,%3x%4")
                    .arg(QString::number(r.x(), 'f', 1), QString::number(r.y(), 'f', 1), QString::number(r.width(), 'f', 1),
                         QString::number(r.height(), 'f', 1));
    }
    fprintf(stderr, "%s\n", qPrintable(text));
}
