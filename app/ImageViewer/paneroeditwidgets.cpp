/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroeditwidgets.h"

#include <KLocalizedString>

#include <QButtonGroup>
#include <QCheckBox>
#include <QGridLayout>
#include <QIcon>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QAbstractSpinBox>
#include <QLineEdit>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <cmath>

namespace
{
constexpr int trackHeight = 22;
constexpr int handleRadius = 7;
constexpr QChar minusSign(0x2212);

QElapsedTimer &scrollClock()
{
    static QElapsedTimer clock;
    return clock;
}
}

PaneroSlider::PaneroSlider(const QString &name, int minimum, int maximum, QWidget *parent)
    : QWidget(parent)
    , m_minimum(minimum)
    , m_maximum(maximum)
{
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(name);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 2, 0, trackHeight);
    layout->setSpacing(0);
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    m_name = new QLabel(name, this);
    m_field = new QLineEdit(this);
    m_field->setFrame(false);
    m_field->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_field->setFocusPolicy(Qt::ClickFocus);
    // Plain text until it is pointed at or typed in.
    m_field->setStyleSheet(QStringLiteral("QLineEdit { background: transparent; border: none; border-radius: 4px; padding: 0 2px; }"
                                          " QLineEdit:hover, QLineEdit:focus { background: palette(base); }"));
    m_field->setAccessibleName(i18nc("@info accessible name of a slider's value", "%1 value", name));
    m_field->setToolTip(i18n("Click to type a value. Double-click the slider to reset it."));
    // Values line up in columns (tabular figures where the font has them).
    QFont figures = m_field->font();
    figures.setStyleHint(QFont::System);
    m_field->setFont(figures);
    row->addWidget(m_name);
    row->addStretch();
    row->addWidget(m_field);
    layout->addLayout(row);
    m_commit.setSingleShot(true);
    m_commit.setInterval(600);
    connect(&m_commit, &QTimer::timeout, this, [this]() { Q_EMIT valueChanged(m_value, true); });
    connect(m_field, &QLineEdit::editingFinished, this, &PaneroSlider::applyTyped);
    showValue();
}

void PaneroSlider::setValue(int value)
{
    m_value = qBound(m_minimum, value, m_maximum);
    if (!m_field->hasFocus())
        showValue();
    update();
}

void PaneroSlider::setDefaultValue(int value)
{
    m_default = qBound(m_minimum, value, m_maximum);
    update();
}

void PaneroSlider::setSteps(int single, int page)
{
    m_single = qMax(1, single);
    m_page = qMax(m_single, page);
}

void PaneroSlider::setFormat(int decimals, const QString &suffix, bool showSign)
{
    m_decimals = decimals;
    m_suffix = suffix;
    m_sign = showSign;
    showValue();
}

void PaneroSlider::setGradient(const QVector<QColor> &colours)
{
    m_gradient = colours;
    update();
}

void PaneroSlider::noteScrolling()
{
    scrollClock().start();
}

QString PaneroSlider::text(int value) const
{
    const double shown = std::abs(value) / std::pow(10.0, m_decimals);
    QString number = QLocale().toString(shown, 'f', m_decimals);
    if (value < 0)
        number.prepend(minusSign);
    else if (value > 0 && m_sign)
        number.prepend(QLatin1Char('+'));
    return number + m_suffix;
}

void PaneroSlider::showValue()
{
    m_field->setText(text(m_value));
    QString widest = text(m_maximum);
    if (text(m_minimum).size() > widest.size())
        widest = text(m_minimum);
    m_field->setFixedWidth(m_field->fontMetrics().horizontalAdvance(widest + QLatin1Char('0')) + 6);
}

