/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Dragged, copied and attached files reach the document portal (D-022) in groups the bus
// takes (review 4-1). With the desktop's own portal when the session bus has one, else
// with a stand-in in this process (dbus-run-session, CI).

#include "panerodocumentportal.h"
#include "paneroportaldrag.h"

#include <memory>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QDBusVirtualObject>
#include <QFileInfo>
#include <QMimeData>
#include <QMutex>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

namespace
{
const QString Service = QStringLiteral("org.freedesktop.portal.Documents");
const QString Path = QStringLiteral("/org/freedesktop/portal/documents");
const QString Transfer = QStringLiteral("org.freedesktop.portal.FileTransfer");

QString pathOf(const QDBusUnixFileDescriptor &fd)
{
    return QFileInfo(QStringLiteral("/proc/self/fd/%1").arg(fd.fileDescriptor())).symLinkTarget();
}
}

/// StartTransfer, AddFiles, RetrieveFiles and AddFull as the portal answers them.
class FakePortal : public QObject
{
    Q_OBJECT
public:
    QStringList files;
    int calls = 0;

public Q_SLOTS:
    void handle(const QDBusMessage &message)
    {
        const QVariantList in = message.arguments();
        QVariantList out;
        if (message.member() == QLatin1String("StartTransfer")) {
            files.clear();
            out << QStringLiteral("key1");
        } else if (message.member() == QLatin1String("AddFiles")) {
            ++calls;
            for (const QDBusUnixFileDescriptor &fd : qdbus_cast<QList<QDBusUnixFileDescriptor>>(in.at(1)))
                files << pathOf(fd);
        } else if (message.member() == QLatin1String("RetrieveFiles")) {
            out << files;
        } else if (message.member() == QLatin1String("AddFull")) {
            ++calls;
            QStringList ids;
            for (const QDBusUnixFileDescriptor &fd : qdbus_cast<QList<QDBusUnixFileDescriptor>>(in.at(0))) {
                files << pathOf(fd);
                ids << QStringLiteral("id%1").arg(files.size());
            }
            out << ids << QVariantMap{{QStringLiteral("mountpoint"), QByteArray("/run/doc", 9)}};
        }
        bus->send(message.createReply(out));
    }

public:
    QDBusConnection *bus = nullptr;
};

/// Everything that is sent to the portal's path, whatever its interface.
class FakeObject : public QDBusVirtualObject
{
    Q_OBJECT
public:
    explicit FakeObject(FakePortal *portal)
        : m_portal(portal)
    {
    }
    QString introspect(const QString &) const override
    {
        return QString();
    }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &) override
    {
        m_portal->handle(message);
        return true;
    }

private:
    FakePortal *m_portal;
};

class PaneroPortalDragTest : public QObject
{
    Q_OBJECT
private:
    QTemporaryDir m_dir;
    QThread m_thread;
    std::unique_ptr<FakePortal> m_fake;
    std::unique_ptr<FakeObject> m_object;
    std::unique_ptr<QDBusConnection> m_bus;

