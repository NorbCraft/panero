/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Installing a missing program through PackageKit (review 4-13): the window stays alive while
// the service starts, and the package for this computer is taken. PackageKit is a stand-in on
// a bus of the test's own; nothing is installed.

#include "../app/paneropackageinstaller.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QProcess>
#include <QScopeGuard>
#include <QSysInfo>
#include <QTest>
#include <QThread>
#include <QTimer>

class Transaction : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.PackageKit.Transaction")
    Q_PROPERTY(uint Percentage READ percentage)
public:
    uint percentage() const { return 50; }
    QStringList installed;
public Q_SLOTS:
    Q_SCRIPTABLE void SetHints(const QStringList &) { QThread::msleep(300); }
    Q_SCRIPTABLE void Resolve(qulonglong, const QStringList &names)
    {
        QThread::msleep(400);
        const QString cpu = QSysInfo::currentCpuArchitecture();
        const QString arch = cpu == QLatin1String("x86_64") ? QStringLiteral("amd64") : cpu;
        tell(QStringLiteral("Package"), {2u, QString(names.first() + QStringLiteral(";1.0;s390x;test")), QString()});
        tell(QStringLiteral("Package"), {2u, QString(names.first() + QStringLiteral(";1.0;") + arch + QStringLiteral(";test")), QString()});
        tell(QStringLiteral("Finished"), {1u, 10u}); // before the call is answered
        QThread::msleep(100);
    }
    Q_SCRIPTABLE void InstallPackages(qulonglong, const QStringList &ids)
    {
        installed = ids;
        QTimer::singleShot(900, this, [this]() { tell(QStringLiteral("Finished"), {1u, 900u}); });
    }

private:
    static void tell(const QString &signal, const QVariantList &arguments)
    {
        QDBusMessage message = QDBusMessage::createSignal(QStringLiteral("/transaction"), QStringLiteral("org.freedesktop.PackageKit.Transaction"), signal);
        message.setArguments(arguments);
        QDBusConnection(QStringLiteral("packagekit")).send(message);
    }
};

class Service : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.PackageKit")
public Q_SLOTS:
    Q_SCRIPTABLE QDBusObjectPath CreateTransaction()
    {
        QThread::msleep(700); // it is just being started
        return QDBusObjectPath(QStringLiteral("/transaction"));
    }
};

class PaneroPackageInstallerTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        m_bus.start(QStringLiteral("dbus-daemon"), {QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--print-address=1")});
        if (!m_bus.waitForStarted() || !m_bus.waitForReadyRead())
            QSKIP("dbus-daemon is not there");
        m_address = QString::fromUtf8(m_bus.readLine()).trimmed();
        qputenv("DBUS_SYSTEM_BUS_ADDRESS", m_address.toUtf8());
    }
    void cleanupTestCase()
    {
        m_bus.terminate();
        m_bus.waitForFinished();
    }

    void architectures()
    {
        QVERIFY(PaneroPackageInstaller::fits(QStringLiteral("amd64"), QStringLiteral("x86_64")));
        QVERIFY(PaneroPackageInstaller::fits(QStringLiteral("all"), QStringLiteral("arm64")));
        QVERIFY(PaneroPackageInstaller::fits(QStringLiteral("arm64"), QStringLiteral("arm64")));
        QVERIFY(PaneroPackageInstaller::fits(QStringLiteral("aarch64"), QStringLiteral("arm64")));
        QVERIFY(!PaneroPackageInstaller::fits(QStringLiteral("amd64"), QStringLiteral("arm64")));
        QVERIFY(!PaneroPackageInstaller::fits(QStringLiteral("i386"), QStringLiteral("x86_64")));
    }

    void installsWhileTheWindowLives()
    {
        QThread thread;
        const auto end = qScopeGuard([&thread]() { // also when a check failed
            thread.quit();
            thread.wait(5000);
        });
        thread.start();
        auto *service = new Service;
        auto *transaction = new Transaction;
        service->moveToThread(&thread);
        transaction->moveToThread(&thread);
        QDBusConnection fake = QDBusConnection::connectToBus(m_address, QStringLiteral("packagekit"));
        QVERIFY(fake.registerObject(QStringLiteral("/org/freedesktop/PackageKit"), service, QDBusConnection::ExportScriptableSlots));
        QVERIFY(fake.registerObject(QStringLiteral("/transaction"), transaction,
                                    QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportAllProperties));
        QVERIFY(fake.registerService(QStringLiteral("org.freedesktop.PackageKit")));

        // the longest time the window's thread did nothing
        qint64 longest = 0;
        QElapsedTimer last;
        last.start();
        QTimer pulse;
        connect(&pulse, &QTimer::timeout, this, [&longest, &last]() { longest = qMax(longest, last.restart()); });
        pulse.start(20);
        QString error;
        const auto result = PaneroPackageInstaller::install(nullptr, QStringLiteral("kdiff3"), QStringLiteral("KDiff3"), &error);
        longest = qMax(longest, last.elapsed());
        QCOMPARE(int(result), int(PaneroPackageInstaller::Result::Installed));
        QCOMPARE(transaction->installed.size(), 1);
        QVERIFY(PaneroPackageInstaller::fits(transaction->installed.first().section(QLatin1Char(';'), 2, 2), QSysInfo::currentCpuArchitecture()));
        // PackageKit needs 700 ms to answer; the rest is room for a busy computer and the sanitizers
        QVERIFY2(longest < 500, qPrintable(QString::number(longest)));
        QDBusConnection::disconnectFromBus(QStringLiteral("packagekit"));
        connect(&thread, &QThread::finished, service, &QObject::deleteLater);
        connect(&thread, &QThread::finished, transaction, &QObject::deleteLater);
        thread.quit();
        QVERIFY(thread.wait(5000));
    }

private:
    QProcess m_bus;
    QString m_address;
};

QTEST_MAIN(PaneroPackageInstallerTest)
#include "paneropackageinstallertest.moc"
