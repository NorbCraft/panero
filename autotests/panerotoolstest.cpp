/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "Tools/panerotoolidentity.h"
#include "Tools/panerotools.h"

#include <QApplication>
#include <QLabel>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

class PaneroToolsTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QCoreApplication::addLibraryPath(QStringLiteral(PANERO_TEST_TOOL_DIR));
    }

    void availableWithoutLoading()
    {
        PaneroTools *tools = PaneroTools::self();
        QVERIFY(tools->available().contains(QStringLiteral("test")));
        // Player comes in a later phase; nothing is loaded before it is used
        QVERIFY(!tools->available().contains(QStringLiteral("player")));
        QVERIFY(tools->loaded().isEmpty());
    }

    void unknownAndMissing()
    {
        PaneroTools *tools = PaneroTools::self();
        QVERIFY(!tools->open(QStringLiteral("nonsense"), {}, QString(), QString()));
        QVERIFY(tools->lastError().contains(QStringLiteral("nonsense")));
        QVERIFY(!tools->open(QStringLiteral("player"), {}, QString(), QString()));
        QVERIFY(tools->lastError().contains(QStringLiteral("Panero Player")));
        QVERIFY(tools->loaded().isEmpty());
    }

    void builtinGetsAbsolutePaths()
    {
        QStringList got;
        QString gotPosition;
        PaneroTools::self()->setBuiltin(QStringLiteral("photos"), [&](const QStringList &paths, const QString &position, const QString &) {
            got = paths;
            gotPosition = position;
            return true;
        });
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("a b.jpg"));
        QVERIFY(PaneroTools::self()->open(QStringLiteral("photos"), {QUrl::fromLocalFile(file).toString(), file}, QStringLiteral("3"), QString()));
        QCOMPARE(got, QStringList({file, file}));
        QCOMPARE(gotPosition, QStringLiteral("3"));
        QVERIFY(PaneroTools::self()->available().contains(QStringLiteral("photos")));
        QVERIFY(PaneroTools::self()->loaded().isEmpty()); // a built-in tool is no plugin
    }

    void pluginLoadsOnFirstUse()
    {
        PaneroTools *tools = PaneroTools::self();
        QSignalSpy idle(tools, &PaneroTools::idle);
        QVERIFY(tools->isIdle());
        QVERIFY2(tools->open(QStringLiteral("test"), {QStringLiteral("/tmp/x.pdf")}, QStringLiteral("12"), QString()),
                 qPrintable(tools->lastError()));
        QCOMPARE(tools->loaded(), QStringList{QStringLiteral("test")});
        QVERIFY(!tools->isIdle());

        QWidget *window = nullptr;
        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (w->objectName() == QLatin1String("paneroTestTool") && w->isVisible())
                window = w;
        }
        QVERIFY(window);
        QCOMPARE(window->windowTitle(), QStringLiteral("Panero Test Tool — x.pdf"));
        auto *label = window->findChild<QLabel *>(QStringLiteral("paneroTestToolFiles"));
        QVERIFY(label && label->text().contains(QStringLiteral("position: 12")));
        // the identity was the tool's while the window was built, the program's afterwards
        QCOMPARE(PaneroToolIdentity::desktopId(QStringLiteral("test")), QStringLiteral(PANERO_APP_ID ".test"));

        // a second window does not load it again
        QVERIFY(tools->open(QStringLiteral("test"), {}, QString(), QString()));
        QCOMPARE(tools->loaded(), QStringList{QStringLiteral("test")});

        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (w->objectName() == QLatin1String("paneroTestTool"))
                w->close();
        }
        QTRY_COMPARE(idle.count(), 1);
        QVERIFY(tools->isIdle());
    }
};

QTEST_MAIN(PaneroToolsTest)
#include "panerotoolstest.moc"
