/*
    SPDX-FileCopyrightText: 2000 Shie Erlich <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2000 Rafi Yanai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "kfnkeys.h"

// QtGui
#include <QPainter>
// QtWidgets
#include <QApplication>
#include <QHBoxLayout>
#include <QStandardPaths>

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KI18n/KLocalizedString>
#include <KXmlGui/KActionCollection>

#include "../defaults.h"
#include "../icon.h"
#include "../krglobal.h"
#include "../krmainwindow.h"
#include "../kractions.h"
#include "../panerowording.h"
#include "../Panel/listpanelactions.h"
#include "../Panel/paneroappearance.h"

namespace
{
constexpr int IconSize = 16;
constexpr int Padding = 5;     // left and right inside a key
constexpr int IconGap = 5;     // icon to word
constexpr int HintGap = 4;     // word to key hint

void trace(const QString &line)
{
    static const bool enabled = qEnvironmentVariableIsSet("PANERO_UI_TRACE");
    if (enabled) {
        fprintf(stderr, "ui: %s\n", line.toLocal8Bit().constData());
        fflush(stderr);
    }
}

/// Panero Line icon (D-014) for the current light/dark look; the icon theme's otherwise
QIcon lineIcon(const QString &name)
{
    const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
    const QString file = QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                                QStringLiteral("panero/icons/panero-line/%1/%2.svg")
                                                    .arg(dark ? QStringLiteral("dark") : QStringLiteral("light"), name));
    if (!file.isEmpty())
        return QIcon(file);
    return Icon(name);
}

QFont hintFont(const QFont &base)
{
    QFont f = base;
    if (base.pointSizeF() > 0)
        f.setPointSizeF(base.pointSizeF() * 0.82);
    else if (base.pixelSize() > 0)
        f.setPixelSize(qMax(8, int(base.pixelSize() * 0.82)));
    return f;
}
} // namespace

PaneroFnButton::PaneroFnButton(QAction *action, const QString &word, const QString &iconName, QWidget *parent)
    : QAbstractButton(parent), m_action(action), m_word(word), m_iconName(iconName)
{
    // clicking a function key never takes the keyboard away from the panels
    setFocusPolicy(Qt::NoFocus);
    setText(word);
    // screen readers (and UI Automation) hear the key too: "Copy (F5)"; also keeps the
    // F8 key apart from the toolbar's Trash / Recycle Bin button
    const QString key = action ? action->shortcut().toString(QKeySequence::NativeText) : QString();
    setAccessibleName(key.isEmpty() ? word : i18nc("function key: word (key)", "%1 (%2)", word, key));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    updateIcon();
    if (action) {
        setToolTip(action->toolTip());
        setEnabled(action->isEnabled());
        connect(this, &QAbstractButton::clicked, action, &QAction::trigger);
        connect(action, &QAction::changed, this, [this]() {
            if (m_action) {
                setEnabled(m_action->isEnabled());
                setToolTip(m_action->toolTip()); // Panero: F5/F6 name the destination (UX-16)
            }
            update();
        });
    }
}

QString PaneroFnButton::keyHint() const
{
    return m_action ? m_action->shortcut().toString(QKeySequence::NativeText) : QString();
}

void PaneroFnButton::updateIcon()
{
    // a toggle (Quick View) keeps its action's own icon, as on the toolbar
    m_icon = m_iconName.isEmpty() && m_action ? m_action->icon() : lineIcon(m_iconName);
    update();
}

int PaneroFnButton::widthFor(Detail detail) const
{
    const QFontMetrics fm(font());
    const QFontMetrics fmHint(hintFont(font()));
    const QString hint = keyHint();
    int w = 2 * Padding + fm.horizontalAdvance(m_word);
    if (detail != WordOnly && !m_icon.isNull())
        w += IconSize + IconGap;
    if (detail == Full && !hint.isEmpty())
        w += HintGap + fmHint.horizontalAdvance(hint);
    return w;
}

void PaneroFnButton::setDetail(Detail detail)
{
    if (m_detail == detail)
        return;
    m_detail = detail;
    updateGeometry();
    update();
}

QSize PaneroFnButton::sizeHint() const
{
    const QFontMetrics fm(font());
    return QSize(widthFor(m_detail), qMax(IconSize, fm.height()) + 12);
}

QSize PaneroFnButton::minimumSizeHint() const
{
    const QFontMetrics fm(font());
    return QSize(fm.horizontalAdvance(QStringLiteral("Xx…")) + 4, qMax(IconSize, fm.height()) + 12);
}

bool PaneroFnButton::event(QEvent *e)
{
    switch (e->type()) {
    case QEvent::Enter:
        m_hover = true;
        update();
        break;
    case QEvent::Leave:
        m_hover = false;
        update();
        break;
    default:
        break;
    }
    return QAbstractButton::event(e);
}

void PaneroFnButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPalette pal = palette();
    const bool checked = m_action && m_action->isCheckable() && m_action->isChecked();
    const bool down = isDown();
    if (down || checked || (m_hover && isEnabled())) {
        const QRectF r = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
        p.setPen(checked ? QPen(pal.color(QPalette::Highlight), 1) : QPen(Qt::NoPen));
        p.setBrush(down || checked ? pal.color(QPalette::Midlight) : pal.color(QPalette::Base));
        p.drawRoundedRect(r, 7, 7);
    }

    const QFont wordFont = font();
    const QFont smallFont = hintFont(wordFont);
    const QFontMetrics fmWord(wordFont);
    const QFontMetrics fmHint(smallFont);
    const QString hint = keyHint();
    QString word = m_word;
    int wordWidth = fmWord.horizontalAdvance(word);
    const int hintWidth = hint.isEmpty() ? 0 : fmHint.horizontalAdvance(hint);
    // the bar chooses the same detail for every key (KFnKeys::fitDetail)
    bool showIcon = !m_icon.isNull() && m_detail != WordOnly;
    bool showHint = !hint.isEmpty() && m_detail == Full;
    auto total = [&]() {
        return (showIcon ? IconSize + IconGap : 0) + wordWidth + (showHint ? HintGap + hintWidth : 0);
    };
    const int available = width() - 2 * Padding;
    if (total() > available)
        showHint = false;
    if (total() > available)
        showIcon = false;
    if (total() > available) {
        word = fmWord.elidedText(m_word, Qt::ElideRight, qMax(0, available));
        wordWidth = fmWord.horizontalAdvance(word);
    }

    int x = qMax(0, (width() - total()) / 2);
    const int baseline = (height() + fmWord.ascent() - fmWord.descent()) / 2;
    if (showIcon) {
        m_icon.paint(&p, QRect(x, (height() - IconSize) / 2, IconSize, IconSize), Qt::AlignCenter,
                     isEnabled() ? QIcon::Normal : QIcon::Disabled);
        x += IconSize + IconGap;
    }
    const QColor text = pal.color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);
    p.setPen(text);
    p.setFont(wordFont);
    p.drawText(QPoint(x, baseline), word);
    x += wordWidth;
    if (showHint) {
        QColor dim = text;
        dim.setAlphaF(0.55);
        p.setPen(dim);
        p.setFont(smallFont);
        p.drawText(QPoint(x + HintGap, baseline), hint);
    }
}

KFnKeys::KFnKeys(QWidget *parent, KrMainWindow *mainWindow) :
        QWidget(parent), mainWindow(mainWindow)
{
    m_layout = new QHBoxLayout(this);
    m_layout->setContentsMargins(4, 2, 4, 2);
    m_layout->setSpacing(2);
    rebuild();
    // Panero Line icons follow light/dark
    connect(PaneroAppearance::instance(), &PaneroAppearance::appearanceChanged, this, [this]() {
        for (PaneroFnButton *button : qAsConst(m_buttons))
            button->updateIcon();
    });
}

void KFnKeys::setOnePanel(bool onePanel)
{
    if (m_onePanel == onePanel)
        return;
    m_onePanel = onePanel;
    rebuild();
}

void KFnKeys::setTrashAvailable(bool available)
{
    if (m_trashAvailable == available)
        return;
    m_trashAvailable = available;
    rebuild();
}

void KFnKeys::rebuild()
{
    qDeleteAll(m_buttons);
    m_buttons.clear();

    ListPanelActions *a = mainWindow->listPanelActions();
    const bool toTrash = m_trashAvailable && KConfigGroup(krConfig, "General").readEntry("Move To Trash", _MoveToTrash);
    const QString trashWord = toTrash ? PANERO_TEXT(i18nc("function key", "Trash"), i18nc("function key", "Recycle Bin"))
                                      : i18nc("function key", "Delete");
    const QString trashIcon = toTrash ? QStringLiteral("user-trash") : QStringLiteral("edit-delete");
    // Panero (W-15): the menus name what F8 and Shift+Del do here
    a->actDeleteF8->setText(toTrash ? PANERO_TEXT(i18n("Move to Trash"), i18n("Move to Recycle Bin")) : i18n("Delete Permanently"));

    if (!m_onePanel) {
        // two panels (D-024, option B): F2-F9; no Quit (the window's close button, F10 still quits)
        m_buttons << setup(a->actRenameF2, i18nc("function key", "Rename"), QStringLiteral("edit-rename"))
                  << setup(a->actViewFileF3, i18nc("function key", "View"), QStringLiteral("document-print-preview"))
                  << setup(a->actEditFileF4, i18nc("function key", "Edit"), QStringLiteral("document-edit"))
                  << setup(a->actCopyF5, i18nc("function key", "Copy"), QStringLiteral("edit-copy"))
                  << setup(a->actMoveF6, i18nc("function key", "Move"), QStringLiteral("edit-move"))
                  << setup(a->actNewFolderF7, i18nc("function key", "New Folder"), QStringLiteral("folder-new"))
                  << setup(a->actDeleteF8, trashWord, trashIcon)
                  << setup(a->actTerminalF9, i18nc("function key", "Terminal"), QStringLiteral("utilities-terminal"));
    } else {
        // one panel: the clipboard instead of the other panel, and Quick View
        m_buttons << setup(a->actRenameF2, i18nc("function key", "Rename"), QStringLiteral("edit-rename"))
                  << setup(a->actEditFileF4, i18nc("function key", "Edit"), QStringLiteral("document-edit"))
                  << setup(a->actCopy, i18nc("function key", "Copy"), QStringLiteral("edit-copy"))
                  << setup(a->actCut, i18nc("function key", "Cut"), QStringLiteral("edit-cut"))
                  << setup(a->actPaste, i18nc("function key", "Paste"), QStringLiteral("edit-paste"))
                  << setup(a->actNewFolderF7, i18nc("function key", "New Folder"), QStringLiteral("folder-new"))
                  << setup(a->actDeleteF8, trashWord, trashIcon)
                  << setup(a->actTerminalF9, i18nc("function key", "Terminal"), QStringLiteral("utilities-terminal"));
        if (QAction *quickView = mainWindow->actions()->action(QStringLiteral("panero quick view")))
            m_buttons << setup(quickView, i18nc("function key", "Quick View"), QString());
    }
    // widths follow the texts (a long "New Folder" gets more room than "Edit")
    for (PaneroFnButton *button : qAsConst(m_buttons))
        m_layout->addWidget(button);
    fitDetail();
    trace(QStringLiteral("fnkeys %1: %2").arg(m_onePanel ? QStringLiteral("one-panel") : QStringLiteral("two-panel"), describe()));
}

void KFnKeys::fitDetail()
{
    // the most detail that fits for all keys: icon + word + key, then icon + word, then the word
    const QMargins margins = m_layout->contentsMargins();
    const int available = width() - margins.left() - margins.right() - m_layout->spacing() * qMax(0, m_buttons.size() - 1);
    PaneroFnButton::Detail detail = PaneroFnButton::WordOnly;
    for (PaneroFnButton::Detail d : {PaneroFnButton::Full, PaneroFnButton::IconAndWord}) {
        int needed = 0;
        for (PaneroFnButton *button : qAsConst(m_buttons))
            needed += button->widthFor(d);
        if (needed <= available) {
            detail = d;
            break;
        }
    }
    for (PaneroFnButton *button : qAsConst(m_buttons))
        button->setDetail(detail);
}

void KFnKeys::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    fitDetail();
}

QString KFnKeys::describe() const
{
    QStringList keys;
    for (PaneroFnButton *button : m_buttons)
        keys << (button->keyHint().isEmpty() ? button->word() : button->word() + QLatin1Char(' ') + button->keyHint());
    return keys.join(QLatin1Char('|'));
}

void KFnKeys::updateShortcuts()
{
    // new key hints and possibly Trash/Delete (Settings changed): build the keys again
    rebuild();
}

PaneroFnButton *KFnKeys::setup(QAction *action, const QString &text, const QString &iconName)
{
    return new PaneroFnButton(action, text, iconName, this);
}
