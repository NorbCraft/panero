/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotoolchrome.h"

#include "panerotoolicons.h"

#include <cstdio>

#include <KI18n/KLocalizedString>

#include <QAbstractScrollArea>
#include <QAbstractSpinBox>
#include <QAction>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QProxyStyle>
#include <QPushButton>
#include <QScrollBar>
#include <QIconEngine>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QShowEvent>
#include <QStyleOptionToolButton>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QStyle>
#include <QStyleOption>

namespace
{
class UniformIconEngine : public QIconEngine
{
public:
    explicit UniformIconEngine(const QIcon &icon)
        : m_icon(icon)
    {
    }
    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        m_icon.paint(painter, rect, Qt::AlignCenter, mode, state);
    }
    QSize actualSize(const QSize &size, QIcon::Mode, QIcon::State) override
    {
        return size;
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap result(size);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        m_icon.paint(&painter, QRect(QPoint(0, 0), size), Qt::AlignCenter, mode, state);
        return result;
    }
    QIconEngine *clone() const override
    {
        return new UniformIconEngine(m_icon);
    }

private:
    QIcon m_icon;
};

/// The header buttons draw their own symbol in the text colour: a pencil
/// (Edit) or a magnifier (Zoom). Theme icons differ between distributions
/// and some are coloured, which cannot take the accent's text colour.
void drawSymbol(QPainter *painter, PaneroHeaderButton::Kind kind, const QRect &box, const QColor &ink)
{
    painter->save();
    painter->translate(box.topLeft());
    painter->scale(box.width() / 24.0, box.height() / 24.0);
    painter->setPen(QPen(ink, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    QPainterPath path;
    if (kind == PaneroHeaderButton::Kind::Accent) {
        path.moveTo(15, 4.5);
        path.lineTo(19.5, 9);
        path.lineTo(8.5, 20);
        path.lineTo(3.8, 20.2);
        path.lineTo(4, 15.5);
        path.closeSubpath();
        path.moveTo(12.6, 6.9);
        path.lineTo(17.1, 11.4);
    } else {
        path.addEllipse(QPointF(10.5, 10.5), 6.2, 6.2);
        path.moveTo(15.2, 15.2);
        path.lineTo(20, 20);
    }
    painter->drawPath(path);
    painter->restore();
}
}

/// The button's own icon above or beside its label. On the accent pill it takes
/// the label's colour (Panero Line icons are one colour); a button without an
/// icon keeps the drawn symbol of its kind.
static void drawButtonIcon(QPainter *painter, const QToolButton *button, PaneroHeaderButton::Kind kind, const QRect &box, const QColor &ink)
{
    const QIcon icon = button->icon();
    if (icon.isNull()) {
        drawSymbol(painter, kind, box, ink);
        return;
    }
    const QIcon::Mode mode = button->isEnabled() ? QIcon::Normal : QIcon::Disabled;
    if (kind != PaneroHeaderButton::Kind::Accent) {
        icon.paint(painter, box, Qt::AlignCenter, mode);
        return;
    }
    const qreal ratio = button->devicePixelRatioF();
    QImage image(box.size() * ratio, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::transparent);
    QPainter tint(&image);
    icon.paint(&tint, QRect(QPoint(0, 0), box.size()), Qt::AlignCenter, mode);
    tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
    tint.fillRect(QRect(QPoint(0, 0), box.size()), ink);
    tint.end();
    painter->drawImage(box.topLeft(), image);
}

QIcon paneroUniformIcon(const QIcon &icon)
{
    return icon.isNull() ? icon : QIcon(new UniformIconEngine(icon));
}

PaneroFlatButton::PaneroFlatButton(QAction *action, QWidget *parent, int iconSize, int radius)
    : QToolButton(parent)
    , m_radius(radius)
{
    if (action)
        setDefaultAction(action);
    // Hover repaints only for auto-raise buttons.
    setAutoRaise(true);
    setIconSize(QSize(iconSize, iconSize));
    setToolButtonStyle(Qt::ToolButtonIconOnly);
    setFocusPolicy(Qt::NoFocus);
}

QSize PaneroFlatButton::sizeHint() const
{
    const int side = iconSize().width() + 12;
    return QSize(side, side);
}

void PaneroFlatButton::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor ink = palette().color(QPalette::WindowText);
    QColor fill = Qt::transparent;
    if (isEnabled() && isDown()) {
        fill = ink;
        fill.setAlpha(70);
    } else if (isEnabled() && underMouse()) {
        fill = ink;
        fill.setAlpha(35);
    } else if (isChecked()) {
        fill = palette().color(QPalette::Highlight);
        fill.setAlpha(90);
    }
    if (fill.alpha() > 0) {
        const QRectF box = QRectF(rect()).adjusted(1, 1, -1, -1);
        const qreal radius = qMin<qreal>(m_radius, box.height() / 2);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(box, radius, radius);
    }
    const QRect target = QStyle::alignedRect(layoutDirection(), Qt::AlignCenter, iconSize(), rect());
    icon().paint(&painter, target, Qt::AlignCenter, isEnabled() ? QIcon::Normal : QIcon::Disabled, isChecked() ? QIcon::On : QIcon::Off);
}

