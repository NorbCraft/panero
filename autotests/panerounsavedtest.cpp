/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ToolKit/panerounsaved.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class PaneroUnsavedTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_home;
    QString m_file;

    void write(const QByteArray &text)
    {
        QFile file(m_file);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text);
    }
    static QString kept() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/panero/unsaved"); }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        qputenv("XDG_DATA_HOME", m_home.path().toLocal8Bit());
        m_file = m_home.filePath(QStringLiteral("photo.jpg"));
    }

    void isOfferedAfterTheEnd()
    {
        write("one");
        const auto original = PaneroSafeWriter::snapshot(m_file);
        auto *work = new PaneroUnsaved(QStringLiteral("photos"), nullptr);
        QVERIFY(PaneroUnsaved::names().isEmpty());
        int turns = 1;
        work->keep(original, [&turns]() { return QJsonObject{{QStringLiteral("turns"), turns}}; });
        turns = 2; // the state is asked for when it is written
        QCOMPARE(PaneroUnsaved::names(), QStringList{QStringLiteral("photo.jpg")});
        QTRY_COMPARE(QDir(kept()).entryList({QStringLiteral("*.json")}).size(), 1);
        // the Panero that has it is still there
        QVERIFY(PaneroUnsaved::find(QStringLiteral("photos"), original).isEmpty());
        delete work;
        QVERIFY(PaneroUnsaved::names().isEmpty());
        QCOMPARE(PaneroUnsaved::find(QStringLiteral("photos"), original).value(QStringLiteral("turns")).toInt(), 2);
        QVERIFY(PaneroUnsaved::find(QStringLiteral("pdf-pages"), original).isEmpty());
        // not for the file as another program left it
        write("three");
        QVERIFY(PaneroUnsaved::find(QStringLiteral("photos"), PaneroSafeWriter::snapshot(m_file)).isEmpty());
    }

    void isGoneWhenSaved()
    {
        write("one");
        const auto original = PaneroSafeWriter::snapshot(m_file);
        PaneroUnsaved work(QStringLiteral("photos"), nullptr);
        work.keep(original, []() { return QJsonObject{{QStringLiteral("turns"), 1}}; });
        QTRY_COMPARE(QDir(kept()).entryList({QStringLiteral("*.json")}).size(), 1);
        work.clear();
        QCOMPARE(QDir(kept()).entryList(QDir::Files).size(), 0);
        QVERIFY(PaneroUnsaved::names().isEmpty());
        // cleared before it was written: nothing comes later
        work.keep(original, []() { return QJsonObject{{QStringLiteral("turns"), 1}}; });
        work.clear();
        QTest::qWait(1000);
        QCOMPARE(QDir(kept()).entryList(QDir::Files).size(), 0);
    }

    void onlyNamed()
    {
        // Panero Text keeps the text itself: the file is only named at the end of the session
        write("one");
        PaneroUnsaved work(QStringLiteral("text"), nullptr);
        work.keep(PaneroSafeWriter::snapshot(m_file));
        QCOMPARE(PaneroUnsaved::names(), QStringList{QStringLiteral("photo.jpg")});
        QTest::qWait(1000);
        QCOMPARE(QDir(kept()).entryList(QDir::Files).size(), 0);
    }
};

QTEST_GUILESS_MAIN(PaneroUnsavedTest)

#include "panerounsavedtest.moc"
