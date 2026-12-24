/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPATHBAR_H
#define PANEROPATHBAR_H

#include <KFilePlacesModel>
#include <KUrlComboBox>
#include <KUrlNavigator>

#include <QLineEdit>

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
    return bar;
}
}

#endif // PANEROPATHBAR_H
