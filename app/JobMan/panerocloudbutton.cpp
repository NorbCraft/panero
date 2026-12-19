/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerocloudbutton.h"
#include "paneroactivitywindow.h"

#include "../icon.h"

#include <QMoveEvent>
#include <QPainter>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

#include <KI18n/KLocalizedString>

#include <cstdio>

namespace
{
const char *stateName(PaneroActivitySource::State state)
{
    switch (state) {
    case PaneroActivitySource::UpToDate:
        return "uptodate";
    case PaneroActivitySource::Syncing:
        return "syncing";
    case PaneroActivitySource::Paused:
        return "paused";
    case PaneroActivitySource::Offline:
        return "offline";
    case PaneroActivitySource::Error:
        return "error";
    }
    return "?";
}

QColor faded(QColor color, qreal alpha)
{
    color.setAlphaF(alpha);
    return color;
}
} // namespace

/// The Cloud button: drawn like the Activity button beside it (the ring as large as
/// the button, the icon inside), with the state badge of the Activity's places.
class PaneroCloudButton : public QToolButton
{
public:
    explicit PaneroCloudButton(QWidget *parent)
        : QToolButton(parent)
    {
        m_spin.setInterval(40);
        connect(&m_spin, &QTimer::timeout, this, [this]() {
            m_angle = (m_angle + 10) % 360;
            QWidget::update();
        });
    }

    void setState(const PaneroActivitySource &state, int drives, int running, int percent)
    {
        const bool changed = state.state != m_state.state || drives != m_drives;
        m_state = state;
        m_drives = drives;
        m_running = running;
        m_percent = percent;
        updateSpin();
        QWidget::update();
        if (changed)
            trace();
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event)
        QStylePainter painter(this);
        QStyleOptionToolButton option;
        initStyleOption(&option);
        option.icon = QIcon();
        option.text.clear();
        option.toolButtonStyle = Qt::ToolButtonIconOnly;
        painter.drawComplexControl(QStyle::CC_ToolButton, option); // the hover and pressed look
        QPainter &p = painter;
        p.setRenderHint(QPainter::Antialiasing);
        const QPalette pal = palette();
        const QColor ink = pal.color(QPalette::ButtonText);
        const int side = qMin(width(), height());
        const QPointF centre = QRectF(rect()).center();

        const qreal pen = qMax<qreal>(3.0, side / 11.0);
        const QRectF square(centre.x() - side / 2.0 + 2, centre.y() - side / 2.0 + 2, side - 4, side - 4);
        const QRectF ring = square.adjusted(pen / 2 + 1, pen / 2 + 1, -pen / 2 - 1, -pen / 2 - 1);
        p.setPen(QPen(faded(ink, 0.2), pen));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(ring);
        if (busy()) {
            QPen arc(pal.color(QPalette::Highlight), pen);
            arc.setCapStyle(Qt::RoundCap);
            p.setPen(arc);
            if (m_percent >= 0)
                p.drawArc(ring, 90 * 16, -qMax(8, m_percent * 360 / 100) * 16);
            else
                p.drawArc(ring, (90 - m_angle) * 16, -90 * 16); // size not known: a turning quarter
        }
        const int inner = int(ring.width() - 2 * pen - 2);
        const QRect iconRect(int(ring.center().x() - inner / 2.0), int(ring.center().y() - inner / 2.0), inner, inner);
        const QIcon icon = m_state.icon.isNull() ? Icon(QStringLiteral("folder-cloud")) : m_state.icon;
        icon.paint(&p, iconRect, Qt::AlignCenter, m_state.state == PaneroActivitySource::Offline ? QIcon::Disabled : QIcon::Normal);
        // not connected: only the grey icon (drives connect when opened, nothing is wrong)
        if (m_state.state == PaneroActivitySource::Error || (!busy() && m_state.state != PaneroActivitySource::Offline)) {
            // the badge in the lower right corner, ringed with the toolbar's colour
            const int b = qMax(9, int(side * 0.42));
            const QRectF where(square.right() - b + 1, square.bottom() - b + 1, b, b);
            p.setPen(Qt::NoPen);
            p.setBrush(pal.color(QPalette::Window));
            p.drawEllipse(where.adjusted(-1.5, -1.5, 1.5, 1.5));
            p.drawPixmap(where.topLeft(), PaneroActivityView::stateBadge(m_state.state, b, devicePixelRatioF()));
        }
    }

    void showEvent(QShowEvent *event) override
    {
        QToolButton::showEvent(event);
        updateSpin();
        trace();
    }

    void hideEvent(QHideEvent *event) override
    {
        QToolButton::hideEvent(event);
        updateSpin();
    }

    void moveEvent(QMoveEvent *event) override
    {
        QToolButton::moveEvent(event);
        if (isVisible())
            trace(); // the Activity button beside it grows while files are copied
    }

