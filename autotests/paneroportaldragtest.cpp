/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Dragged files are registered with the document portal (D-022). Needs a
// session bus with xdg-document-portal; skipped without one (CI).

#include "paneroportaldrag.h"

#include <memory>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QFileInfo>
#include <QMimeData>
#include <QTemporaryDir>
#include <QTest>

class PaneroPortalDragTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void localFilesGetAPortalKey()
    {
#ifdef Q_OS_WIN
        QSKIP("no portal on Windows");
#else
        if (!QDBusConnection::sessionBus().isConnected()
            || !QDBusConnection::sessionBus().interface()->isServiceRegistered(QStringLiteral("org.freedesktop.portal.Documents")))
            QSKIP("no document portal on this session bus");
        QTemporaryDir dir;
        const QString a = dir.filePath(QStringLiteral("scan one.pdf"));
        const QString b = dir.filePath(QStringLiteral("notes.txt"));
        for (const QString &p : {a, b}) {
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
        }
        std::unique_ptr<QMimeData> mime(PaneroPortalDrag::createMimeData(
            {QUrl::fromLocalFile(a), QUrl::fromLocalFile(b), QUrl(QStringLiteral("sftp://host/remote.txt"))}));
        QVERIFY(mime->hasFormat(QString::fromLatin1(PaneroPortalDrag::MimeType)));
        QCOMPARE(mime->urls().size(), 3);
        // asking for the key waits until the files are registered (D-048)
        const QString key = QString::fromUtf8(mime->data(QString::fromLatin1(PaneroPortalDrag::MimeType)));
        QVERIFY(!key.isEmpty());
        // an unsandboxed receiver gets the original paths back, also on a second read
        // (Mozilla applications read more than once per drop)
        for (int read = 0; read < 2; ++read) {
            QDBusMessage get = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Documents"),
                                                              QStringLiteral("/org/freedesktop/portal/documents"),
                                                              QStringLiteral("org.freedesktop.portal.FileTransfer"),
                                                              QStringLiteral("RetrieveFiles"));
            get << key << QVariantMap();
            const QDBusReply<QStringList> files = QDBusConnection::sessionBus().call(get);
            QVERIFY2(files.isValid(), qPrintable(QStringLiteral("read %1: ").arg(read + 1) + files.error().message()));
            QStringList got;
            for (const QString &f : files.value())
                got << QFileInfo(f).fileName();
            got.sort();
            QCOMPARE(got, (QStringList{QStringLiteral("notes.txt"), QStringLiteral("scan one.pdf")}));
        }
        // the transfer ends when Panero quits (or a minute after the data is gone)
        QDBusMessage stop = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Documents"),
                                                          QStringLiteral("/org/freedesktop/portal/documents"),
                                                          QStringLiteral("org.freedesktop.portal.FileTransfer"),
                                                          QStringLiteral("StopTransfer"));
        stop << key;
        QDBusConnection::sessionBus().call(stop);
#endif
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
