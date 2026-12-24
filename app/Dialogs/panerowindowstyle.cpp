/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerowindowstyle.h"

#include "paneropopup.h"
#include "paneropopupparts.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QEvent>
#include <QLabel>
#include <QLayout>
#include <QPushButton>
#include <QTimer>
#include <QVariant>
#include <QWidget>

#include <cstdio>

namespace
{
bool tracing()
{
    static const bool on = qEnvironmentVariableIsSet("PANERO_UI_TRACE");
    return on;
}

const char styledProperty[] = "paneroWindowStyled";
const char primaryProperty[] = "paneroPrimary";
const char chipProperty[] = "paneroChip";
const char ownStyleProperty[] = "paneroOwnStyle";

// makes @p window as much higher as the label with the most hidden lines needs
void growForWrappedText(QWidget *window)
{
    int missing = 0;
    const QList<QLabel *> labels = window->findChildren<QLabel *>();
    for (const QLabel *label : labels)
        if (label->wordWrap() && label->isVisible())
            missing = qMax(missing, label->heightForWidth(label->width()) - label->height());
    if (tracing())
        fprintf(stderr, "ui: about hidden=%d\n", missing);
    if (missing > 0)
        window->resize(window->width(), window->height() + missing);
}

// gives a dialog window the look on its first Show (children are shown and polished by
// then, a button box has chosen its default button, and nothing is painted yet)
class DialogFilter : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::Show && qobject_cast<QDialog *>(object)) {
            auto *widget = static_cast<QWidget *>(object);
            if (widget->isWindow() && !qobject_cast<PaneroPopup *>(widget) && !widget->property(ownStyleProperty).toBool())
                PaneroWindowStyle::apply(widget);
            // KDE's About window reckons its height without the lines that wrap: the last
            // line, the homepage, was cut in half
            if (widget->inherits("KAboutApplicationDialog"))
                QTimer::singleShot(0, widget, [widget] {
                    growForWrappedText(widget);
                });
        } else if (event->type() == QEvent::Show && tracing() && object->inherits("QComboBoxPrivateContainer")) {
            // window tests: a combo box's list is under the field with readable rows
            auto *list = static_cast<QWidget *>(object);
            auto *combo = qobject_cast<QComboBox *>(list->parentWidget());
            if (combo && combo->view()) {
                const int fieldBottom = combo->mapToGlobal(QPoint(0, combo->height())).y();
                const int listTop = list->mapToGlobal(QPoint(0, 0)).y();
                fprintf(stderr, "ui: combo list rows=%d row=%d height=%d below=%d\n", combo->count(),
                        combo->count() > 0 ? combo->view()->visualRect(combo->model()->index(0, combo->modelColumn())).height() : 0,
                        list->height(), listTop >= fieldBottom - 2 ? 1 : 0);
            }
        } else if (event->type() == QEvent::Show && qobject_cast<QComboBox *>(object)) {
            PaneroPopupParts::roomForText(static_cast<QComboBox *>(object));
        } else if (event->type() == QEvent::Polish && qobject_cast<QComboBox *>(object)) {
            // a combo box made after its window got the style (a page built later)
            auto *combo = static_cast<QComboBox *>(object);
            if (combo->window() && combo->window()->property(styledProperty).toBool())
                PaneroPopupParts::styleComboLists(combo);
        }
        return false;
    }
};

QString sheet()
{
    const QColor accent = PaneroPopup::toneColor(PaneroPopup::Question);
    // fields, lists and buttons as in the pop-ups (paneropopupparts.cpp); sections are
    // headings, tabs are pills in the accent colour
    return QStringLiteral(
               "QGroupBox { border: none; margin-top: 1.6em; padding-top: 2px; font-weight: 600; }"
               "QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 0px; padding: 0px; }"
               "QTabWidget::pane { border: none; border-top: 1px solid palette(midlight); }"
               "QTabBar::tab { border: 1px solid transparent; border-radius: 7px; padding: 5px 14px; margin: 0px 4px 6px 0px; }"
               "QTabBar::tab:selected { background: %1; color: white; }"
               "QTabBar::tab:hover:!selected { border-color: palette(mid); }"
               "QTreeView, QListView, QTableView, QTextEdit, QPlainTextEdit { border: 1px solid palette(midlight); border-radius: 8px; }"
               "QPushButton { border: 1px solid palette(mid); border-radius: 7px; padding: 5px 14px; background: palette(button); }"
               "QPushButton:hover { border-color: %1; }"
               "QPushButton:focus { border: 2px solid palette(highlight); padding: 4px 13px; }"
               "QPushButton:disabled { color: %3; border-color: palette(midlight); }"
               "QPushButton:checked { background: palette(midlight); border: 2px solid %1; padding: 4px 13px; }"
               "QPushButton[paneroPrimary=\"true\"] { background: %1; color: white; border-color: %1; }"
               "QPushButton[paneroPrimary=\"true\"]:hover { background: %2; }"
               "QPushButton[paneroPrimary=\"true\"]:focus { border: 2px solid palette(window-text); }"
               "QPushButton[paneroPrimary=\"true\"]:disabled { background: palette(midlight); color: %3; border-color: palette(midlight); }"
               "QPushButton[paneroChip=\"true\"], QToolButton[paneroChip=\"true\"] { border: 1px solid palette(midlight); border-radius: 13px;"
               " padding: 3px 10px; background: palette(base); }"
               "QPushButton[paneroChip=\"true\"]:hover, QToolButton[paneroChip=\"true\"]:hover { border-color: %1; }")
               .arg(accent.name(), accent.lighter(112).name(), PaneroPopupParts::dimmedText().name())
        + PaneroPopupParts::fieldSheet();
}
}

namespace PaneroWindowStyle
{
void makeChip(QAbstractButton *button)
{
    button->setProperty(chipProperty, true);
}

void keepOwnStyle(QWidget *window)
{
    window->setProperty(ownStyleProperty, true);
}

void installForDialogs()
{
    qApp->installEventFilter(new DialogFilter(qApp));
}

void apply(QWidget *window, QAbstractButton *primary)
{
    if (!window || window->property(styledProperty).toBool())
        return;
    window->setProperty(styledProperty, true);
    QElapsedTimer timer;
    timer.start();
    const QList<QPushButton *> buttons = window->findChildren<QPushButton *>();
    if (!primary) {
        for (QPushButton *b : buttons) {
            if (b->isDefault()) {
                primary = b;
                break;
            }
        }
    }
    if (!primary) {
        for (QDialogButtonBox *box : window->findChildren<QDialogButtonBox *>()) {
            for (QAbstractButton *b : box->buttons()) {
                if (box->buttonRole(b) == QDialogButtonBox::AcceptRole) {
                    primary = b;
                    break;
                }
            }
            if (primary)
                break;
        }
    }
    if (primary)
        primary->setProperty(primaryProperty, true);
    // a verb in words, as in the pop-ups; buttons that are only an icon keep it
    for (QPushButton *b : buttons) {
        if (!b->text().isEmpty() && !b->property(chipProperty).toBool())
            b->setIcon(QIcon());
    }
    if (QLayout *layout = window->layout())
        layout->setContentsMargins(16, 14, 16, 14);
    window->setStyleSheet(window->styleSheet() + sheet());
    PaneroPopupParts::styleComboLists(window);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: window style %s in %lld ms\n", window->metaObject()->className(), static_cast<long long>(timer.elapsed()));
}
}
