/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPATHBAR_H
#define PANEROPATHBAR_H

#include "../FileSystem/paneropaths.h"

#include <KFilePlacesModel>
#include <KUrlComboBox>
#include <KUrlNavigator>

#include <QEvent>
#include <QLineEdit>
#include <QPushButton>

#include <functional>
#include <memory>

/**
 * The path bar of the panels and of Panero's file chooser: KDE's, with the places' names in
 * the path. KUrlNavigator writes the folder's address into its field again whenever the
 * places change (a drive is plugged in, a cloud drive connects, the places are read just
 * after the start): a path the user was typing was gone. Here it stays.
 */
namespace PaneroPathBar
{
/// "Trash" on the first button, not "trash:", and on Windows no button for the "/" before the
/// drive's letter ("/C", then "C:"); a server is the first button there. KUrlNavigator writes its buttons again also
/// without a signal; each time it asks for its layout, before it is painted.
class PlaceNames : public QObject
{
public:
    explicit PlaceNames(KUrlNavigator *bar)
        : QObject(bar)
        , m_bar(bar)
    {
    }
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched != m_bar || event->type() != QEvent::LayoutRequest)
            return false;
#ifdef Q_OS_WIN
        if (m_bar->locationUrl().isLocalFile()) {
            const QString server = m_bar->locationUrl().host();
            for (auto *button : m_bar->findChildren<QPushButton *>(QString(), Qt::FindDirectChildrenOnly)) {
                if (!withoutMark(button->text()).startsWith(QLatin1Char('/')) || button->isHidden())
                    continue;
                if (server.isEmpty())
                    button->hide();
                else
                    button->setText(QStringLiteral("\\\\") + server);
            }
            return false;
        }
#endif
        const QString scheme = m_bar->locationUrl().scheme();
        const QString place = PaneroPaths::placeName(scheme);
        if (place.isEmpty())
            return false;
        for (auto *button : m_bar->findChildren<QPushButton *>(QString(), Qt::FindDirectChildrenOnly)) {
            if (withoutMark(button->text()) != scheme + QLatin1Char(':') || button->isHidden())
                continue;
#ifdef Q_OS_WIN
            if (place == QLatin1String("/")) { // an archive: its path begins with the drive too
                button->hide();
                continue;
            }
#endif
            button->setText(place);
        }
        return false;
    }

private:
    /// (KDE marks a letter of some buttons for the keyboard: "&C:")
    static QString withoutMark(QString text) { return text.remove(QLatin1Char('&')); }

    KUrlNavigator *const m_bar;
};

inline KUrlNavigator *create(QWidget *parent)
{
    struct Typed {
        QLineEdit *field = nullptr;
        QString text;
        int cursor = 0, from = -1, length = 0;
        bool typing = false;
    };
    const auto typed = std::make_shared<Typed>();
    auto *places = new KFilePlacesModel(parent);
    // one of these before the navigator's own slots, one after them: slots are called in the
    // order they were connected
    const auto remember = [typed]() {
        QLineEdit *field = typed->field;
        typed->typing = field && field->isVisible() && field->hasFocus();
        if (!typed->typing)
            return;
        typed->text = field->text();
        typed->cursor = field->cursorPosition();
        typed->from = field->selectionStart();
        typed->length = field->selectedText().size();
    };
    const auto putBack = [typed]() {
        QLineEdit *field = typed->field;
        if (!typed->typing || !field || field->text() == typed->text)
            return;
        field->setText(typed->text);
        if (typed->from >= 0)
            field->setSelection(typed->from, typed->length);
        else
            field->setCursorPosition(typed->cursor);
    };
    const auto connectAll = [places](const std::function<void()> &slot) {
        QObject::connect(places, &QAbstractItemModel::rowsInserted, places, slot);
        QObject::connect(places, &QAbstractItemModel::rowsRemoved, places, slot);
        QObject::connect(places, &QAbstractItemModel::dataChanged, places, slot);
    };
    connectAll(remember);
    auto *bar = new KUrlNavigator(places, QUrl(), parent);
    typed->field = bar->editor()->lineEdit();
    QObject::connect(typed->field, &QObject::destroyed, places, [typed]() { typed->field = nullptr; });
    connectAll(putBack);
    bar->installEventFilter(new PlaceNames(bar));
    return bar;
}
}

#endif // PANEROPATHBAR_H