void PaneroSlider::applyTyped()
{
    QString typed = m_field->text().trimmed();
    typed.replace(minusSign, QLatin1Char('-'));
    if (!m_suffix.isEmpty() && typed.endsWith(m_suffix.trimmed()))
        typed.chop(m_suffix.trimmed().size());
    typed = typed.trimmed();
    bool ok = false;
    double number = QLocale().toDouble(typed, &ok);
    if (!ok)
        number = QLocale::c().toDouble(typed, &ok);
    if (ok)
        change(qRound(number * std::pow(10.0, m_decimals)), true);
    showValue();
}

QRect PaneroSlider::trackRect() const
{
    return QRect(handleRadius + 1, height() - trackHeight, width() - 2 * (handleRadius + 1), trackHeight);
}

int PaneroSlider::position(int value) const
{
    const QRect track = trackRect();
    if (m_maximum == m_minimum)
        return track.left();
    return track.left() + qRound(double(value - m_minimum) * track.width() / (m_maximum - m_minimum));
}

int PaneroSlider::valueAt(int x) const
{
    const QRect track = trackRect();
    const double fraction = qBound(0.0, double(x - track.left()) / qMax(1, track.width()), 1.0);
    const int value = m_minimum + qRound(fraction * (m_maximum - m_minimum) / m_single) * m_single;
    return qBound(m_minimum, value, m_maximum);
}

void PaneroSlider::change(int value, bool committed)
{
    value = qBound(m_minimum, value, m_maximum);
    const bool moved = value != m_value;
    m_value = value;
    if (!m_field->hasFocus())
        showValue();
    update();
    if (moved || committed)
        Q_EMIT valueChanged(m_value, committed);
}

void PaneroSlider::changeSoon(int value)
{
    change(value, false);
    m_commit.start();
}

void PaneroSlider::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRect track = trackRect();
    const QRectF groove(track.left(), track.center().y() - 2, track.width(), 4);
    const bool enabled = isEnabled();
    painter.setPen(Qt::NoPen);
    if (!m_gradient.isEmpty()) {
        QLinearGradient gradient(groove.topLeft(), groove.topRight());
        for (int i = 0; i < m_gradient.size(); ++i)
            gradient.setColorAt(m_gradient.size() == 1 ? 0 : double(i) / (m_gradient.size() - 1), m_gradient.at(i));
        painter.setOpacity(enabled ? 1 : 0.4);
        painter.setBrush(gradient);
        painter.drawRoundedRect(groove, 2, 2);
        painter.setOpacity(1);
    } else {
        QColor base = palette().color(QPalette::WindowText);
        base.setAlpha(45);
        painter.setBrush(base);
        painter.drawRoundedRect(groove, 2, 2);
        const int from = position(m_default);
        const int to = position(m_value);
        if (from != to) {
            painter.setBrush(palette().color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::Highlight));
            painter.drawRect(QRectF(qMin(from, to), groove.top(), qAbs(to - from), groove.height()));
        }
    }
    // The default value is marked above the track.
    QColor mark = palette().color(QPalette::WindowText);
    mark.setAlpha(120);
    painter.setPen(QPen(mark, 1.2));
    const double markX = position(m_default) + 0.5;
    painter.drawLine(QPointF(markX, groove.top() - 6), QPointF(markX, groove.top() - 2));
    const QPointF centre(position(m_value), groove.center().y());
    const QColor ring = hasFocus() ? palette().color(QPalette::Highlight) : palette().color(QPalette::Mid);
    painter.setPen(QPen(ring, hasFocus() ? 2 : 1));
    painter.setBrush(palette().color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::Button));
    painter.drawEllipse(centre, handleRadius, handleRadius);
}

void PaneroSlider::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    setFocus(Qt::MouseFocusReason);
    // The track and the handle start a drag; the name row only focuses.
    if (event->pos().y() < trackRect().top() - 4)
        return;
    m_commit.stop();
    m_dragging = true;
    change(valueAt(event->pos().x()), false);
}

void PaneroSlider::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging)
        change(valueAt(event->pos().x()), false);
}

void PaneroSlider::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_dragging) {
        m_dragging = false;
        change(m_value, true);
    }
}