/// The small chevron of a menu.
static void drawChevron(QPainter *painter, const QPointF &centre, const QColor &ink)
{
    QPainterPath chevron;
    chevron.moveTo(centre + QPointF(-3.5, -2));
    chevron.lineTo(centre + QPointF(0, 1.5));
    chevron.lineTo(centre + QPointF(3.5, -2));
    painter->setPen(QPen(ink, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(chevron);
}

/// The width of @p button when it shows itself in @p style, as QToolButton::sizeHint() has it.
static int widthInStyle(const QToolButton *button, QStyleOptionToolButton option, Qt::ToolButtonStyle style)
{
    option.toolButtonStyle = style;
    QSize size = style == Qt::ToolButtonTextOnly ? QSize(0, 0) : option.iconSize;
    if (style != Qt::ToolButtonIconOnly) {
        QSize text = button->fontMetrics().size(Qt::TextShowMnemonic, button->text());
        text.rwidth() += button->fontMetrics().horizontalAdvance(QLatin1Char(' ')) * 2;
        if (style == Qt::ToolButtonTextUnderIcon)
            size = QSize(qMax(size.width(), text.width()), size.height() + 4 + text.height());
        else if (style == Qt::ToolButtonTextBesideIcon)
            size = QSize(size.width() + 4 + text.width(), qMax(size.height(), text.height()));
        else
            size = text;
    }
    option.rect.setSize(size); // the menu part's width depends on the height
    if (button->popupMode() == QToolButton::MenuButtonPopup)
        size.rwidth() += button->style()->pixelMetric(QStyle::PM_MenuButtonIndicator, &option, button);
    return button->style()->sizeFromContents(QStyle::CT_ToolButton, &option, size, button).width();
}

PaneroBarButton::PaneroBarButton(QWidget *parent)
    : QToolButton(parent)
{
    setAutoRaise(true);
    setIconSize(QSize(20, 20));
    setToolButtonStyle(Qt::ToolButtonIconOnly);
}

void PaneroBarButton::follow(QToolBar *bar)
{
    setIconSize(bar->iconSize());
    applyStyle(bar->toolButtonStyle());
    connect(bar, &QToolBar::iconSizeChanged, this, &QToolButton::setIconSize);
    connect(bar, &QToolBar::toolButtonStyleChanged, this, &PaneroBarButton::applyStyle);
}

Qt::ToolButtonStyle PaneroBarButton::shownStyle(bool narrow) const
{
    return narrow && m_style == Qt::ToolButtonTextBesideIcon && !icon().isNull() ? Qt::ToolButtonIconOnly : m_style;
}

void PaneroBarButton::applyStyle(Qt::ToolButtonStyle style)
{
    m_style = style == Qt::ToolButtonFollowStyle ? Qt::ToolButtonIconOnly : style;
    setToolButtonStyle(shownStyle(m_narrow));
}

bool PaneroBarButton::setNarrow(bool narrow)
{
    if (narrow == m_narrow)
        return false;
    m_narrow = narrow;
    const bool changes = shownStyle(narrow) != toolButtonStyle();
    setToolButtonStyle(shownStyle(narrow));
    return changes;
}

int PaneroBarButton::widthWhen(bool narrow) const
{
    ensurePolished();
    QStyleOptionToolButton option;
    initStyleOption(&option);
    return qBound(minimumWidth(), widthInStyle(this, option, shownStyle(narrow)), maximumWidth());
}

QSize PaneroBarButton::sizeHint() const
{
    return QSize(widthWhen(m_narrow), QToolButton::sizeHint().height());
}

void PaneroBarButton::paintEvent(QPaintEvent *event)
{
    if (popupMode() == QToolButton::MenuButtonPopup) {
        // the button, and beside it the menu's chevron as the header's buttons have it (a
        // style's own arrow lay over half of the icon)
        QStyleOptionToolButton option;
        initStyleOption(&option);
        const int arrow = style()->pixelMetric(QStyle::PM_MenuButtonIndicator, &option, this);
        const QRect whole = option.rect;
        option.features &= ~(QStyleOptionToolButton::HasMenu | QStyleOptionToolButton::MenuButtonPopup);
        option.subControls = QStyle::SC_ToolButton;
        option.rect = whole.adjusted(0, 0, -arrow, 0);
        QPainter painter(this);
        style()->drawComplexControl(QStyle::CC_ToolButton, &option, &painter, this);
        painter.setRenderHint(QPainter::Antialiasing);
        // (the menu works while the button is off: its chevron is not dimmed)
        drawChevron(&painter, QPointF(whole.right() - arrow / 2.0, whole.center().y() + 1), palette().color(QPalette::Active, QPalette::WindowText));
        return;
    }
    if (!property("paneroNoArrow").toBool()) {
        QToolButton::paintEvent(event);
        return;
    }
    // "…": a menu without the small arrow, which the dots already say
    QStyleOptionToolButton option;
    initStyleOption(&option);
    option.features &= ~(QStyleOptionToolButton::HasMenu | QStyleOptionToolButton::MenuButtonPopup);
    QPainter painter(this);
    style()->drawComplexControl(QStyle::CC_ToolButton, &option, &painter, this);
}

PaneroHeaderButton::PaneroHeaderButton(Kind kind, QWidget *parent)
    : QToolButton(parent)
    , m_kind(kind)
{
    setAutoRaise(true);
    if (kind == Kind::Menu)
        setPopupMode(QToolButton::MenuButtonPopup);
    applyStyle(Qt::ToolButtonIconOnly);
}

void PaneroHeaderButton::follow(QToolBar *bar)
{
    setIconSize(bar->iconSize());
    applyStyle(bar->toolButtonStyle());
    connect(bar, &QToolBar::iconSizeChanged, this, [this](const QSize &size) {
        setIconSize(size);
        updateGeometry();
    });
    connect(bar, &QToolBar::toolButtonStyleChanged, this, &PaneroHeaderButton::applyStyle);
}

Qt::ToolButtonStyle PaneroHeaderButton::shownStyle(bool narrow) const
{
    // a bar that shows its texts keeps them
    const bool droppable = m_kind == Kind::Accent && m_style != Qt::ToolButtonTextOnly && m_style != Qt::ToolButtonTextUnderIcon;
    if (narrow && droppable && !icon().isNull())
        return Qt::ToolButtonIconOnly;
    return m_style == Qt::ToolButtonIconOnly || m_style == Qt::ToolButtonFollowStyle ? Qt::ToolButtonTextOnly : m_style;
}

void PaneroHeaderButton::applyStyle(Qt::ToolButtonStyle style)
{
    m_style = style;
    setToolButtonStyle(shownStyle(m_narrow));
    updateGeometry();
}

bool PaneroHeaderButton::setNarrow(bool narrow)
{
    if (narrow == m_narrow)
        return false;
    m_narrow = narrow;
    const bool changes = shownStyle(narrow) != toolButtonStyle();
    setToolButtonStyle(shownStyle(narrow));
    return changes;
}

int PaneroHeaderButton::widthWhen(bool narrow) const
{
    if (m_kind != Kind::Accent)
        return sizeHint().width();
    ensurePolished();
    QStyleOptionToolButton option;
    initStyleOption(&option);
    const Qt::ToolButtonStyle style = shownStyle(narrow);
    // The accent pill needs room around its text.
    return qMax(minimumWidth(), widthInStyle(this, option, style) + (style == Qt::ToolButtonIconOnly ? 8 : 20));
}

QSize PaneroHeaderButton::sizeHint() const
{
    QSize size = QToolButton::sizeHint();
    // QToolButton leaves room for the chevron only with MenuButtonPopup.
    if (m_kind == Kind::Menu && popupMode() == QToolButton::InstantPopup) {
        QStyleOptionToolButton split;
        initStyleOption(&split);
        split.features |= QStyleOptionToolButton::MenuButtonPopup;
        size.rwidth() += style()->pixelMetric(QStyle::PM_MenuButtonIndicator, &split, this);
    }
    if (m_kind == Kind::Menu)
        size.rwidth() += 5;
    // As tall as the bar's icon buttons, also when only text is shown.
    QStyleOptionToolButton option;
    initStyleOption(&option);
    option.toolButtonStyle = Qt::ToolButtonIconOnly;
    const QSize iconButton = style()->sizeFromContents(QStyle::CT_ToolButton, &option, iconSize(), this);
    size.setHeight(qMax(size.height(), iconButton.height()));
    if (m_kind == Kind::Accent)
        size.setWidth(widthWhen(m_narrow));
    return size.expandedTo(minimumSize());
}

void PaneroHeaderButton::paintEvent(QPaintEvent *)
{
    QStyleOptionToolButton option;
    initStyleOption(&option);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const bool down = option.state & QStyle::State_Sunken;
    const bool hover = isEnabled() && (option.state & QStyle::State_MouseOver);
    QColor ink = palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);
    QColor fill = Qt::transparent;
    if (m_kind == Kind::Accent) {
        fill = palette().color(isEnabled() ? QPalette::Highlight : QPalette::Midlight);
        if (down)
            fill = fill.darker(115);
        else if (hover)
            fill = fill.lighter(112);
        if (isEnabled())
            ink = palette().color(QPalette::HighlightedText);
    } else if (down || hover) {
        fill = ink;
        fill.setAlpha(down ? 60 : 28);
    }
    // One shape for the whole button, menu part included (owner, V3.1 test).
    const QRectF box = QRectF(rect()).adjusted(2, 2, -2, -2);
    if (fill.alpha() > 0) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(box, 6, 6);
    }
    if ((option.state & QStyle::State_HasFocus) && (option.state & QStyle::State_KeyboardFocusChange)) {
        painter.setPen(QPen(palette().color(QPalette::Highlight), 1.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(box.adjusted(0.75, 0.75, -0.75, -0.75), 6, 6);
    }

    QRect content = rect().adjusted(4, 2, -4, -2);
    QRect menuArea;
    if (m_kind == Kind::Menu) {
        // The chevron's room at the right, measured as for a split button
        // also when a click anywhere opens the menu (Print, D-054): the
        // style gives InstantPopup no menu part of its own.
        QStyleOptionToolButton split = option;
        split.features |= QStyleOptionToolButton::MenuButtonPopup;
        menuArea = style()->subControlRect(QStyle::CC_ToolButton, &split, QStyle::SC_ToolButtonMenu, this);
        // K-7: the label keeps a gap before the chevron, as in the file manager's menus.
        content.setRight(qMin(content.right(), menuArea.left() - 3));
    }
    const Qt::ToolButtonStyle buttonStyle = toolButtonStyle();
    const bool withIcon = buttonStyle == Qt::ToolButtonTextUnderIcon || buttonStyle == Qt::ToolButtonTextBesideIcon;
    const QFontMetrics metrics = fontMetrics();
    const QString label = text();
    const int textWidth = metrics.horizontalAdvance(label);
    const QSize iconBox = iconSize();
    int lineCentre = content.center().y();
    painter.setPen(ink);
    if (withIcon && buttonStyle == Qt::ToolButtonTextUnderIcon) {
        const int total = iconBox.height() + 4 + metrics.height();
        const int top = content.top() + (content.height() - total) / 2;
        drawButtonIcon(&painter, this, m_kind, QRect(QPoint(content.left() + (content.width() - iconBox.width()) / 2, top), iconBox), ink);
        painter.setPen(ink);
        const QRect line(content.left(), top + iconBox.height() + 4, content.width(), metrics.height());
        painter.drawText(line, Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextHideMnemonic, label);
        lineCentre = line.center().y();
    } else if (withIcon) {
        const int total = iconBox.width() + 6 + textWidth;
        const int left = content.left() + (content.width() - total) / 2;
        drawButtonIcon(&painter, this, m_kind, QRect(QPoint(left, content.top() + (content.height() - iconBox.height()) / 2), iconBox), ink);
        painter.setPen(ink);
        painter.drawText(QRect(left + iconBox.width() + 6, content.top(), textWidth + 2, content.height()),
                         Qt::AlignLeft | Qt::AlignVCenter | Qt::TextHideMnemonic, label);
    } else if (buttonStyle == Qt::ToolButtonIconOnly) {
        drawButtonIcon(&painter, this, m_kind, QStyle::alignedRect(layoutDirection(), Qt::AlignCenter, iconBox, content), ink);
    } else {
        painter.drawText(content, Qt::AlignCenter | Qt::TextHideMnemonic, label);
    }
    if (menuArea.isValid()) {
        // A small chevron inside the button instead of a separate arrow box.
        drawChevron(&painter, QPointF(menuArea.center().x() - 1, lineCentre + 1), ink);
    }
}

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

PaneroNotice::PaneroNotice(QWidget *area, QWidget *parent)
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
    // for who does not want to wait until it goes (owner, 0.12.0~dev.3)
    m_close = new QToolButton(this);
    m_close->setObjectName(QStringLiteral("paneroNoticeClose"));
    m_close->setAutoRaise(true);
    m_close->setIcon(PaneroToolIcons::icon(QStringLiteral("window-close")));
    m_close->setIconSize(QSize(14, 14));
    m_close->setToolTip(i18n("Close"));
    m_close->setAccessibleName(i18n("Close"));
    m_close->setFocusPolicy(Qt::NoFocus);
    connect(m_close, &QToolButton::clicked, this, &PaneroNotice::dismiss);
    layout->addWidget(m_text);
    layout->addWidget(m_action);
    layout->addWidget(m_close);
    m_hide.setSingleShot(true);
    m_delay.setSingleShot(true);
    m_delay.setInterval(300);
    connect(&m_hide, &QTimer::timeout, this, &PaneroNotice::dismiss);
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

void PaneroNotice::showMessage(const QString &text, const QString &actionText, const std::function<void()> &action)
{
    m_delay.stop();
    m_callback = action;
    present(text, actionText, actionText.isEmpty() ? 3000 : 6000);
}

void PaneroNotice::showBusy(const QString &text)
{
    m_busyText = text;
    m_callback = {};
    if (isVisible())
        present(text, QString(), 0);
    else
        m_delay.start();
}

void PaneroNotice::dismiss()
{
    m_delay.stop();
    m_hide.stop();
    m_callback = {};
    if (!isHidden() && qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: notice gone\n");
    hide();
}

QString PaneroNotice::text() const
{
    return isHidden() ? QString() : m_text->text();
}

void PaneroNotice::setBottomMargin(int margin)
{
    m_bottomMargin = margin;
    if (isVisible())
        place();
}

void PaneroNotice::present(const QString &text, const QString &actionText, int timeout)
{
    m_text->setText(text);
    m_action->setText(actionText);
    m_action->setVisible(!actionText.isEmpty());
    m_close->setVisible(timeout > 0); // (work in progress stays until it is done)
    if (timeout > 0)
        m_hide.start(timeout);
    else
        m_hide.stop();
    adjustSize();
    place();
    show();
    raise();
    traceButton();
}

void PaneroNotice::traceButton() const
{
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        return;
    if (!m_close->isHidden()) {
        const QPoint x = m_close->mapToGlobal(m_close->rect().center());
        fprintf(stderr, "ui: notice close at %d,%d\n", x.x(), x.y());
    }
    if (m_action->isHidden())
        return;
    const QPoint at = m_action->mapToGlobal(m_action->rect().center());
    fprintf(stderr, "ui: notice button \"%s\" at %d,%d\n", qPrintable(m_action->text()), at.x(), at.y());
}

void PaneroNotice::place()
{
    const QRect area = m_area->geometry();
    adjustSize();
    move(area.center().x() - width() / 2, area.bottom() - height() - 16 - m_bottomMargin);
}

bool PaneroNotice::eventFilter(QObject *watched, QEvent *event)
{
    // (also before the window is shown for the first time, when it gets its size)
    if (watched == m_area && !isHidden() && (event->type() == QEvent::Resize || event->type() == QEvent::Move))
        place();
    return PaneroFloatingPanel::eventFilter(watched, event);
}

void PaneroNotice::showEvent(QShowEvent *event)
{
    PaneroFloatingPanel::showEvent(event);
    place();
    if (m_hide.isActive())
        m_hide.start(); // the time to read it begins when it can be read
    if (!event->spontaneous())
        QTimer::singleShot(100, this, &PaneroNotice::traceButton); // (the window has its size now)
}

PaneroStatusLine::PaneroStatusLine(QWidget *parent)
    : QStatusBar(parent)
    , m_name(new QLabel(this))
    , m_facts(new QLabel(this))
{
    setSizeGripEnabled(false);
    m_name->setTextFormat(Qt::PlainText);
    m_facts->setTextFormat(Qt::PlainText);
    addWidget(m_name);
    addWidget(m_facts, 1);
    recolour();
}

QToolButton *PaneroStatusLine::addToggle(const QIcon &icon)
{
    auto *button = new PaneroFlatButton(nullptr, this, 16, 5);
    button->setIcon(icon);
    button->setCheckable(true);
    button->setFixedSize(30, 22);
    addPermanentWidget(button);
    return button;
}

void PaneroStatusLine::changeEvent(QEvent *event)
{
    QStatusBar::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)
        recolour();
}

void PaneroStatusLine::recolour()
{
    // Some styles draw status bar text dimmed; the name stays plain text and
    // the facts are quieter, in light and dark themes.
    QPalette plain = palette();
    plain.setColor(QPalette::WindowText, palette().color(QPalette::WindowText));
    m_name->setPalette(plain);
    QPalette quiet = palette();
    quiet.setColor(QPalette::WindowText, palette().color(QPalette::PlaceholderText));
    m_facts->setPalette(quiet);
}

PaneroZoomGroup::PaneroZoomGroup(QAction *zoomOut, QToolButton *level, QAction *zoomIn, QWidget *parent)
    : QWidget(parent)
    , m_out(zoomOut)
    , m_in(zoomIn)
    , m_level(level)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->setSpacing(0);
    // − and + take the whole height of the level button, also when the header
    // shows the text under the icons (the owner's note on K-4, 0.6.0~dev.4)
    auto *out = new PaneroFlatButton(zoomOut, this, 16, 5);
    auto *in = new PaneroFlatButton(zoomIn, this, 16, 5);
    for (PaneroFlatButton *button : {out, in})
        button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    layout->addWidget(out);
    level->setParent(this);
    layout->addWidget(level);
    layout->addWidget(in);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void PaneroZoomGroup::fill(QMenu *menu) const
{
    menu->addActions({m_in, m_out});
    if (!m_level->menu())
        return;
    menu->addSeparator();
    for (QAction *action : m_level->menu()->actions()) {
        if (action != m_in && action != m_out)
            menu->addAction(action);
    }
}

void PaneroZoomGroup::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    QColor border = palette().color(QPalette::WindowText);
    border.setAlpha(45);
    painter.setPen(QPen(border, 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(rect()).adjusted(1.5, 3.5, -1.5, -3.5), 7, 7);
}

void paneroThinScrollBars(QAbstractScrollArea *area)
{
    const QString thin = QStringLiteral(
        "QScrollBar:vertical { background: transparent; width: 8px; margin: 2px 1px 2px 1px; }"
        " QScrollBar:horizontal { background: transparent; height: 8px; margin: 1px 2px 1px 2px; }"
        " QScrollBar::handle { background: rgba(128, 128, 128, 110); border-radius: 3px; }"
        " QScrollBar::handle:vertical { min-height: 32px; } QScrollBar::handle:horizontal { min-width: 32px; }"
        " QScrollBar::handle:hover, QScrollBar::handle:pressed { background: rgba(128, 128, 128, 180); }"
        " QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; background: none; }"
        " QScrollBar::add-page, QScrollBar::sub-page { background: none; }");
    area->verticalScrollBar()->setStyleSheet(thin);
    area->horizontalScrollBar()->setStyleSheet(thin);
}

void paneroPaintSortArrow(QPainter *painter, const QStyleOption *option)
{
    // QHeaderView passes SortDown for ascending order and each style draws that its own
    // way (Fusion and Breeze: v, Windows: ^).
    const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option);
    if (!header || header->sortIndicator == QStyleOptionHeader::None)
        return;
    const bool ascending = header->sortIndicator == QStyleOptionHeader::SortDown;
    const QRectF r = QRectF(option->rect).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal w = qMin<qreal>(qMin(r.width(), r.height() * 1.6), 10.0);
    const qreal h = w / 2.0;
    const QPointF c = r.center();
    QPolygonF chevron;
    if (ascending)
        chevron << QPointF(c.x() - w / 2, c.y() + h / 2) << QPointF(c.x(), c.y() - h / 2) << QPointF(c.x() + w / 2, c.y() + h / 2);
    else
        chevron << QPointF(c.x() - w / 2, c.y() - h / 2) << QPointF(c.x(), c.y() + h / 2) << QPointF(c.x() + w / 2, c.y() - h / 2);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(option->palette.color(QPalette::ButtonText), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    painter->drawPolyline(chevron);
    painter->restore();
}

namespace
{
class SortArrowStyle : public QProxyStyle
{
public:
    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override
    {
        if (element == QStyle::PE_IndicatorHeaderArrow)
            paneroPaintSortArrow(painter, option);
        else
            QProxyStyle::drawPrimitive(element, option, painter, widget);
    }
};
}

void paneroSortArrows(QHeaderView *header)
{
    auto *style = new SortArrowStyle;
    style->setParent(header);
    header->setStyle(style);
}

void paneroFlatTextButton(QPushButton *button)
{
    button->setFlat(true);
    button->setCursor(Qt::PointingHandCursor);
    button->setStyleSheet(QStringLiteral("QPushButton { color: palette(link); border: none; padding: 4px 8px; background: transparent; }"
                                         " QPushButton:hover { background: rgba(128, 128, 128, 40); border-radius: 6px; }"
                                         " QPushButton:pressed { background: rgba(128, 128, 128, 70); border-radius: 6px; }"
                                         " QPushButton:disabled { color: #838383; }"));
}

QLabel *paneroSectionTitle(const QString &text, QWidget *parent)
{
    auto *title = new QLabel(text, parent);
    QFont font = title->font();
    font.setBold(true);
    font.setCapitalization(QFont::AllUppercase);
    font.setLetterSpacing(QFont::PercentageSpacing, 108);
    font.setPointSizeF(font.pointSizeF() * 0.85);
    title->setFont(font);
    QPalette quiet = title->palette();
    quiet.setColor(QPalette::WindowText, title->palette().color(QPalette::PlaceholderText));
    title->setPalette(quiet);
    title->setContentsMargins(0, 10, 0, 2);
    return title;
}

QWidget *paneroStepper(QAbstractSpinBox *field, QWidget *parent)
{
    auto *box = new QWidget(parent);
    auto *row = new QHBoxLayout(box);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(4);
    paneroStyleField(field);
    field->setAlignment(Qt::AlignCenter);
    field->setKeyboardTracking(false);
    field->setParent(box);
    auto button = [box](const QString &text, const QString &name) {
        auto *b = new QToolButton(box);
        b->setText(text);
        b->setAccessibleName(name);
        b->setAutoRaise(true);
        b->setAutoRepeat(true);
        b->setFixedSize(28, 28);
        return b;
    };
    auto *less = button(QStringLiteral("−"), i18n("Less"));
    auto *more = button(QStringLiteral("+"), i18n("More"));
    QObject::connect(less, &QToolButton::clicked, field, &QAbstractSpinBox::stepDown);
    QObject::connect(more, &QToolButton::clicked, field, &QAbstractSpinBox::stepUp);
    row->addWidget(less);
    row->addWidget(field, 1);
    row->addWidget(more);
    return box;
}

void paneroStyleField(QAbstractSpinBox *field)
{
    // Panero's value fields: no arrows, a rounded field, the accent when
    // typing; the arrow keys still step (owner, 0.3.0~dev.4).
    field->setButtonSymbols(QAbstractSpinBox::NoButtons);
    field->setFocusPolicy(Qt::StrongFocus);
    field->setStyleSheet(QStringLiteral("QAbstractSpinBox { border: 1px solid palette(mid); border-radius: 6px; padding: 4px 8px;"
                                        " background: palette(base); min-height: 18px; }"
                                        " QAbstractSpinBox:hover { border-color: palette(dark); }"
                                        " QAbstractSpinBox:focus { border: 2px solid palette(highlight); padding: 3px 7px; }"));
}

PaneroPanelNotice::PaneroPanelNotice(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("paneroPanelNotice"));
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(10, 8, 10, 8);
    auto *row = new QHBoxLayout;
    m_icon = new QLabel(this);
    m_icon->setAlignment(Qt::AlignTop);
    m_text = new QLabel(this);
    m_text->setWordWrap(true);
    m_text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    row->addWidget(m_icon);
    row->addWidget(m_text, 1);
    column->addLayout(row);
    m_buttons = new QHBoxLayout;
    m_buttons->addStretch();
    column->addLayout(m_buttons);
    setType(Information);
    hide();
}

void PaneroPanelNotice::setType(Type type)
{
    m_type = type;
    static const char *icons[] = {"dialog-information", "dialog-positive", "dialog-warning", "dialog-error"};
    // The window's palette: this widget's own follows its style sheet,
    // so the previous tint would mix into the next.
    const QPalette base = parentWidget() ? parentWidget()->palette() : QPalette();
    const QColor colours[] = {base.color(QPalette::Highlight), QColor(39, 174, 96), QColor(246, 116, 0), QColor(218, 68, 83)};
    const QColor edge = colours[type];
    const QColor window = base.color(QPalette::Window);
    const auto mix = [&](double amount) {
        return QColor::fromRgbF(window.redF() * (1 - amount) + edge.redF() * amount, window.greenF() * (1 - amount) + edge.greenF() * amount,
                                window.blueF() * (1 - amount) + edge.blueF() * amount);
    };
    setStyleSheet(QStringLiteral("#paneroPanelNotice { background: %1; border: 1px solid %2; border-radius: 8px; }").arg(mix(0.15).name(), mix(0.6).name()));
    const int size = style()->pixelMetric(QStyle::PM_SmallIconSize);
    m_icon->setPixmap(QIcon::fromTheme(QString::fromLatin1(icons[type])).pixmap(size, size));
}

void PaneroPanelNotice::setText(const QString &text)
{
    m_text->setText(text);
}

QString PaneroPanelNotice::text() const
{
    return m_text->text();
}

void PaneroPanelNotice::clearActions()
{
    // Later: a button's own click may have led here.
    while (m_buttons->count() > 1) {
        QLayoutItem *item = m_buttons->takeAt(1);
        if (QWidget *button = item->widget()) {
            button->hide();
            button->deleteLater();
        }
        delete item;
    }
}

QPushButton *PaneroPanelNotice::addButton(const QString &text, const std::function<void()> &action)
{
    auto *button = new QPushButton(text, this);
    connect(button, &QPushButton::clicked, this, action);
    m_buttons->addWidget(button);
    return button;
}
