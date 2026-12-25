/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ToolKit/paneromodebar.h"
#include "../app/ToolKit/panerotoolchrome.h"
#include "../app/ToolKit/panerotoolheader.h"

#include <QApplication>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QStandardPaths>
#include <QTest>

/**
 * The tools' bars in narrow windows (review 10-4): every command can be reached at every
 * width, in the bar or in the menu of the "…" button; Save and Cancel stay in the bar.
 */
class PaneroBarTest : public QObject
{
    Q_OBJECT

private:
    static QIcon icon()
    {
        QPixmap pixmap(20, 20);
        pixmap.fill(Qt::red);
        return QIcon(pixmap);
    }
    /// Qt's own arrow for what does not fit: never here.
    static bool qtHides(QToolBar *bar)
    {
        const auto *arrow = bar->findChild<QWidget *>(QStringLiteral("qt_toolbar_ext_button"));
        return arrow && arrow->isVisible();
    }
    static bool inBar(QToolBar *bar, QWidget *widget)
    {
        return widget && widget->isVisible() && bar->rect().contains(QRect(widget->mapTo(bar, QPoint(0, 0)), widget->size()))
            && widget->width() >= widget->minimumSizeHint().width();
    }
    static QList<QAction *> menuOf(PaneroBar *bar)
    {
        QMenu *menu = bar->moreButton()->menu();
        QMetaObject::invokeMethod(menu, "aboutToShow");
        return menu->actions();
    }
    static void setWidth(QWidget *window, int width)
    {
        window->resize(width, 300);
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
        QCoreApplication::processEvents();
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QFile sheet(QString::fromUtf8(PANERO_SOURCE_DIR "/app/panero-modern.qss"));
        QVERIFY(sheet.open(QIODevice::ReadOnly));
        qApp->setStyleSheet(QString::fromUtf8(sheet.readAll()).replace(QLatin1String("@quiet"), QLatin1String("#666d76")));
    }

    /// A command its tool hides has no button and no entry in the menu, at any width.
    void hiddenCommandStaysAway()
    {
        QMainWindow window;
        window.setCentralWidget(new QWidget(&window));
        auto *header = new PaneroToolHeader(QStringLiteral("Test"), QStringLiteral("Test Hidden"), &window);
        QList<QAction *> commands;
        for (int i = 0; i < 12; ++i)
            commands << header->addCommand(QStringLiteral("view%1").arg(i), PaneroToolHeader::Group::View, icon(), QStringLiteral("View %1").arg(i));
        commands.at(2)->setVisible(false);
        commands.at(11)->setVisible(false);
        header->restoreCommands();
        window.addToolBar(header);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const auto check = [&](int width, const QList<int> &hidden) {
            setWidth(&window, width);
            const QList<QAction *> menu = menuOf(header);
            for (int i = 0; i < commands.size(); ++i) {
                const bool shown = inBar(header, header->widgetFor(commands.at(i))), listed = menu.contains(commands.at(i));
                if (hidden.contains(i) ? shown || listed : shown == listed) {
                    qWarning() << "width" << width << "command" << i << "in the bar" << shown << "in the menu" << listed;
                    return false;
                }
            }
            return width > 1000 ? header->overflowing().isEmpty() : !header->overflowing().isEmpty();
        };
        QVERIFY(check(1200, {2, 11}));
        QVERIFY(check(200, {2, 11}));
        // shown again, at both widths
        commands.at(2)->setVisible(true);
        commands.at(11)->setVisible(true);
        QVERIFY(check(200, {}));
        QVERIFY(check(1200, {}));
        commands.at(3)->setVisible(false);
        QVERIFY(check(1200, {3}));
        commands.at(3)->setVisible(true);
        QVERIFY(check(1200, {}));
        // hidden while it is in the menu
        QVERIFY(check(200, {}));
        commands.at(11)->setVisible(false);
        QVERIFY(check(200, {11}));
        QVERIFY(check(1200, {11}));
        commands.at(11)->setVisible(true);
        QVERIFY(check(1200, {}));
    }

