/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Packing (Phase 25A, the owner's bug): a cancelled or failed packing leaves nothing
// behind (no partial archive, no packer's temporary file, no work folder), an
// existing archive stays untouched until the new one is complete, and a finished
// packing puts the archive at its name. Runs zip and tar on temporary folders with
// a temporary settings file.

#include "Archive/krarchandler.h"
#include "krglobal.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <KConfig>
#include <KConfigGroup>
#include <KZip>

// the globals the Archive module uses (the application defines them in krglobal.cpp)
KConfig *KrGlobal::config = nullptr;
QWidget *KrGlobal::mainWindow = nullptr;

namespace
{
/// cancels as soon as the packer reports its first file
class Observer : public KrArcObserver
{
public:
    bool cancelOnProgress = false;
    bool cancelled = false;
    QString lastError;

    void processEvents() override { QCoreApplication::processEvents(QEventLoop::AllEvents, 20); }
    void subJobStarted(const QString &, qulonglong) override {}
    void subJobStopped() override {}
    bool wasCancelled() override { return cancelled; }
    void error(const QString &e) override { lastError = e; }
    void detailedError(const QString &e, const QString &details) override { lastError = e + QLatin1Char(' ') + details; }
    void incrementProgress(int) override
    {
        if (cancelOnProgress)
            cancelled = true;
    }
};

QByteArray hashOf(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256);
}

/// what the destination folder holds apart from the archive (leftovers)
QStringList leftovers(const QString &dir, const QString &archive)
{
    QStringList names = QDir(dir).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
    names.removeAll(archive);
    return names;
}
} // namespace

class PaneroPackTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(m_home.isValid());
        qputenv("HOME", m_home.path().toLocal8Bit());
        KrGlobal::config = new KConfig(m_home.filePath(QStringLiteral("panerorc")), KConfig::SimpleConfig);
        if (QStandardPaths::findExecutable(QStringLiteral("zip")).isEmpty() || QStandardPaths::findExecutable(QStringLiteral("tar")).isEmpty())
            QSKIP("zip and tar are needed");
        // sources: enough incompressible data for the packer to be cancelled while it runs
        QVERIFY(QDir().mkpath(m_src.filePath(QStringLiteral("data"))));
        for (int i = 0; i < 200; ++i) {
            QFile f(m_src.filePath(QStringLiteral("data/f%1.bin").arg(i, 3, 10, QLatin1Char('0'))));
            QVERIFY(f.open(QIODevice::WriteOnly));
            QByteArray block(256 * 1024, Qt::Uninitialized);
            QRandomGenerator::global()->fillRange(reinterpret_cast<quint32 *>(block.data()), block.size() / 4);
            f.write(block);
        }
        QFile small(m_src.filePath(QStringLiteral("new.txt")));
        QVERIFY(small.open(QIODevice::WriteOnly));
        small.write("new\n");
        QDir::setCurrent(m_src.path()); // pack() takes names relative to the current folder, as PackThread sets it
    }

    void cleanupTestCase()
    {
        delete KrGlobal::config;
        KrGlobal::config = nullptr;
    }

    void cancelledNewZipLeavesNothing()
    {
        QTemporaryDir out;
        const QString dest = out.filePath(QStringLiteral("pack.zip"));
        Observer observer;
        observer.cancelOnProgress = true;
        KrArcHandler handler(nullptr);
        QVERIFY(!handler.pack({QStringLiteral("data")}, QStringLiteral("zip"), dest, 200, {}, &observer));
        QVERIFY(observer.cancelled);
        QVERIFY2(!QFile::exists(dest), "the partial archive is removed");
        QCOMPARE(leftovers(out.path(), QStringLiteral("pack.zip")), QStringList());
    }

    void cancelledTarLeavesNothing()
    {
        QTemporaryDir out;
        const QString dest = out.filePath(QStringLiteral("pack.tar.gz"));
        Observer observer;
        observer.cancelOnProgress = true;
        KrArcHandler handler(nullptr);
        QVERIFY(!handler.pack({QStringLiteral("data")}, QStringLiteral("tar.gz"), dest, 200, {}, &observer));
        QVERIFY(!QFile::exists(dest));
        QCOMPARE(leftovers(out.path(), QStringLiteral("pack.tar.gz")), QStringList());
    }

    void finishedZipIsInPlace()
    {
        QTemporaryDir out;
        const QString dest = out.filePath(QStringLiteral("pack.zip"));
        Observer observer;
        KrArcHandler handler(nullptr);
        QVERIFY2(handler.pack({QStringLiteral("new.txt")}, QStringLiteral("zip"), dest, 1, {}, &observer), qPrintable(observer.lastError));
        QVERIFY(QFile::exists(dest));
        QCOMPARE(leftovers(out.path(), QStringLiteral("pack.zip")), QStringList());
        KZip zip(dest);
        QVERIFY(zip.open(QIODevice::ReadOnly));
        QVERIFY(zip.directory()->entry(QStringLiteral("new.txt")));
    }

    void existingZipUntouchedWhenCancelled()
    {
        QTemporaryDir out;
        const QString dest = out.filePath(QStringLiteral("pack.zip"));
        {
            Observer observer;
            KrArcHandler handler(nullptr);
            QVERIFY(handler.pack({QStringLiteral("new.txt")}, QStringLiteral("zip"), dest, 1, {}, &observer));
        }
        const QByteArray before = hashOf(dest);
        Observer observer;
        observer.cancelOnProgress = true;
        KrArcHandler handler(nullptr);
        QVERIFY(!handler.pack({QStringLiteral("data")}, QStringLiteral("zip"), dest, 200, {}, &observer));
        QCOMPARE(hashOf(dest), before);
        QCOMPARE(leftovers(out.path(), QStringLiteral("pack.zip")), QStringList());
    }

    void existingZipIsUpdated()
    {
        // zip adds to an existing archive (the overwrite question says so); that stays
        QTemporaryDir out;
        const QString dest = out.filePath(QStringLiteral("pack.zip"));
        KrArcHandler handler(nullptr);
        Observer first;
        QVERIFY(handler.pack({QStringLiteral("new.txt")}, QStringLiteral("zip"), dest, 1, {}, &first));
        Observer second;
        QVERIFY2(handler.pack({QStringLiteral("data/f000.bin")}, QStringLiteral("zip"), dest, 1, {}, &second), qPrintable(second.lastError));
        KZip zip(dest);
        QVERIFY(zip.open(QIODevice::ReadOnly));
        QVERIFY(zip.directory()->entry(QStringLiteral("new.txt")));
        QVERIFY(zip.directory()->entry(QStringLiteral("data")));
        QCOMPARE(leftovers(out.path(), QStringLiteral("pack.zip")), QStringList());
    }

private:
    QTemporaryDir m_home;
    QTemporaryDir m_src;
};

QTEST_GUILESS_MAIN(PaneroPackTest)
#include "paneropacktest.moc"