void PaneroSlider::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    m_dragging = false;
    m_commit.stop();
    change(m_default, true);
}

void PaneroSlider::keyPressEvent(QKeyEvent *event)
{
    const int factor = event->modifiers() & Qt::ShiftModifier ? 10 : 1;
    switch (event->key()) {
    case Qt::Key_Left:
    case Qt::Key_Down:
        changeSoon(m_value - m_single * factor);
        break;
    case Qt::Key_Right:
    case Qt::Key_Up:
        changeSoon(m_value + m_single * factor);
        break;
    case Qt::Key_PageDown:
        changeSoon(m_value - m_page);
        break;
    case Qt::Key_PageUp:
        changeSoon(m_value + m_page);
        break;
    case Qt::Key_Home:
        changeSoon(m_minimum);
        break;
    case Qt::Key_End:
        changeSoon(m_maximum);
        break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    event->accept();
}

void PaneroSlider::wheelEvent(QWheelEvent *event)
{
    // The wheel scrolls the panel; it changes a slider only after the slider
    // was clicked (it has the focus), and not while the panel is scrolling
    // (owner, 0.3.0~dev.4: scrolling past a slider changed it).
    if (!hasFocus() || (scrollClock().isValid() && scrollClock().elapsed() < 400)) {
        event->ignore();
        return;
    }
    int delta = event->angleDelta().y();
    if (delta == 0)
        delta = event->angleDelta().x();
    m_wheel += delta;
    const int steps = m_wheel / 120;
    if (steps == 0) {
        event->accept();
        return;
    }
    m_wheel -= steps * 120;
    const int factor = event->modifiers() & Qt::ShiftModifier ? 10 : 1;
    changeSoon(m_value + steps * m_single * factor);
    event->accept();
}

void PaneroSlider::focusInEvent(QFocusEvent *event)
{
    QWidget::focusInEvent(event);
    update();
}

void PaneroSlider::focusOutEvent(QFocusEvent *event)
{
    QWidget::focusOutEvent(event);
    update();
}

void PaneroSlider::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::EnabledChange)
        update();
}

PaneroCropTools::PaneroCropTools(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    layout->addWidget(paneroSectionTitle(i18n("Straighten"), this));
    m_angle = new PaneroSlider(i18n("Angle"), -450, 450, this);
    m_angle->setSteps(1, 10);
    m_angle->setFormat(1, QStringLiteral("°"));
    m_angle->setToolTip(i18n("Turn the photo by up to 45° in 0.1° steps. Double-click to reset."));
    layout->addWidget(m_angle);
    connect(m_angle, &PaneroSlider::valueChanged, this, &PaneroCropTools::angleChanged);

    // Labelled buttons: the icons alone were unclear (owner, 0.3.0~dev.3).
    layout->addWidget(paneroSectionTitle(i18n("Rotate and flip"), this));
    auto *turns = new QGridLayout;
    turns->setSpacing(4);
    auto turnButton = [this](const QString &icon, const QString &text, const QString &tip) {
        auto *button = new QToolButton(this);
        button->setIcon(QIcon::fromTheme(icon));
        button->setIconSize(QSize(18, 18));
        button->setText(text);
        button->setToolTip(tip);
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setAutoRaise(true);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        return button;
    };
    auto *left = turnButton(QStringLiteral("object-rotate-left"), i18n("Rotate Left"), i18n("Turn the photo a quarter to the left (Ctrl+L)"));
    auto *right = turnButton(QStringLiteral("object-rotate-right"), i18n("Rotate Right"), i18n("Turn the photo a quarter to the right (Ctrl+R)"));
    auto *flipH = turnButton(QStringLiteral("object-flip-horizontal"), i18n("Mirror"), i18n("Flip left and right"));
    auto *flipV = turnButton(QStringLiteral("object-flip-vertical"), i18n("Upside Down"), i18n("Flip top and bottom"));
    turns->addWidget(left, 0, 0);
    turns->addWidget(right, 0, 1);
    turns->addWidget(flipH, 1, 0);
    turns->addWidget(flipV, 1, 1);
    layout->addLayout(turns);
    connect(left, &QToolButton::clicked, this, [this]() { Q_EMIT rotateRequested(-1); });
    connect(right, &QToolButton::clicked, this, [this]() { Q_EMIT rotateRequested(1); });
    connect(flipH, &QToolButton::clicked, this, [this]() { Q_EMIT flipRequested(true); });
    connect(flipV, &QToolButton::clicked, this, [this]() { Q_EMIT flipRequested(false); });

    m_grid = new QCheckBox(i18n("Rule-of-thirds grid"), this);
    m_grid->setChecked(true);
    layout->addWidget(m_grid);
    connect(m_grid, &QCheckBox::toggled, this, &PaneroCropTools::gridToggled);
}


