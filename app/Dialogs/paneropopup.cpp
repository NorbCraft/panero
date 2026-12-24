/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropopup.h"
#include "../ToolKit/panerocolours.h"
#include "panerofit.h"

#include <QApplication>
#include <QCheckBox>
#include <QEvent>
#include <QEventLoop>
#include <QHBoxLayout>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMimeDatabase>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QTextDocumentFragment>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

#include <KI18n/KLocalizedString>

#include <cstdio>

namespace
{
/// the pop-ups waiting for an answer, newest last: a pop-up asked while another one
/// waits belongs to it (its input is not blocked, it stays above)
QList<PaneroPopup *> s_running;

/// The window the pop-up belongs to: a pop-up that waits, else a modal dialog that is
/// open (Qt would block input to anything not on top of it), else @p parent's window.
QWidget *ownerFor(QWidget *parent)
{
    if (!s_running.isEmpty())
        return s_running.last();
    if (QWidget *modal = QApplication::activeModalWidget())
        return modal;
    return parent ? parent->window() : nullptr;
}

constexpr int VisibleRows = 5; // the item list scrolls beyond this

QString iconFor(const QString &name, bool folder)
{
    if (folder)
        return QStringLiteral("folder");
    // by the name only: nothing is read for the question
    static QMimeDatabase db;
    const QMimeType type = db.mimeTypeForFile(name, QMimeDatabase::MatchExtension);
    return QIcon::hasThemeIcon(type.iconName()) ? type.iconName() : type.genericIconName();
}

QString toneIcon(PaneroPopup::Tone tone)
{
    switch (tone) {
    case PaneroPopup::Information:
        return QStringLiteral("dialog-information");
    case PaneroPopup::Question:
        return QStringLiteral("dialog-question");
    case PaneroPopup::Warning:
        return QStringLiteral("dialog-warning");
    case PaneroPopup::Danger:
        return QStringLiteral("edit-delete");
    case PaneroPopup::Error:
        return QStringLiteral("dialog-error");
    }
    return QString();
}

const char *toneName(PaneroPopup::Tone tone)
{
    static const char *names[] = {"information", "question", "warning", "danger", "error"};
    return names[tone];
}
} // namespace

namespace
{
std::function<QColor()> s_accent;
bool isDark()
{
    return QApplication::palette().color(QPalette::Window).lightness() < 128;
}
QIcon themeIcon(const QString &name)
{
    return QIcon::fromTheme(name);
}

/// @p icon for the button filled with the accent colour, beside its white text
QIcon whiteIcon(const QIcon &icon)
{
    QIcon white;
    for (const int size : {16, 22, 32})
        white.addPixmap(PaneroColours::inked(icon.pixmap(size, size), Qt::white));
    return white;
}
} // namespace

void PaneroPopup::setAccentProvider(const std::function<QColor()> &accent)
{
    s_accent = accent;
}

QColor PaneroPopup::toneColor(Tone tone)
{
    switch (tone) {
    case Warning:
        return QColor(0xc2, 0x7c, 0x0e);
    case Danger:
    case Error:
        return QColor(0xc4, 0x2b, 0x1c);
    default:
        return s_accent ? s_accent() : QApplication::palette().color(QPalette::Highlight);
    }
}