    QStringList makeFiles(int count)
    {
        QStringList files;
        for (int i = 0; i < count; ++i) {
            files << m_dir.filePath(QStringLiteral("photo %1.jpg").arg(i, 3, 10, QLatin1Char('0')));
            QFile f(files.last());
            if (!f.open(QIODevice::WriteOnly) || f.write("x") != 1)
                return {};
        }
        return files;
    }

private Q_SLOTS:
    void initTestCase()
    {
#ifdef Q_OS_WIN
        QSKIP("no portal on Windows");
#else
        if (!QDBusConnection::sessionBus().isConnected())
            QSKIP("no session bus");
        if (QDBusConnection::sessionBus().interface()->isServiceRegistered(Service))
            return;
        qDBusRegisterMetaType<QList<QDBusUnixFileDescriptor>>();
        m_bus.reset(new QDBusConnection(QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("fake"))));
        m_fake.reset(new FakePortal);
        m_fake->bus = m_bus.get();
        m_object.reset(new FakeObject(m_fake.get()));
        m_object->moveToThread(&m_thread); // answers while this thread waits
        m_thread.start();
        QVERIFY(m_bus->registerVirtualObject(Path, m_object.get()));
        QVERIFY(m_bus->registerService(Service));
#endif
    }

    void cleanupTestCase()
    {
        m_thread.quit();
        m_thread.wait();
    }

    void localFilesGetAPortalKey_data()
    {
        QTest::addColumn<int>("count");
        QTest::newRow("one") << 1;
        QTest::newRow("as many as one message takes") << 16;
        QTest::newRow("one more") << 17;
        QTest::newRow("many") << 300;
    }

    void localFilesGetAPortalKey()
    {
        QFETCH(int, count);
        const QStringList files = makeFiles(count);
        QCOMPARE(files.size(), count);
        QList<QUrl> urls;
        for (const QString &file : files)
            urls << QUrl::fromLocalFile(file);
        urls << QUrl(QStringLiteral("sftp://host/remote.txt"));
        std::unique_ptr<QMimeData> mime(PaneroPortalDrag::createMimeData(urls));
        QVERIFY(mime->hasFormat(QString::fromLatin1(PaneroPortalDrag::MimeType)));
        QCOMPARE(mime->urls().size(), count + 1);
        // asking for the key waits until the files are registered (D-048)
        const QString key = QString::fromUtf8(mime->data(QString::fromLatin1(PaneroPortalDrag::MimeType)));
        QVERIFY(!key.isEmpty());
        QVERIFY2(QDBusConnection::sessionBus().isConnected(), "the bus threw Panero out");
        // an unsandboxed receiver gets the original paths back, also on a second read
        // (Mozilla applications read more than once per drop)
        for (int read = 0; read < 2; ++read) {
            QDBusMessage get = QDBusMessage::createMethodCall(Service, Path, Transfer, QStringLiteral("RetrieveFiles"));
            get << key << QVariantMap();
            const QDBusReply<QStringList> got = QDBusConnection::sessionBus().call(get);
            QVERIFY2(got.isValid(), qPrintable(QStringLiteral("read %1: ").arg(read + 1) + got.error().message()));
            QStringList names;
            for (const QString &f : got.value())
                names << QFileInfo(f).fileName();
            names.sort();
            QStringList expected;
            for (const QString &f : files)
                expected << QFileInfo(f).fileName();
            QCOMPARE(names, expected);
        }
        // the transfer ends when Panero quits (or a minute after the data is gone)
        PaneroDocumentPortal::stopTransfer(key);
    }

    void attachmentsForAFlatpak()
    {
        if (!m_fake)
            QSKIP("not with the desktop's own portal: it would keep the entries");
        const QStringList files = makeFiles(40);
        m_fake->files.clear();
        m_fake->calls = 0;
        const QStringList seen = PaneroDocumentPortal::forFlatpak(QStringLiteral("org.example.Mail"), files);
        QVERIFY(QDBusConnection::sessionBus().isConnected());
        QCOMPARE(m_fake->calls, 3);
        QCOMPARE(m_fake->files, files);
        QCOMPARE(seen.size(), 40);
        QCOMPARE(seen.first(), QStringLiteral("/run/doc/id1/photo 000.jpg"));
        QCOMPARE(seen.last(), QStringLiteral("/run/doc/id40/photo 039.jpg"));
    }

    void nothingForRemoteOnly()
    {
        std::unique_ptr<QMimeData> mime(PaneroPortalDrag::createMimeData({QUrl(QStringLiteral("sftp://host/x"))}));
        QVERIFY(!mime->hasFormat(QString::fromLatin1(PaneroPortalDrag::MimeType)));
        QVERIFY(!mime->formats().contains(QString::fromLatin1(PaneroPortalDrag::MimeType)));
        QCOMPARE(mime->urls().size(), 1);
    }
};

QTEST_GUILESS_MAIN(PaneroPortalDragTest)
#include "paneroportaldragtest.moc"
