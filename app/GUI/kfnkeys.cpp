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
#include <QKeyEvent>
#include <QStandardPaths>
#include <QTimer>

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KI18n/KLocalizedString>
#include <KXmlGui/KActionCollection>

#include "../defaults.h"
#include "../icon.h"
#include "../krglobal.h"
#include "../krmainwindow.h"
#include "../kractions.h"
#include "../panerotoollist.h"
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
    : QAbstractButton(parent)
{
    m_normal.action = action;
    m_normal.word = word;
    m_normal.iconName = iconName;
    // clicking a function key never takes the keyboard away from the panels
    setFocusPolicy(Qt::NoFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    updateIcon();
    m_face = m_normal;
    watch(action);
    // the face shown decides what a click runs (the Shift face while Shift is held)
    connect(this, &QAbstractButton::clicked, this, [this]() {
        // a list of files over a panel has the keyboard: the button means that list, as its key does
        PaneroToolList *list = PaneroToolList::isFileAction(m_face.action) ? PaneroToolList::focused() : nullptr;
        if (list)
            list->perform(m_face.action);
        else if (m_face.action)
            m_face.action->trigger();
    });
    syncState();
}

void PaneroFnButton::watch(QAction *action)
{
    if (!action)
        return;
    connect(action, &QAction::changed, this, [this, action]() {
        if (m_face.action == action)
            syncState(); // Panero: F5/F6 name the destination in their tooltips (UX-16)
        update();
    });
}

void PaneroFnButton::syncState()
{
    setText(m_face.word);
    // screen readers (and UI Automation) hear the key too: "Copy (F5)"; also keeps the
    // F8 key apart from the toolbar's Trash / Recycle Bin button
    QString key = hintOf(m_face);
    if (m_shifted && !key.isEmpty()) // the Shift layer shows "F2" while Shift is held
        key = QKeySequence(Qt::SHIFT | QKeySequence(key)[0]).toString(QKeySequence::NativeText);
    setAccessibleName(key.isEmpty() ? m_face.word : i18nc("function key: word (key)", "%1 (%2)", m_face.word, key));
    setToolTip(m_face.action ? m_face.action->toolTip() : QString());
    setEnabled(m_face.action && m_face.action->isEnabled());
}

QString PaneroFnButton::hintOf(const Face &face)
{
    if (!face.hint.isEmpty())
        return face.hint;
    return face.action ? face.action->shortcut().toString(QKeySequence::NativeText) : QString();
}

QString PaneroFnButton::keyHint() const
{
    return hintOf(m_face);
}

void PaneroFnButton::updateIcon()
{
    // a toggle (Quick View) keeps its action's own icon, as on the toolbar; an empty key
    // of the Shift layer has none
    for (Face *face : {&m_normal, &m_shift}) {
        if (face->iconName.isEmpty())
            face->icon = face->action ? face->action->icon() : QIcon();
        else
            face->icon = lineIcon(face->iconName);
    }
    m_face.icon = m_shifted ? m_shift.icon : m_normal.icon;
    update();
}

void PaneroFnButton::setShiftFace(QAction *action, const QString &word, const QString &iconName, const QString &hint)
{
    m_shift = Face();
    m_shift.action = action;
    m_shift.word = word;
    m_shift.iconName = iconName;
    m_shift.hint = hint;
    if (!iconName.isEmpty())
        m_shift.icon = lineIcon(iconName);
    else if (action)
        m_shift.icon = action->icon();
    watch(action);
}

void PaneroFnButton::setShifted(bool shifted, Detail detail)
{
    m_shifted = shifted;
    m_shownDetail = shifted ? detail : m_detail;
    m_face = shifted ? m_shift : m_normal;
    syncState();
    update(); // the key keeps its place: the layout follows the normal faces
}

int PaneroFnButton::faceWidth(const Face &face, Detail detail) const
{
    const QFontMetrics fm(font());
    const QFontMetrics fmHint(hintFont(font()));
    const QString hint = hintOf(face);
    int w = 2 * Padding + fm.horizontalAdvance(face.word);
    if (detail != WordOnly && !face.icon.isNull())
        w += IconSize + IconGap;
    if (detail == Full && !hint.isEmpty())
        w += HintGap + fmHint.horizontalAdvance(hint);
    return w;
}

int PaneroFnButton::widthFor(Detail detail) const
{
    return faceWidth(m_normal, detail);
}

int PaneroFnButton::shiftWidthFor(Detail detail) const
{
    return faceWidth(m_shift, detail);
}

void PaneroFnButton::setDetail(Detail detail)
{
    if (m_detail == detail)
        return;
    m_detail = detail;
    if (!m_shifted)
        m_shownDetail = detail;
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
    const bool checked = m_face.action && m_face.action->isCheckable() && m_face.action->isChecked();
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
    QString word = m_face.word;
    int wordWidth = fmWord.horizontalAdvance(word);
    const int hintWidth = hint.isEmpty() ? 0 : fmHint.horizontalAdvance(hint);
    // the bar chooses the same detail for every key (KFnKeys::fitDetail)
    bool showIcon = !m_face.icon.isNull() && m_shownDetail != WordOnly;
    bool showHint = !hint.isEmpty() && m_shownDetail == Full;
    auto total = [&]() {
        return (showIcon ? IconSize + IconGap : 0) + wordWidth + (showHint ? HintGap + hintWidth : 0);
    };
    const int available = width() - 2 * Padding;
    if (total() > available)
        showHint = false;
    if (total() > available)
        showIcon = false;
    if (total() > available) {
        word = fmWord.elidedText(m_face.word, Qt::ElideRight, qMax(0, available));
        wordWidth = fmWord.horizontalAdvance(word);
    }

    int x = qMax(0, (width() - total()) / 2);
    const int baseline = (height() + fmWord.ascent() - fmWord.descent()) / 2;
    if (showIcon) {
        m_face.icon.paint(&p, QRect(x, (height() - IconSize) / 2, IconSize, IconSize), Qt::AlignCenter,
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
    // the Shift layer comes after a short hold of Shift alone, so typing a capital or
    // Shift+arrows never makes the bar flicker
    m_shiftTimer = new QTimer(this);
    m_shiftTimer->setSingleShot(true);
    m_shiftTimer->setInterval(250);
    connect(m_shiftTimer, &QTimer::timeout, this, [this]() { setShiftLayer(true); });
    rebuild();
    // Panero Line icons follow light/dark
    connect(PaneroAppearance::instance(), &PaneroAppearance::appearanceChanged, this, [this]() {
        for (PaneroFnButton *button : qAsConst(m_buttons))
            button->updateIcon();
    });
    // a switch on the event's type, nothing more, for every other event
    qApp->installEventFilter(this);
}

bool KFnKeys::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::KeyPress: {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Shift) {
            if (!key->isAutoRepeat() && !m_shiftShown && key->modifiers() == Qt::ShiftModifier && isVisible()
                && QApplication::activeWindow() == window() && !QApplication::activePopupWidget())
                m_shiftTimer->start();
        } else {
            m_shiftTimer->stop(); // Shift with another key: a capital, Shift+arrows, Shift+F5
            if (m_shiftShown && !(key->modifiers() & Qt::ShiftModifier))
                setShiftLayer(false);
        }
        break;
    }
    case QEvent::KeyRelease:
        if (static_cast<QKeyEvent *>(event)->key() == Qt::Key_Shift && !static_cast<QKeyEvent *>(event)->isAutoRepeat()) {
            m_shiftTimer->stop();
            setShiftLayer(false);
        }
        break;
    case QEvent::MouseMove:
    case QEvent::MouseButtonPress:
        // Shift let go while a pop-up had the keys: the pointer's next move tells
        if (m_shiftShown && !(static_cast<QInputEvent *>(event)->modifiers() & Qt::ShiftModifier))
            setShiftLayer(false);
        break;
    case QEvent::WindowDeactivate:
        if (watched == window()) {
            m_shiftTimer->stop();
            setShiftLayer(false);
        }
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void KFnKeys::setShiftLayer(bool shown)
{
    if (m_shiftShown == shown)
        return;
    m_shiftShown = shown;
    if (shown && !m_shiftFacesReady) {
        // one pass over the actions: the commands on Shift+F1…F12
        m_shiftCommands.clear();
        const QList<QAction *> actions = mainWindow->actions()->actions();
        for (QAction *action : actions) {
            for (const QKeySequence &seq : action->shortcuts()) {
                const int key = seq.count() == 1 ? seq[0] : 0;
                if ((key & Qt::KeyboardModifierMask) == Qt::ShiftModifier && (key & ~Qt::KeyboardModifierMask) >= Qt::Key_F1
                    && (key & ~Qt::KeyboardModifierMask) <= Qt::Key_F12 && !m_shiftCommands.contains(key))
                    m_shiftCommands.insert(key, action);
            }
        }
        for (PaneroFnButton *button : qAsConst(m_buttons))
            setShiftFace(button);
        m_shiftFacesReady = true;
    }
    // every key keeps its place; the Shift faces show the most detail that fits all
    PaneroFnButton::Detail detail = PaneroFnButton::WordOnly;
    if (shown) {
        for (PaneroFnButton::Detail d : {PaneroFnButton::Full, PaneroFnButton::IconAndWord}) {
            bool fits = true;
            for (PaneroFnButton *button : qAsConst(m_buttons))
                fits = fits && button->shiftWidthFor(d) <= button->width();
            if (fits) {
                detail = d;
                break;
            }
        }
    }
    for (PaneroFnButton *button : qAsConst(m_buttons))
        button->setShifted(shown, detail);
    trace(shown ? QStringLiteral("fnkeys shift: %1").arg(describe()) : QStringLiteral("fnkeys shift off"));
    if (shown) {
        // for the window tests: where the keys are
        QStringList at;
        for (PaneroFnButton *button : qAsConst(m_buttons)) {
            const QPoint c = button->mapToGlobal(button->rect().center());
            at << QStringLiteral("%1,%2").arg(c.x()).arg(c.y());
        }
        trace(QStringLiteral("fnkeys keys at %1").arg(at.join(QLatin1Char(' '))));
        trace(QStringLiteral("fnkeys shift detail=%1").arg(detail == PaneroFnButton::Full ? QStringLiteral("full")
                                                           : detail == PaneroFnButton::IconAndWord ? QStringLiteral("icon-word")
                                                                                                   : QStringLiteral("word")));
    }
}

void KFnKeys::setShiftFace(PaneroFnButton *button)
{
    // the F key of the normal key (Copy F5 -> Shift+F5); keys without one (Ctrl+C) and
    // F keys with nothing on Shift are empty while Shift is held
    int fkey = 0;
    if (QAction *action = button->action()) {
        const QKeySequence seq = action->shortcut();
        if (seq.count() == 1 && seq[0] >= Qt::Key_F1 && seq[0] <= Qt::Key_F12)
            fkey = seq[0];
    }
    QAction *found = fkey ? m_shiftCommands.value(int(Qt::SHIFT) | fkey) : nullptr;
    if (!found) {
        button->setShiftFace(nullptr, QString(), QString(), QString());
        return;
    }
    // short words for the bar; another command (a key set in Settings) shows its own
    // name without the accelerator and the dots
    struct Known {
        const char *name;
        KLocalizedString word;
        const char *icon;
    };
    const Known known[] = {
        {"multirename", ki18nc("function key with Shift", "Multi-Rename"), "edit-rename"},
        {"F3_ViewDlg", ki18nc("function key with Shift: view a file by its name", "View…"), "document-print-preview"},
        {"edit_new_file", ki18nc("function key with Shift", "New File"), "document-new"},
        {"F5_Copy_Queue", ki18nc("function key with Shift", "Copy Later"), "edit-copy"},
        {"F6_Move_Queue", ki18nc("function key with Shift", "Move Later"), "edit-move"},
        {"alternative delete", ki18nc("function key with Shift: delete without the Trash", "Delete"), "edit-delete"},
    };
    QString word, icon;
    for (const Known &k : known) {
        if (found->objectName() == QLatin1String(k.name)) {
            word = k.word.toString();
            icon = QLatin1String(k.icon);
        }
    }
    // Shift+F8 does the other of F8's two: without the Trash, or into it
    if (found->objectName() == QLatin1String("alternative delete")
        && !(m_trashAvailable && KConfigGroup(krConfig, "General").readEntry("Move To Trash", _MoveToTrash))) {
        word = PANERO_TEXT(i18nc("function key", "Trash"), i18nc("function key", "Recycle Bin"));
        icon = QStringLiteral("user-trash");
    }
    if (word.isEmpty()) {
        word = found->text().remove(QLatin1Char('&'));
        if (word.endsWith(QStringLiteral("…")))
            word.chop(1);
    }
    // while Shift is held the key shows its F key alone ("Multi-Rename F2"): it fits in
    // the key's place, and Shift is the key being held
    button->setShiftFace(found, word, icon, QKeySequence(fkey).toString(QKeySequence::NativeText));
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
    m_shiftShown = false;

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
    m_shiftFacesReady = false; // looked up at the first Shift (nothing at start)
    fitDetail();
    trace(QStringLiteral("fnkeys %1: %2").arg(m_onePanel ? QStringLiteral("one-panel") : QStringLiteral("two-panel"), describe()));
}

void KFnKeys::fitDetail()
{
    // the most detail that fits for all keys: icon + word + key, then icon + word, then the word
    const QMargins margins = m_layout->contentsMargins();
    const QList<PaneroFnButton *> &keys = m_buttons;
    const int available = width() - margins.left() - margins.right() - m_layout->spacing() * qMax(0, keys.size() - 1);
    PaneroFnButton::Detail detail = PaneroFnButton::WordOnly;
    for (PaneroFnButton::Detail d : {PaneroFnButton::Full, PaneroFnButton::IconAndWord}) {
        int needed = 0;
        for (PaneroFnButton *button : keys)
            needed += button->widthFor(d);
        if (needed <= available) {
            detail = d;
            break;
        }
    }
    for (PaneroFnButton *button : keys)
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