QPixmap PaneroPopup::badge(const QIcon &icon, const QColor &tint, qreal dpr, int size)
{
    QPixmap pixmap(QSize(size, size) * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    QColor disc = tint;
    disc.setAlphaF(0.16);
    p.setPen(Qt::NoPen);
    p.setBrush(disc);
    p.drawEllipse(QRectF(0, 0, size, size));
    const int side = size * 26 / 48;
    icon.paint(&p, QRect((size - side) / 2, (size - side) / 2, side, side));
    return pixmap;
}

PaneroPopup::PaneroPopup(QWidget *parent, Tone tone, const QString &heading, const QString &text, Qt::TextFormat format)
    : QDialog(ownerFor(parent), Qt::Dialog)
    , m_tone(tone)
{
    setObjectName(QStringLiteral("paneroPopup"));
    // the heading names the window for screen readers (the window has no title bar)
    const QString plainHeading = format == Qt::PlainText ? heading : QTextDocumentFragment::fromHtml(heading).toPlainText();
    setWindowTitle(plainHeading.isEmpty() ? QStringLiteral("Panero") : plainHeading);

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(22, 20, 22, 16);
    m_layout->setSpacing(14);

    // ---- icon, heading, text
    auto *head = new QHBoxLayout;
    head->setSpacing(16);
    m_badge = new QLabel(this);
    m_badge->setFixedSize(48, 48);
    setBadgeIcon(themeIcon(toneIcon(tone)));
    head->addWidget(m_badge, 0, Qt::AlignTop);
    m_texts = new QVBoxLayout;
    m_texts->setSpacing(4);
    if (!heading.isEmpty()) {
        m_heading = new QLabel(this);
        m_heading->setTextFormat(format);
        m_heading->setText(heading);
        m_heading->setObjectName(QStringLiteral("paneroPopupHeading"));
        QFont font = m_heading->font();
        font.setBold(true);
        font.setPointSizeF(font.pointSizeF() * 1.2);
        m_heading->setFont(font);
        m_heading->setWordWrap(true);
        m_heading->setTextInteractionFlags(Qt::TextSelectableByMouse);
        m_heading->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        m_texts->addWidget(m_heading);
    }
    if (!text.isEmpty()) {
        m_text = new QLabel(this);
        m_text->setTextFormat(format);
        m_text->setText(text);
        m_text->setObjectName(QStringLiteral("paneroPopupText"));
        m_text->setWordWrap(true);
        m_text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        m_text->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        if (tone == Danger) {
            QPalette p = m_text->palette();
            p.setColor(QPalette::WindowText, isDark() ? QColor(0xff, 0x8a, 0x7a) : toneColor(Danger));
            m_text->setPalette(p);
        }
        m_texts->addWidget(m_text);
    }
    head->addLayout(m_texts, 1);
    m_layout->addLayout(head);

    m_buttonRow = new QHBoxLayout;
    m_buttonRow->setSpacing(8);
    m_buttonRow->addStretch(1);
    m_layout->addLayout(m_buttonRow);

    setMinimumWidth(420);
    setMaximumWidth(qMax(600, fontMetrics().height() * 36)); // (a large font needs the room)
}

void PaneroPopup::setBadgeIcon(const QIcon &icon)
{
    QIcon symbol = icon;
    if (m_tone == Warning || m_tone == Danger || m_tone == Error) { // (a line icon says it in the tone's colour)
        const QColor ink = PaneroColours::readable(toneColor(m_tone), palette().color(QPalette::Window), PaneroColours::Visible);
        symbol = QIcon(PaneroColours::inked(icon.pixmap(QSize(26, 26)), ink));
    }
    m_badge->setPixmap(badge(symbol, toneColor(m_tone), devicePixelRatioF()));
}

void PaneroPopup::setLinksOpen(bool open)
{
    for (QLabel *label : {m_heading, m_text}) {
        if (!label)
            continue;
        label->setOpenExternalLinks(open);
        label->setTextInteractionFlags(open ? Qt::TextBrowserInteraction : Qt::TextSelectableByMouse);
    }
}

void PaneroPopup::setItems(const QStringList &items, const QSet<QString> &folders)
{
    QList<QIcon> icons;
    for (const QString &name : items)
        icons << QIcon::fromTheme(iconFor(name, folders.contains(name)));
    addList(items, icons);
}

void PaneroPopup::setFacts(const QStringList &lines)
{
    addList(lines, {});
}

void PaneroPopup::addList(const QStringList &items, const QList<QIcon> &icons)
{
    if (items.isEmpty())
        return;
    auto *list = new QListWidget(this);
    list->setObjectName(QStringLiteral("paneroPopupList"));
    list->setFocusPolicy(Qt::NoFocus);
    list->setSelectionMode(QAbstractItemView::NoSelection);
    list->setIconSize(QSize(16, 16));
    list->setUniformItemSizes(true);
    for (int i = 0; i < items.size(); ++i)
        list->addItem(new QListWidgetItem(icons.value(i), items.at(i)));
    const int count = int(items.size());
    const int row = qMax(list->sizeHintForRow(0), list->fontMetrics().height() + 6) + 2;
    list->setFixedHeight(qMin(count, VisibleRows) * row + 14);
    list->setVerticalScrollBarPolicy(count > VisibleRows ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setTextElideMode(Qt::ElideMiddle);
    list->setStyleSheet(QStringLiteral("QListWidget#paneroPopupList { border: 1px solid palette(midlight); border-radius: 8px;"
                                       " background: palette(base); padding: 5px 4px; }"
                                       "QListWidget#paneroPopupList::item { padding: 1px 4px; border: none; }"));
    m_layout->insertWidget(m_layout->count() - 1, list);
}

void PaneroPopup::setDetails(const QString &details)
{
    if (details.isEmpty())
        return;
    auto *box = new QPlainTextEdit(this);
    box->setObjectName(QStringLiteral("paneroPopupDetails"));
    box->setReadOnly(true);
    box->setPlainText(details);
    box->setFixedHeight(120);
    box->setStyleSheet(QStringLiteral("QPlainTextEdit#paneroPopupDetails { border: 1px solid palette(midlight); border-radius: 8px;"
                                      " background: palette(base); }"));
    box->hide();
    m_details = box;
    m_layout->insertWidget(m_layout->count() - 1, box);
    auto *toggle = new QPushButton(i18n("Details"), this);
    toggle->setObjectName(QStringLiteral("paneroPopupDetailsButton"));
    toggle->setCheckable(true);
    toggle->setFlat(true);
    toggle->setIcon(themeIcon(QStringLiteral("pan-down-symbolic")));
    m_buttonRow->insertWidget(0, toggle);
    connect(toggle, &QPushButton::toggled, this, [this, toggle](bool on) {
        toggle->setIcon(themeIcon(on ? QStringLiteral("pan-up-symbolic") : QStringLiteral("pan-down-symbolic")));
        m_details->setVisible(on);
        if (m_running)
            fitSize();
    });
}

QCheckBox *PaneroPopup::addCheckBox(const QString &text)
{
    auto *box = new QCheckBox(text, this);
    box->setObjectName(QStringLiteral("paneroPopupCheck"));
    m_buttonRow->insertWidget(0, box);
    m_checkBoxes.append(box);
    return box;
}

void PaneroPopup::placeCheckBoxes()
{
    // beside the buttons while the row fits the widest popup; else on a row of their own
    // above them (a long box text with three buttons was cut, p30-dev1 X6)
    if (m_checkBoxes.isEmpty())
        return;
    const QMargins margins = m_layout->contentsMargins();
    if (m_buttonRow->sizeHint().width() + margins.left() + margins.right() <= maximumWidth())
        return;
    auto *row = new QVBoxLayout;
    row->setSpacing(4);
    for (QCheckBox *box : qAsConst(m_checkBoxes)) {
        m_buttonRow->removeWidget(box);
        row->addWidget(box);
    }
    m_layout->insertLayout(m_layout->indexOf(m_buttonRow), row);
}

void PaneroPopup::addContent(QWidget *widget)
{
    widget->setParent(this);
    m_texts->addWidget(widget);
}

QPushButton *PaneroPopup::addButton(const QString &text, const QIcon &icon, int result, Role role)
{
    Q_ASSERT(result != 0);
    auto *button = new QPushButton(role == Primary ? whiteIcon(icon) : icon, text, this);
    button->setAutoDefault(false);
    if (role == Primary)
        button->setObjectName(QStringLiteral("paneroPopupPrimary"));
    styleButton(button, role, m_tone);
    m_buttonRow->addWidget(button);
    m_buttons.append({button, result, role});
    connect(button, &QPushButton::clicked, this, [this, result]() { done(result); });
    return button;
}

void PaneroPopup::styleButton(QPushButton *button, Role role, Tone tone)
{
    if (role == Primary) {
        const QString fill = toneColor(tone == Danger ? Danger : Question).name();
        // off: a plain button's ground, a grey that can be read on it in both looks (review 10-1)
        const QColor off = PaneroColours::readable(QColor(0x83, 0x83, 0x83), QApplication::palette().color(QPalette::Midlight), PaneroColours::Visible);
        button->setStyleSheet(QStringLiteral("QPushButton { background: %1; color: white; border: 1px solid %1;"
                                             " border-radius: 7px; padding: 6px 14px; }"
                                             "QPushButton:hover { background: %2; }"
                                             "QPushButton:focus { border: 2px solid palette(window-text); }"
                                             "QPushButton:disabled { background: palette(midlight); border-color: palette(midlight); color: %3; }")
                                  .arg(fill, QColor(fill).lighter(112).name(), off.name()));
    } else {
        button->setStyleSheet(QStringLiteral("QPushButton { border-radius: 7px; padding: 6px 14px; }"));
    }
}

void PaneroPopup::setDefaultResult(int result)
{
    m_defaultResult = result;
}

void PaneroPopup::setInitialFocus(QWidget *widget)
{
    m_initialFocus = widget;
}

void PaneroPopup::updateSize()
{
    if (!isVisible())
        return; // run() fits it when it opens
    setMinimumHeight(0);
    setMaximumHeight(QWIDGETSIZE_MAX);
    fitSize();
}

void PaneroPopup::showEvent(QShowEvent *event)
{
    // Qt opens a window no wider than two thirds of the screen: on a small one, with a
    // large font, the choices beside each other would be cut
    const int needed = qMin(minimumSizeHint().width(), maximumWidth());
    if (!event->spontaneous() && width() < needed)
        resize(PaneroFit::onScreen(this, QSize(needed, m_layout->hasHeightForWidth() ? m_layout->totalHeightForWidth(needed) : sizeHint().height())));
    QDialog::showEvent(event);
}

void PaneroPopup::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        for (const Button &b : qAsConst(m_buttons)) {
            if (b.button->hasFocus() && b.button->isEnabled()) {
                b.button->click();
                return;
            }
        }
    }
    QDialog::keyPressEvent(event);
}

