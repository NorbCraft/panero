/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroviewerchrome.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QToolButton>

PaneroFloatingPanel::PaneroFloatingPanel(QWidget *parent, int radius)
    : QWidget(parent)
    , m_radius(radius)
{
}

void PaneroFloatingPanel::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    QColor fill = palette().color(QPalette::Window);
    fill.setAlpha(235);
    QColor border = palette().color(QPalette::WindowText);
    border.setAlpha(40);
    painter.setPen(QPen(border, 1));
    painter.setBrush(fill);
    const double radius = qMin<double>(m_radius, height() / 2.0);
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
}

PaneroViewerNotice::PaneroViewerNotice(QWidget *area, QWidget *parent)
    : PaneroFloatingPanel(parent, 18)
    , m_area(area)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(16, 6, 8, 6);
    layout->setSpacing(12);
    m_text = new QLabel(this);
    m_text->setTextFormat(Qt::PlainText);
    m_action = new QToolButton(this);
    m_action->setAutoRaise(true);
    layout->addWidget(m_text);
    layout->addWidget(m_action);
    m_hide.setSingleShot(true);
    m_delay.setSingleShot(true);
    m_delay.setInterval(300);
    connect(&m_hide, &QTimer::timeout, this, &PaneroViewerNotice::dismiss);
    connect(&m_delay, &QTimer::timeout, this, [this]() { present(m_busyText, QString(), 0); });
    connect(m_action, &QToolButton::clicked, this, [this]() {
        const auto callback = m_callback;
        dismiss();
        if (callback)
            callback();
    });
    m_area->installEventFilter(this);
    hide();
}

void PaneroViewerNotice::showMessage(const QString &text, const QString &actionText, const std::function<void()> &action)
{
    m_delay.stop();
    m_callback = action;
    present(text, actionText, actionText.isEmpty() ? 3000 : 6000);
}

void PaneroViewerNotice::showBusy(const QString &text)
{
    m_busyText = text;
    m_callback = {};
    if (isVisible())
        present(text, QString(), 0);
    else
        m_delay.start();
}

void PaneroViewerNotice::dismiss()
{
    m_delay.stop();
    m_hide.stop();
    m_callback = {};
    hide();
}

void PaneroViewerNotice::setBottomMargin(int margin)
{
    m_bottomMargin = margin;
    if (isVisible())
        place();
}

void PaneroViewerNotice::present(const QString &text, const QString &actionText, int timeout)
{
    m_text->setText(text);
    m_action->setText(actionText);
    m_action->setVisible(!actionText.isEmpty());
    if (timeout > 0)
        m_hide.start(timeout);
    else
        m_hide.stop();
    adjustSize();
    place();
    show();
    raise();
}

void PaneroViewerNotice::place()
{
    const QRect area = m_area->geometry();
    adjustSize();
    move(area.center().x() - width() / 2, area.bottom() - height() - 16 - m_bottomMargin);
}

bool PaneroViewerNotice::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_area && isVisible() && (event->type() == QEvent::Resize || event->type() == QEvent::Move))
        place();
    return PaneroFloatingPanel::eventFilter(watched, event);
}
