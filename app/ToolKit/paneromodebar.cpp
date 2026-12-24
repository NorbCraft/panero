/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneromodebar.h"
#include "panerotoolchrome.h"

#include <KAcceleratorManager>
#include <QAction>
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QPainter>

PaneroChip::PaneroChip(const QString &text, QWidget *parent)
    : QToolButton(parent)
{
    setText(text);
    setCheckable(true);
    setAutoRaise(true);
    setToolButtonStyle(Qt::ToolButtonTextOnly);
}

QSize PaneroChip::sizeHint() const
{
    const QFontMetrics metrics = fontMetrics();
    return QSize(metrics.horizontalAdvance(text()) + 22, metrics.height() + 12);
}

void PaneroChip::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const bool segment = property("segment").toBool();
    const QRectF box = QRectF(rect()).adjusted(1, 1, -1, -1);
    const qreal radius = segment ? 6 : box.height() / 2;
    QColor ink = palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);
    if (isChecked()) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(palette().color(QPalette::Highlight));
        painter.drawRoundedRect(box, radius, radius);
        ink = palette().color(QPalette::HighlightedText);
    } else {
        QColor fill = ink;
        fill.setAlpha(isDown() ? 50 : underMouse() ? 25 : 0);
        QColor border = ink;
        border.setAlpha(segment ? 0 : 70);
        painter.setPen(border.alpha() ? QPen(border, 1) : Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(box, radius, radius);
    }
    if (hasFocus()) {
        painter.setPen(QPen(palette().color(QPalette::Highlight), 1.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(box.adjusted(-0.25, -0.25, 0.25, 0.25), radius, radius);
    }
    painter.setPen(ink);
    painter.drawText(rect(), Qt::AlignCenter | Qt::TextHideMnemonic, text());
}

PaneroSegmented::PaneroSegmented(QWidget *parent)
    : QWidget(parent)
    , m_group(new QButtonGroup(this))
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(3, 3, 3, 3);
    layout->setSpacing(2);
    m_group->setExclusive(true);
    connect(m_group, &QButtonGroup::idClicked, this, &PaneroSegmented::currentChanged);
}

void PaneroSegmented::addOption(const QString &text, const QString &toolTip)
{
    auto *chip = new PaneroChip(text, this);
    chip->setProperty("segment", true);
    chip->setToolTip(toolTip);
    chip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    const int index = m_group->buttons().size();
    m_group->addButton(chip, index);
    layout()->addWidget(chip);
    if (index == 0)
        chip->setChecked(true);
}

int PaneroSegmented::current() const
{
    return m_group->checkedId();
}

void PaneroSegmented::setCurrent(int index)
{
    if (auto *button = m_group->button(index))
        button->setChecked(true);
}

void PaneroSegmented::setPreferredWidth(int width)
{
    m_preferredWidth = width;
    updateGeometry();
}

QSize PaneroSegmented::sizeHint() const
{
    return QWidget::sizeHint().expandedTo(QSize(m_preferredWidth, 0));
}

void PaneroSegmented::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    QColor fill = palette().color(QPalette::WindowText);
    fill.setAlpha(18);
    QColor border = palette().color(QPalette::WindowText);
    border.setAlpha(45);
    painter.setPen(QPen(border, 1));
    painter.setBrush(fill);
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
}

PaneroModeBar::PaneroModeBar(const QString &title, const QString &name, QMainWindow *window)
    : PaneroBar(title, window)
{
    setObjectName(name);
    setContextMenuPolicy(Qt::PreventContextMenu);
    setContentsMargins(6, 2, 6, 2);
    // Its buttons keep their short labels; no accelerators are added.
    KAcceleratorManager::setNoAccel(this);
    window->addToolBar(Qt::TopToolBarArea, this);
    hide();
}

QToolButton *PaneroModeBar::addButton(QAction *action, Qt::ToolButtonStyle style)
{
    auto *button = new PaneroBarButton(this);
    button->setDefaultAction(action);
    button->applyStyle(style);
    addWidget(button);
    return button;
}

QToolButton *PaneroModeBar::addFixed(QAction *action)
{
    QToolButton *button = addButton(action, Qt::ToolButtonTextBesideIcon);
    keep(button);
    return button;
}

void PaneroModeBar::addStretch()
{
    addSpace(true);
}

void PaneroModeBar::addGap(int width)
{
    addSpace(false, width);
}

QLabel *PaneroModeBar::addTitle()
{
    auto *label = new PaneroBarLabel(this);
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    addWidget(label);
    return label;
}

PaneroHeaderButton *PaneroModeBar::addPrimary(QAction *action)
{
    auto *button = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, this);
    button->setDefaultAction(action);
    button->setIconSize(QSize(20, 20));
    button->applyStyle(Qt::ToolButtonTextOnly);
    keep(button);
    addWidget(button);
    return button;
}