PaneroToolTile::PaneroToolTile(const QIcon &icon, const QString &text, QWidget *parent)
    : QToolButton(parent)
{
    setIcon(icon);
    setText(text);
    setToolTip(text);
    setCheckable(true);
    setAutoRaise(true);
    setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

QSize PaneroToolTile::sizeHint() const
{
    const QFontMetrics metrics = fontMetrics();
    return QSize(qMax(56, metrics.horizontalAdvance(text()) + 10), 22 + metrics.height() + 16);
}

void PaneroToolTile::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(1, 1, -1, -1);
    QColor ink = palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);
    if (isChecked()) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(palette().color(QPalette::Highlight));
        painter.drawRoundedRect(box, 6, 6);
        ink = palette().color(QPalette::HighlightedText);
    } else {
        QColor fill = ink;
        fill.setAlpha(isDown() ? 50 : underMouse() ? 25 : 0);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(box, 6, 6);
    }
    if (hasFocus()) {
        painter.setPen(QPen(palette().color(QPalette::Highlight), 1.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(box, 6, 6);
    }
    // the line icon in the text's colour, so it reads on the accent too
    QPixmap pixmap = icon().pixmap(QSize(22, 22), isEnabled() ? QIcon::Normal : QIcon::Disabled);
    QImage tinted = pixmap.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
        QPainter tint(&tinted);
        tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tint.fillRect(tinted.rect(), ink);
    }
    const QSizeF iconSize = QSizeF(tinted.size()) / qMax(1.0, qreal(tinted.devicePixelRatio()));
    painter.drawImage(QRectF(QPointF((width() - iconSize.width()) / 2, 7), iconSize), tinted);
    painter.setPen(ink);
    const QRect label(2, 7 + 22 + 3, width() - 4, height() - 7 - 22 - 3);
    painter.drawText(label, Qt::AlignHCenter | Qt::AlignTop | Qt::TextHideMnemonic,
                     fontMetrics().elidedText(text(), Qt::ElideRight, label.width()));
}

PaneroSwatch::PaneroSwatch(const QColor &colour, const QString &name, QWidget *parent)
    : QToolButton(parent)
    , m_colour(colour)
{
    setToolTip(name);
    setAccessibleName(name);
    setCheckable(true);
    setAutoRaise(true);
}

QSize PaneroSwatch::sizeHint() const
{
    return QSize(30, 30);
}

void PaneroSwatch::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
    const QColor ink = palette().color(QPalette::WindowText);
    if (isChecked() || hasFocus()) {
        painter.setPen(QPen(palette().color(QPalette::Highlight), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(box);
    } else if (underMouse()) {
        QColor ring = ink;
        ring.setAlpha(60);
        painter.setPen(QPen(ring, 1.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(box);
    }
    // a thin edge so white and black show on any theme
    QColor edge = ink;
    edge.setAlpha(90);
    painter.setPen(QPen(edge, 1));
    painter.setBrush(m_colour);
    painter.drawEllipse(box.adjusted(4, 4, -4, -4));
}