void PaneroPopup::done(int result)
{
    if (result == QDialog::Rejected) {
        // Esc or the window's close button: Cancel, or the only answer there is
        result = 0;
        for (const Button &b : qAsConst(m_buttons)) {
            if (b.role == Cancel)
                result = b.result;
        }
        if (!result && m_buttons.size() == 1)
            result = m_buttons.first().result;
        if (!result) // no Cancel among several answers: the question stays
            return;
    }
    m_answer = result;
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: popup answered %d \"%s\"\n", result, qPrintable(m_heading ? m_heading->text() : QString()));
    QDialog::done(result);
}

void PaneroPopup::fitSize()
{
    // the height the wrapped texts need at the width they get (Qt sizes the window for
    // the unwrapped heading otherwise, dev.4); never taller than the screen allows.
    // Not sizeHint's height: Qt wraps the text narrower there, and the spare height
    // opened a gap under the heading of a popup with few buttons.
    layout()->activate();
    const int width = qBound(minimumWidth(), sizeHint().width(), maximumWidth());
    const int wrapped = heightForWidth(width);
    int height = wrapped > 0 ? wrapped : sizeHint().height();
    if (const QScreen *screen = (parentWidget() ? parentWidget()->screen() : QGuiApplication::primaryScreen()))
        height = qMin(height, screen->availableGeometry().height() * 85 / 100);
    setFixedSize(width, height);
}