private:
    bool busy() const { return m_running > 0 || m_state.state == PaneroActivitySource::Syncing; }

    void updateSpin()
    {
        const bool spin = isVisible() && busy() && m_percent < 0 && m_state.state != PaneroActivitySource::Error;
        if (spin && !m_spin.isActive())
            m_spin.start();
        else if (!spin)
            m_spin.stop();
    }

    void trace() const
    {
        if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE") || !isVisible() || m_drives < 0)
            return;
        const QPoint at = mapToGlobal(rect().center());
        fprintf(stderr, "ui: cloud button drives=%d state=%s running=%d at %d,%d\n", m_drives, stateName(m_state.state), m_running, at.x(),
                at.y());
    }

    PaneroActivitySource m_state;
    int m_drives = -1;
    int m_running = 0;
    int m_percent = -1;
    int m_angle = 0;
    QTimer m_spin;
};

PaneroCloudAction::PaneroCloudAction(QObject *parent)
    : QWidgetAction(parent)
{
    setText(i18n("Cloud Drives"));
    setIcon(Icon(QStringLiteral("folder-cloud")));
    setVisible(false); // until a cloud drive is set up
    connect(PaneroActivity::self(), &PaneroActivity::changed, this, &PaneroCloudAction::update);
    // from a menu or a shortcut: the flyout under the toolbar button
    connect(this, &QAction::triggered, this, [this]() {
        if (!PaneroActivityView::isFlyoutVisible(PaneroActivityView::Scope::Cloud))
            popup();
    });
    update();
}

void PaneroCloudAction::popup()
{
    for (QWidget *widget : createdWidgets()) {
        auto *button = qobject_cast<QToolButton *>(widget);
        if (button && button->isVisible()) {
            PaneroActivityView::showFlyout(button, false, PaneroActivityView::Scope::Cloud);
            return;
        }
    }
    PaneroActivityView::showFlyout(nullptr, false, PaneroActivityView::Scope::Cloud);
}

void PaneroCloudAction::update()
{
    PaneroActivity *activity = PaneroActivity::self();
    const bool any = activity->hasCloud();
    if (any != isVisible()) {
        setVisible(any);
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            fprintf(stderr, "ui: cloud button visible=%d\n", any ? 1 : 0);
    }
    if (!any)
        return;
    const PaneroActivitySource state = activity->cloudOverall();
    int drives = 0;
    for (const PaneroActivitySource &s : activity->sources())
        drives += s.id != QLatin1String("files");
    int running = 0;
    qint64 done = 0, total = 0;
    for (const PaneroActivityTransfer &t : activity->transfers()) {
        if (t.source == QLatin1String("files"))
            continue;
        ++running;
        if (t.total > 0 && t.done >= 0) {
            done += qMin(t.done, t.total);
            total += t.total;
        }
    }
    const int percent = total > 0 ? int(done * 100 / total) : -1;
    if (drives == m_drives && running == m_running && percent == m_percent && state.state == m_state.state
        && state.status == m_state.status && state.detail == m_state.detail
        && (drives != 1 || state.icon.cacheKey() == m_state.icon.cacheKey()))
        return;
    m_state = state;
    m_drives = drives;
    m_running = running;
    m_percent = percent;

    // the tooltip: the drive (or "Cloud drives"), its state and what runs
    QStringList lines;
    lines << i18nc("cloud button tooltip: drive, state", "%1: %2", drives == 1 ? state.label.isEmpty() ? text() : state.label : text(),
                   state.status);
    if (running > 0 && percent >= 0)
        lines << i18np("1 transfer running · %2 %", "%1 transfers running · %2 %", running, percent);
    if (!state.detail.isEmpty() && state.detail != state.status)
        lines << state.detail;
    const QString tip = lines.join(QLatin1Char('\n'));
    setToolTip(tip);
    for (QWidget *w : createdWidgets()) {
        if (auto *button = dynamic_cast<PaneroCloudButton *>(w)) {
            button->setToolTip(tip);
            button->setState(state, drives, running, percent);
        }
    }
}

QWidget *PaneroCloudAction::createWidget(QWidget *parent)
{
    auto *bar = qobject_cast<QToolBar *>(parent);
    if (!bar)
        return nullptr; // menus: a normal entry
    auto *button = new PaneroCloudButton(parent);
    button->setObjectName(QStringLiteral("panero_cloud_button"));
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::NoFocus);
    connect(button, &QToolButton::clicked, button, [button]() { PaneroActivityView::toggleFlyout(button, PaneroActivityView::Scope::Cloud); });
    button->setIcon(icon());
    button->setToolTip(toolTip());
    button->setText(text());
    button->setIconSize(bar->iconSize());
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    connect(bar, &QToolBar::iconSizeChanged, button, &QToolButton::setIconSize);
    if (m_drives >= 0)
        button->setState(m_state, m_drives, m_running, m_percent);
    return button;
}
