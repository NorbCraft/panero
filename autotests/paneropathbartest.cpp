/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ToolKit/paneropathbar.h"

#include <QStandardPaths>
#include <QTest>

class PaneroPathBarTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    /// A drive is plugged in, a cloud drive connects: the places change while a path is typed.
    void typingStays()
    {
        QWidget window;
        KUrlNavigator *bar = PaneroPathBar::create(&window);
        bar->setLocationUrl(QUrl::fromLocalFile(QDir::rootPath()));
        bar->resize(600, 30);
        window.resize(600, 60);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.activateWindow();
        bar->setUrlEditable(true);
        QLineEdit *field = bar->editor()->lineEdit();
        field->setFocus();
        QTRY_VERIFY(field->hasFocus());
        field->selectAll();
        QTest::keyClicks(field, QStringLiteral("/home/som"));
        field->setCursorPosition(5);
        auto *places = window.findChild<KFilePlacesModel *>();
        QVERIFY(places);
        const int before = places->rowCount();
        places->addPlace(QStringLiteral("Drive"), QUrl::fromLocalFile(QDir::tempPath()));
        QTRY_COMPARE(places->rowCount(), before + 1);
        QCOMPARE(field->text(), QStringLiteral("/home/som"));
        QCOMPARE(field->cursorPosition(), 5);
        places->removePlace(places->closestItem(QUrl::fromLocalFile(QDir::tempPath())));
        QTRY_COMPARE(places->rowCount(), before);
        QCOMPARE(field->text(), QStringLiteral("/home/som"));
        // not typing: the path follows as before
        bar->setUrlEditable(false);
        bar->setLocationUrl(QUrl::fromLocalFile(QDir::tempPath()));
        QCOMPARE(bar->locationUrl().toLocalFile(), QDir::tempPath());
    }
};

QTEST_MAIN(PaneroPathBarTest)

#include "paneropathbartest.moc"