int PaneroPopup::run()
{
    QPushButton *byDefault = nullptr;
    int wanted = m_defaultResult;
    if (!wanted) {
        for (const Button &b : qAsConst(m_buttons)) {
            if (m_tone == Danger ? b.role == Cancel : b.role == Primary)
                wanted = b.result;
        }
    }
    for (const Button &b : qAsConst(m_buttons)) {
        if (b.result == wanted || (!wanted && !byDefault))
            byDefault = b.button;
    }
    if (!byDefault && !m_buttons.isEmpty())
        byDefault = m_buttons.last().button;
    if (byDefault) {
        byDefault->setDefault(true);
        byDefault->setFocus(Qt::OtherFocusReason);
    }
    if (m_initialFocus)
        m_initialFocus->setFocus(Qt::OtherFocusReason);

    // a very long text scrolls instead of making the window taller than the screen
    if (m_text && m_text->heightForWidth(maximumWidth() - 110) > 420) {
        auto *area = new QScrollArea(this);
        area->setFrameShape(QFrame::NoFrame);
        area->setWidgetResizable(true);
        area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_texts->replaceWidget(m_text, area);
        area->setWidget(m_text);
        area->setMinimumHeight(360);
    }

    // an open Qt::Popup (the Activity flyout, a menu) takes every key and stays above:
    // a question closes it first, so it is never hidden or deaf
    for (int i = 0; i < 8; ++i) {
        QWidget *open = QApplication::activePopupWidget();
        if (!open || open == this)
            break;
        open->close();
    }
    setWindowModality(Qt::NonModal);
    qApp->installEventFilter(this);
    m_running = true;
    s_running.append(this);
    ensurePolished();
    placeCheckBoxes();
    fitSize();
    show();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        QStringList buttons;
        for (const Button &b : qAsConst(m_buttons))
            buttons.append(b.button->text().remove(QLatin1Char('&')) + (b.button == byDefault ? QStringLiteral("*") : QString()));
        const bool fits = !m_heading || m_heading->height() >= m_heading->heightForWidth(m_heading->width());
        fprintf(stderr, "ui: popup tone=%s heading=\"%s\" buttons=[%s] heading %s\n", toneName(m_tone),
                qPrintable(m_heading ? m_heading->text().left(60) : QString()), qPrintable(buttons.join(QLatin1Char('|'))),
                fits ? "fits" : "cut");
    }
    bringForward();
    QEventLoop loop;
    connect(this, &QDialog::finished, &loop, &QEventLoop::quit);
    loop.exec();
    qApp->removeEventFilter(this);
    m_running = false;
    s_running.removeAll(this);
    return m_answer;
}