    void header_data()
    {
        QTest::addColumn<int>("style");
        QTest::newRow("icons") << int(Qt::ToolButtonIconOnly);
        QTest::newRow("text beside icons") << int(Qt::ToolButtonTextBesideIcon);
        QTest::newRow("text under icons") << int(Qt::ToolButtonTextUnderIcon);
        QTest::newRow("text") << int(Qt::ToolButtonTextOnly);
    }
    void header()
    {
        QFETCH(int, style);
        QMainWindow window;
        window.setCentralWidget(new QWidget(&window));
        auto *header = new PaneroToolHeader(QStringLiteral("Test"), QStringLiteral("Test Header"), &window);
        header->setToolButtonStyle(Qt::ToolButtonStyle(style));
        using Group = PaneroToolHeader::Group;
        QList<QAction *> commands;
        const QStringList names{QStringLiteral("open"), QStringLiteral("previous"), QStringLiteral("next"), QStringLiteral("mark"),
                                QStringLiteral("trash")};
        for (const QString &name : names)
            commands << header->addCommand(name, name == QLatin1String("trash") ? Group::Act : Group::Navigate, icon(), QStringLiteral("Do ") + name);
        header->addSpaceCommand();
        auto *search = new QLineEdit(header);
        search->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        search->setMinimumWidth(110);
        search->setMaximumWidth(180);
        header->addWidgetCommand(QStringLiteral("search"), Group::View, icon(), QStringLiteral("Search"), search);
        auto *level = new PaneroHeaderButton(PaneroHeaderButton::Kind::Menu, header);
        level->setText(QStringLiteral("Fit Width"));
        level->setMenu(new QMenu(level));
        QAction *fit = level->menu()->addAction(QStringLiteral("Fit Page"));
        level->follow(header);
        auto *out = new QAction(icon(), QStringLiteral("Zoom Out"), &window), *in = new QAction(icon(), QStringLiteral("Zoom In"), &window);
        auto *zoom = new PaneroZoomGroup(out, level, in, header);
        header->addWidgetCommand(QStringLiteral("zoom"), Group::View, icon(), QStringLiteral("Zoom"), zoom);
        for (int i = 0; i < 6; ++i)
            commands << header->addCommand(QStringLiteral("view%1").arg(i), Group::View, icon(), QStringLiteral("View it in way %1").arg(i));
        auto *edit = new QAction(icon(), QStringLiteral("Edit"), &window);
        auto *editButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, header);
        editButton->setDefaultAction(edit);
        editButton->follow(header);
        header->addWidgetCommand(QStringLiteral("edit"), Group::Change, icon(), QStringLiteral("Edit"), editButton);
        auto *save = new QAction(icon(), QStringLiteral("Save"), &window);
        auto *saveButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, header);
        saveButton->setDefaultAction(save);
        saveButton->follow(header);
        header->addWidgetCommand(QStringLiteral("save"), Group::Output, icon(), QStringLiteral("Save"), saveButton);
        header->keep(saveButton);
        if (style != Qt::ToolButtonTextOnly) // the bar's last command: one that goes, or Save
            commands << header->addCommand(QStringLiteral("info"), Group::Details, icon(), QStringLiteral("Info"));
        header->setOverflowOrder({QStringLiteral("view3"), QStringLiteral("view1"), QStringLiteral("edit")});
        header->restoreCommands();
        window.addToolBar(header);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        setWidth(&window, 2600);
        QVERIFY(header->overflowing().isEmpty());
        QVERIFY(!header->moreButton()->isVisible());
        const int wideEdit = editButton->width();
        int most = 0;
        bool firstChecked = false;
        const int smallest = header->minimumSizeHint().width();
        QVERIFY2(smallest < 500, qPrintable(QString::number(smallest)));
        for (int width = 2600; width >= smallest; width -= width > 1500 ? 41 : 7) {
            setWidth(&window, width);
            const QByteArray at = "at " + QByteArray::number(width) + ": " + header->overflowing().join(QLatin1Char(',')).toUtf8();
            QVERIFY2(!qtHides(header), at);
            const QStringList gone = header->overflowing();
            QCOMPARE(header->moreButton()->isVisible(), !gone.isEmpty());
            const QList<QAction *> menu = menuOf(header);
            for (QAction *command : qAsConst(commands)) {
                const bool shown = inBar(header, header->widgetFor(command));
                QVERIFY2(shown != gone.contains(command->objectName()), (at + " " + command->objectName().toUtf8()));
                QCOMPARE(menu.contains(command), !shown);
                QVERIFY(command->isVisible()); // its key works
            }
            QVERIFY2(inBar(header, search), at);
            QVERIFY2(inBar(header, saveButton), at);
            QCOMPARE(inBar(header, editButton), !menu.contains(edit));
            QCOMPARE(inBar(header, zoom), !gone.contains(QStringLiteral("zoom")));
            if (gone.contains(QStringLiteral("zoom"))) {
                QMenu *levels = nullptr;
                for (QAction *entry : menu)
                    levels = entry->menu() ? entry->menu() : levels;
                QVERIFY(levels && levels->actions().contains(in) && levels->actions().contains(out) && levels->actions().contains(fit));
            }
            if (!gone.isEmpty() && !firstChecked) {
                QVERIFY(gone.contains(QStringLiteral("view3")) && gone.size() <= 3); // the order asked for
                // names first: with one command gone the accent button has no name any more
                if (style == Qt::ToolButtonIconOnly || style == Qt::ToolButtonTextBesideIcon)
                    QVERIFY(editButton->toolButtonStyle() == Qt::ToolButtonIconOnly);
                firstChecked = true;
            }
            most = qMax(most, gone.size());
        }
        QVERIFY(firstChecked);
        QVERIFY(most >= commands.size());
        setWidth(&window, 2600);
        QVERIFY(header->overflowing().isEmpty());
        QCOMPARE(editButton->width(), wideEdit);
        QVERIFY(!header->moreButton()->isVisible());
    }

    void modeBar()
    {
        QMainWindow window;
        window.setCentralWidget(new QWidget(&window));
        auto *bar = new PaneroModeBar(QStringLiteral("Pages"), QStringLiteral("testBar"), &window);
        QList<QAction *> commands;
        QList<QToolButton *> buttons;
        for (int i = 0; i < 7; ++i) {
            commands << new QAction(icon(), QStringLiteral("Seitenbefehl %1").arg(i), &window);
            buttons << bar->addButton(commands.last(), Qt::ToolButtonTextBesideIcon);
            if (i == 1)
                bar->addStretch();
        }
        bar->addGap();
        QLabel *title = bar->addTitle();
        title->setText(QStringLiteral("A long title with the name of the file that is open in this window"));
        bar->addStretch();
        QToolButton *cancel = bar->addFixed(new QAction(icon(), QStringLiteral("Abbrechen"), &window));
        PaneroHeaderButton *save = bar->addPrimary(new QAction(icon(), QStringLiteral("Speichern"), &window));
        bar->show();
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        bool named = false, icons = false, menued = false;
        for (int width = 2200; width >= bar->minimumSizeHint().width(); width -= 9) {
            setWidth(&window, width);
            const QByteArray at = "at " + QByteArray::number(width);
            QVERIFY2(!qtHides(bar), at);
            QVERIFY2(inBar(bar, cancel) && inBar(bar, save) && inBar(bar, title), at);
            QCOMPARE(cancel->toolButtonStyle(), Qt::ToolButtonTextBesideIcon);
            QCOMPARE(save->toolButtonStyle(), Qt::ToolButtonTextOnly);
            const bool narrow = buttons.first()->toolButtonStyle() == Qt::ToolButtonIconOnly;
            const QList<QAction *> menu = menuOf(bar);
            for (int i = 0; i < buttons.size(); ++i) {
                QVERIFY2(inBar(bar, buttons.at(i)) != menu.contains(commands.at(i)), at);
                QCOMPARE(buttons.at(i)->toolButtonStyle() == Qt::ToolButtonIconOnly, narrow);
            }
            QVERIFY(narrow || menu.isEmpty()); // the names go before a command goes
            named = named || !narrow;
            icons = icons || (narrow && menu.isEmpty());
            menued = menued || !menu.isEmpty();
        }
        QVERIFY(named && icons && menued);
    }
};

QTEST_MAIN(PaneroBarTest)
#include "panerobartest.moc"
