/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ToolKit/panerosafewriter.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTest>

#ifdef Q_OS_LINUX
#include <sys/xattr.h>
#endif

class PaneroSafeWriterTest : public QObject
{
    Q_OBJECT

private:
    static void write(const QString &path, const QByteArray &content)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(content);
    }

    static QByteArray read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    static QStringList hidden(const QString &folder)
    {
        return QDir(folder).entryList({QStringLiteral(".panero-*")}, QDir::Files | QDir::Hidden);
    }

private Q_SLOTS:
    void replacesInOneStep()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("doc.pdf"));
        write(path, "old");
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup);
#ifdef Q_OS_LINUX
        const bool tagged = ::setxattr(QFile::encodeName(path).constData(), "user.panero.test", "5", 1, 0) == 0;
#endif
        const auto original = PaneroSafeWriter::snapshot(path);
        QVERIFY(!PaneroSafeWriter::changed(original));
        auto staged = PaneroSafeWriter::stage(dir.path());
        QVERIFY(staged->open());
        staged->write("new content");
        const auto done = PaneroSafeWriter::commit(*staged, original);
        QCOMPARE(int(done.outcome), int(PaneroSafeWriter::Outcome::Done));
        staged.reset();
        QCOMPARE(read(path), QByteArray("new content"));
        QCOMPARE(QFile::permissions(path) & (QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther),
                 QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup);
        QVERIFY(hidden(dir.path()).isEmpty());
#ifdef Q_OS_LINUX
        if (tagged) {
            char value[4] = {};
            QCOMPARE(int(::getxattr(QFile::encodeName(path).constData(), "user.panero.test", value, sizeof value)), 1);
            QCOMPARE(value[0], '5');
        }
#endif
    }

    void refusesAChangedOriginal()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("doc.pdf"));
        write(path, "old");
        const auto original = PaneroSafeWriter::snapshot(path);
        write(path, "changed by another program");
        QVERIFY(PaneroSafeWriter::changed(original));
        auto staged = PaneroSafeWriter::stage(dir.path());
        QVERIFY(staged->open());
        staged->write("new");
        QCOMPARE(int(PaneroSafeWriter::commit(*staged, original).outcome), int(PaneroSafeWriter::Outcome::Changed));
        staged.reset();
        QCOMPARE(read(path), QByteArray("changed by another program"));
        QVERIFY(hidden(dir.path()).isEmpty());
    }

    void aMissingOriginalIsChanged()
    {
        QTemporaryDir dir;
        const auto original = PaneroSafeWriter::snapshot(dir.filePath(QStringLiteral("missing.pdf")));
        QVERIFY(original.path.isEmpty());
        QVERIFY(PaneroSafeWriter::changed(original));
    }

    void anAbandonedStageLeavesNothing()
    {
        QTemporaryDir dir;
        {
            auto staged = PaneroSafeWriter::stage(dir.path(), QStringLiteral(".panero-pdf."));
            QVERIFY(staged->open());
            staged->write("half");
            // Qt makes the file unnamed (O_TMPFILE) until its name is asked for.
            QVERIFY(staged->fileName().startsWith(dir.filePath(QStringLiteral(".panero-pdf."))));
            QCOMPARE(hidden(dir.path()).size(), 1);
        }
        QVERIFY(hidden(dir.path()).isEmpty());
    }
};

QTEST_GUILESS_MAIN(PaneroSafeWriterTest)

#include "panerosafewritertest.moc"