bool PaneroPopup::isAsking()
{
    return !s_running.isEmpty();
}

bool PaneroPopup::belongsToMe(QObject *object) const
{
    // my widgets, and windows that come from them (a combo box's list, a pop-up asked
    // from here: their parent chain leads to me; a completion list has no parent but
    // hands its focus to my field)
    auto mine = [this](const QWidget *widget) {
        for (int hops = 0; widget && hops < 64; ++hops) {
            if (widget == this)
                return true;
            widget = (widget->isWindow() && !widget->parentWidget() && widget->focusProxy()) ? widget->focusProxy()
                                                                                              : widget->parentWidget();
        }
        return false;
    };
    if (auto *window = qobject_cast<QWindow *>(object)) {
        if (window == windowHandle())
            return true;
        const QWidgetList tops = QApplication::topLevelWidgets();
        for (const QWidget *top : tops) {
            if (top->windowHandle() == window)
                return mine(top);
        }
        return false;
    }
    if (object->isWidgetType())
        return mine(static_cast<QWidget *>(object));
    if (auto *shortcut = qobject_cast<QShortcut *>(object))
        return mine(shortcut->parentWidget());
    return false; // the main window's actions (shortcuts)
}

void PaneroPopup::bringForward()
{
    raise();
    activateWindow();
}

bool PaneroPopup::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
    case QEvent::NonClientAreaMouseButtonPress:
    case QEvent::TouchBegin:
    case QEvent::TabletPress:
    case QEvent::ContextMenu:
        if (!belongsToMe(watched)) {
            QTimer::singleShot(0, this, &PaneroPopup::bringForward);
            return true;
        }
        break;
    case QEvent::MouseButtonRelease:
    case QEvent::Wheel:
    case QEvent::KeyPress:
    case QEvent::KeyRelease:
    case QEvent::Shortcut:
    case QEvent::DragEnter:
    case QEvent::DragMove:
    case QEvent::Drop:
        if (!belongsToMe(watched))
            return true;
        break;
    case QEvent::Close:
        // Panero's windows stay open while the question waits
        if (!belongsToMe(watched) && watched->isWidgetType() && static_cast<QWidget *>(watched)->isWindow()) {
            event->ignore();
            return true;
        }
        break;
    default:
        break;
    }
    return QDialog::eventFilter(watched, event);
}
