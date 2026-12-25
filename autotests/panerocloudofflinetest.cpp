/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Folders kept on this device, and files on their way to a drive: what must never get
// lost (review of 0.12.0~dev.2, area 2). Runs the bundled rclone against a WebDAV server
// (the same rclone) on this computer.
// Skipped unless run through dev/scripts/cloud-security-test.sh --test=panerocloudofflinetest
// (private D-Bus session and keyring, temporary HOME).

#include "Dialogs/paneropopup.h"
#include "panerocloud.h"
#include "panerocloudutils.h"
#include "panerooffline.h"
#include "panerorclone.h"
#include "panerouploads.h"

#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <KConfigCore/KConfigGroup>
#include <KConfigCore/KSharedConfig>

#include <csignal>
#include <fcntl.h>
#include <unistd.h>

namespace
{
bool put(const QString &path, const QByteArray &text)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(text) == text.size();
}

QByteArray get(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<missing>");
}

/// "a.txt sub/b.txt", without Panero's own hidden files
QString tree(const QString &dir)
{
    QStringList files;
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext())
        files << QDir(dir).relativeFilePath(it.next());
    files.sort();
    return files.join(QLatin1Char(' '));
}

/// Answers Panero's pop-ups while a call waits for them: the button with this text, or Esc.
class Answers : public QObject
{
public:
    explicit Answers(const QStringList &answers)
        : m_answers(answers)
    {
        connect(&m_timer, &QTimer::timeout, this, [this]() {
            for (QWidget *top : QApplication::topLevelWidgets()) {
                auto *popup = qobject_cast<PaneroPopup *>(top);
                if (popup && popup->isVisible())
                    return answer(popup);
            }
        });
        m_timer.start(150);
    }
    QStringList seen; ///< "heading | Cancel | Delete Them | Keep Them*" (* the default)

private:
    void answer(PaneroPopup *popup)
    {
        QStringList parts{popup->windowTitle()};
        for (const QLabel *label : popup->findChildren<QLabel *>()) {
            if (!label->text().isEmpty()) {
                parts[0] = label->text();
                break;
            }
        }
        QPushButton *chosen = nullptr;
        const QString want = m_answers.value(seen.count(), QStringLiteral("Esc"));
        for (QPushButton *button : popup->findChildren<QPushButton *>()) {
            const QString text = button->text().remove(QLatin1Char('&')); // an accelerator
            if (!button->isVisible())
                continue;
            parts << text + (button->isDefault() ? QStringLiteral("*") : QString());
            if (text == want)
                chosen = button;
        }
        seen << parts.join(QStringLiteral(" | "));
        if (chosen)
            chosen->click();
        else
            QTest::keyClick(popup, Qt::Key_Escape);
    }
    QStringList m_answers;
    QTimer m_timer;
};
}

class PaneroCloudOfflineTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void cleanupTestCase();

    void editWhileSynchronising();
    void serverWithoutTimes();
    void manyDeleted();
    void allDeleted();
    void allDeletedInTheCloud();
    void folderGoneInTheCloud();
    void lostConnection();
    void repairKeepsBoth();
    void stopFirstDownload();
    void quitDuringFirstDownload();
    void linksGoToTheTrash();
    void conflictKeepsTheName();
    void emptyFolder();
    void freeUpWhileOpen();
    void uploadsAtTheEnd();
    void signOutWithoutConnection();
    void driveDropsOut();

private:
    QString root() const { return m_tmp.path(); }
    QString cloud() const { return root() + QStringLiteral("/srv"); }
    QString trash() const { return root() + QStringLiteral("/data/Trash/files"); }
    void serve(const char *limit = nullptr);
    void stopServer();
    /// a new sign-in; "owncloud" servers have times, "other" ones do not
    QString signIn(const char *vendor = "owncloud");
    QString connectDrive(const QString &remote);
    void waitIdle(const QString &remote, int ms = 40000);
    /// keeps Docs of a new sign-in; its first synchronisation went well
    void keep();
    void sync();
    PaneroOffline::PinStatus status() const { return PaneroOffline::instance()->status(m_remote, QStringLiteral("Docs")); }

    QTemporaryDir m_tmp;
    QProcess m_server;
    quint16 m_port = 0;
    int m_signIns = 0;
    QString m_remote;
    QString m_copy; ///< the kept folder on this device
};

void PaneroCloudOfflineTest::initTestCase()
{
    if (qgetenv("PANERO_TEST_PRIVATE_KEYRING") != "1")
        QSKIP("run through dev/scripts/cloud-security-test.sh --test=panerocloudofflinetest");
    QVERIFY(m_tmp.isValid());
    for (const char *d : {"home", "config", "cache", "data", "run", "srv"})
        QDir().mkpath(root() + QLatin1Char('/') + QLatin1String(d));
    QFile::setPermissions(root() + QStringLiteral("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("HOME", QFile::encodeName(root() + QStringLiteral("/home")));
    qputenv("XDG_CONFIG_HOME", QFile::encodeName(root() + QStringLiteral("/config")));
    qputenv("XDG_CACHE_HOME", QFile::encodeName(root() + QStringLiteral("/cache")));
    qputenv("XDG_DATA_HOME", QFile::encodeName(root() + QStringLiteral("/data")));
    qputenv("XDG_RUNTIME_DIR", QFile::encodeName(root() + QStringLiteral("/run")));
    const auto config = KSharedConfig::openConfig(root() + QStringLiteral("/config/panerorc"));
    PaneroCloud::instance()->setConfig(config);
    PaneroOffline::instance()->setConfig(config);
    QTcpServer free;
    QVERIFY(free.listen(QHostAddress::LocalHost, 0));
    m_port = free.serverPort();
}

void PaneroCloudOfflineTest::init()
{
    QDir().mkpath(cloud());
}

void PaneroCloudOfflineTest::cleanup()
{
    PaneroOffline::instance()->shutdown();
    PaneroCloud::instance()->setUploadWait(0);
    PaneroCloud::instance()->unmountAll();
    PaneroCloud::instance()->setUploadWait(10000);
    stopServer();
    QDir(cloud()).removeRecursively();
    QDir(root() + QStringLiteral("/data/Trash")).removeRecursively();
}

void PaneroCloudOfflineTest::cleanupTestCase()
{
    // Panero leaves it read-only: the temporary folder could not be removed
    QFile::setPermissions(PaneroCloudUtils::mountBaseDir(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

void PaneroCloudOfflineTest::serve(const char *limit)
{
    QStringList args{QStringLiteral("--config"), QStringLiteral("/dev/null"), QStringLiteral("serve"), QStringLiteral("webdav"), cloud(),
                     QStringLiteral("--addr"), QStringLiteral("127.0.0.1:%1").arg(m_port), QStringLiteral("--dir-cache-time"), QStringLiteral("0s")};
    if (limit)
        args << QStringLiteral("--bwlimit") << QString::fromLatin1(limit);
    m_server.start(QCoreApplication::applicationDirPath() + QStringLiteral("/panero-rclone"), args);
    QVERIFY(m_server.waitForStarted());
    QTRY_VERIFY_WITH_TIMEOUT(([this]() {
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, m_port);
        return socket.waitForConnected(200);
    })(), 10000);
}

void PaneroCloudOfflineTest::stopServer()
{
    if (m_server.state() == QProcess::NotRunning)
        return;
    m_server.kill();
    m_server.waitForFinished(3000);
}

QString PaneroCloudOfflineTest::signIn(const char *vendor)
{
    m_remote = QStringLiteral("drive%1").arg(++m_signIns);
    PaneroRclone::run({QStringLiteral("config"), QStringLiteral("create"), m_remote, QStringLiteral("webdav"),
                       QStringLiteral("url=http://127.0.0.1:%1").arg(m_port), QStringLiteral("vendor=") + QLatin1String(vendor)});
    PaneroCloud::instance()->refreshNow();
    m_copy = PaneroOffline::mirrorPath(m_remote, QStringLiteral("Docs"));
    return m_remote;
}

QString PaneroCloudOfflineTest::connectDrive(const QString &remote)
{
    auto *drives = PaneroCloud::instance();
    const QString id = QLatin1String("rclone:") + remote;
    QSignalSpy mounted(drives, &PaneroCloud::mounted), failed(drives, &PaneroCloud::mountFailed);
    drives->mount(drives->entry(id));
    QElapsedTimer time;
    time.start();
    while (mounted.isEmpty() && failed.isEmpty() && time.elapsed() < 20000)
        QTest::qWait(50);
    if (!failed.isEmpty())
        qWarning() << failed.first();
    return drives->isMounted(id) ? drives->mountPath(id) : QString();
}

void PaneroCloudOfflineTest::waitIdle(const QString &remote, int ms)
{
    QTRY_VERIFY_WITH_TIMEOUT(!PaneroOffline::instance()->isBusy(remote), ms);
}

void PaneroCloudOfflineTest::keep()
{
    signIn();
    QString error;
    QVERIFY2(PaneroOffline::instance()->pin(m_remote, QStringLiteral("Docs"), &error), qPrintable(error));
    waitIdle(m_remote);
    QVERIFY2(status().error.isEmpty(), qPrintable(status().error));
    QCOMPARE(tree(m_copy), tree(cloud() + QStringLiteral("/Docs")));
}

void PaneroCloudOfflineTest::sync()
{
    PaneroOffline::instance()->syncNow(m_remote);
    waitIdle(m_remote);
}

// 2-5: saved while a synchronisation runs, then Free Up Space: the saved text was gone
void PaneroCloudOfflineTest::editWhileSynchronising()
{
    QVERIFY(put(cloud() + QStringLiteral("/Docs/report.txt"), "old text\n"));
    serve("400k");
    keep();
    QVERIFY(put(cloud() + QStringLiteral("/Docs/video.bin"), QByteArray(1500 * 1024, 'v')));
    PaneroOffline::instance()->syncNow(m_remote);
    QTRY_VERIFY_WITH_TIMEOUT(!QDir(m_copy).entryList({QStringLiteral("video.bin*")}).isEmpty(), 15000); // it downloads
    QTest::qWait(1100);
    QVERIFY(put(m_copy + QStringLiteral("/report.txt"), "MY NEW TEXT, saved locally\n"));
    QVERIFY(PaneroOffline::instance()->unpin(nullptr, m_remote, QStringLiteral("Docs")));
    QCOMPARE(get(cloud() + QStringLiteral("/Docs/report.txt")), QByteArray("MY NEW TEXT, saved locally\n"));
    QCOMPARE(tree(cloud() + QStringLiteral("/Docs")), QStringLiteral("report.txt video.bin"));
    QVERIFY(!QFileInfo::exists(m_copy));
    QCOMPARE(tree(trash()), QString()); // the cloud has all of it
}

// 2-2: a server without times and checksums: a change of the same length is never seen
void PaneroCloudOfflineTest::serverWithoutTimes()
{
    QVERIFY(put(cloud() + QStringLiteral("/Docs/budget.txt"), "amount 1001\n"));
    serve();
    signIn("other");
    QString error;
    QVERIFY(!PaneroOffline::instance()->pin(m_remote, QStringLiteral("Docs"), &error));
    QVERIFY2(error.contains(QLatin1String("does not say when a file was changed")), qPrintable(error));
    // one that is kept already, since an earlier version
    signIn("other");
    KConfigGroup group(KSharedConfig::openConfig(root() + QStringLiteral("/config/panerorc")), QStringLiteral("Panero Cloud Offline ") + m_remote);
    group.writeEntry("Id", "testid");
    group.writeEntry("Pins", QStringList{QStringLiteral("Docs")});
    group.writeEntry("Synced Pins", QStringList{QStringLiteral("Docs")});
    QVERIFY(put(m_copy + QStringLiteral("/budget.txt"), "amount 9001\n"));
    QVERIFY(put(PaneroOffline::mirrorRoot(m_remote) + QStringLiteral("/.panero-cloud-id"), "testid\n"));
    sync();
    QVERIFY2(status().error.contains(QLatin1String("does not say when a file was changed")), qPrintable(status().error));
    QVERIFY(!status().lastSync.isValid());
    Answers answers({QStringLiteral("Stop Keeping"), QStringLiteral("OK")});
    PaneroOffline::instance()->unpin(nullptr, m_remote, QStringLiteral("Docs"));
    QCOMPARE(get(trash() + QStringLiteral("/Docs/budget.txt")), QByteArray("amount 9001\n"));
}

// 2-7: more than half deleted: nothing went on, for ever
void PaneroCloudOfflineTest::manyDeleted()
{
    for (int i = 1; i <= 6; ++i)
        QVERIFY(put(cloud() + QStringLiteral("/Docs/f%1.txt").arg(i), "text"));
    serve();
    keep();
    const auto deleteFour = [this]() {
        for (int i = 1; i <= 4; ++i)
            QFile::remove(m_copy + QStringLiteral("/f%1.txt").arg(i));
        sync();
    };
    deleteFour();
    QCOMPARE(int(status().problem.outcome), int(PaneroBisync::Outcome::ManyDeleted));
    QVERIFY(status().needsAnswer());
    QCOMPARE(status().problem.deleted, 4);
    QCOMPARE(status().problem.total, 6);
    QVERIFY(!status().problem.inCloud);
    QCOMPARE(tree(cloud() + QStringLiteral("/Docs")), QStringLiteral("f1.txt f2.txt f3.txt f4.txt f5.txt f6.txt"));
    // Bring Them Back
    PaneroOffline::instance()->answerDeletions(m_remote, QStringLiteral("Docs"), false);
    waitIdle(m_remote);
    QVERIFY2(status().error.isEmpty(), qPrintable(status().error));
    QCOMPARE(tree(m_copy), QStringLiteral("f1.txt f2.txt f3.txt f4.txt f5.txt f6.txt"));
    // Delete There Too, and a new document goes up again
    deleteFour();
    QVERIFY(put(m_copy + QStringLiteral("/new.txt"), "important"));
    PaneroOffline::instance()->answerDeletions(m_remote, QStringLiteral("Docs"), true);
    waitIdle(m_remote);
    QVERIFY2(status().error.isEmpty(), qPrintable(status().error));
    QCOMPARE(tree(cloud() + QStringLiteral("/Docs")), QStringLiteral("f5.txt f6.txt new.txt"));
}

void PaneroCloudOfflineTest::allDeleted()
{
    for (const char *name : {"a.txt", "sub/b.txt"})
        QVERIFY(put(cloud() + QStringLiteral("/Docs/") + QLatin1String(name), "text"));
    serve();
    keep();
    QVERIFY(QFile::remove(m_copy + QStringLiteral("/a.txt")));
    QVERIFY(QDir(m_copy + QStringLiteral("/sub")).removeRecursively());
    sync();
    QCOMPARE(int(status().problem.outcome), int(PaneroBisync::Outcome::ManyDeleted));
    QVERIFY(!status().problem.inCloud);
    PaneroOffline::instance()->answerDeletions(m_remote, QStringLiteral("Docs"), true);
    waitIdle(m_remote);
    QVERIFY2(status().error.isEmpty(), qPrintable(status().error));
    QCOMPARE(tree(cloud() + QStringLiteral("/Docs")), QStringLiteral(".panero-keep"));
    QVERIFY(put(m_copy + QStringLiteral("/later.txt"), "later"));
    sync();
    QCOMPARE(tree(cloud() + QStringLiteral("/Docs")), QStringLiteral(".panero-keep later.txt"));
}

void PaneroCloudOfflineTest::allDeletedInTheCloud()
{
    for (const char *name : {"a.txt", "b.txt"})
        QVERIFY(put(cloud() + QStringLiteral("/Docs/") + QLatin1String(name), "text"));
    serve();
    keep();
    for (const char *name : {"a.txt", "b.txt"})
        QVERIFY(QFile::remove(cloud() + QStringLiteral("/Docs/") + QLatin1String(name)));
    sync();
    QCOMPARE(int(status().problem.outcome), int(PaneroBisync::Outcome::ManyDeleted));
    QVERIFY(status().problem.inCloud);
    QCOMPARE(tree(m_copy), QStringLiteral("a.txt b.txt")); // nothing before the answer
    PaneroOffline::instance()->answerDeletions(m_remote, QStringLiteral("Docs"), true);
    waitIdle(m_remote);
    QVERIFY2(status().error.isEmpty(), qPrintable(status().error));
    QCOMPARE(tree(m_copy), QString());
    QCOMPARE(tree(trash()), QStringLiteral("Docs/a.txt Docs/b.txt"));
    QVERIFY(put(cloud() + QStringLiteral("/Docs/later.txt"), "later"));
    sync();
    QCOMPARE(tree(m_copy), QStringLiteral("later.txt"));
}

// 2-7 (b): renamed in the cloud: "needs a repair", and that made the old folder again
void PaneroCloudOfflineTest::folderGoneInTheCloud()
{
    QVERIFY(put(cloud() + QStringLiteral("/Docs/a.txt"), "text"));
    serve();
    keep();
    QVERIFY(QDir(cloud()).rename(QStringLiteral("Docs"), QStringLiteral("Documents")));
    sync();
    QCOMPARE(int(status().problem.outcome), int(PaneroBisync::Outcome::CloudFolderMissing));
    QVERIFY(!status().needsRepair);
    QCOMPARE(tree(m_copy), QStringLiteral("a.txt"));
    Answers answers({QStringLiteral("OK")}); // "It is in the Trash"
    QVERIFY(PaneroOffline::instance()->stopKeeping(nullptr, m_remote, QStringLiteral("Docs")));
    QVERIFY(!QFileInfo::exists(m_copy));
    QCOMPARE(tree(trash()), QStringLiteral("Docs/a.txt"));
    QCOMPARE(tree(cloud()), QStringLiteral("Documents/a.txt"));
}

// 2-8: the connection drops while the lists are made: "needs a repair"
void PaneroCloudOfflineTest::lostConnection()
{
    // few folders: rclone tries each of them for a while
    for (int i = 1; i <= 2; ++i)
        QVERIFY(put(cloud() + QStringLiteral("/Docs/d%1/f.txt").arg(i), "text"));
    serve();
    keep();
    for (const int ms : {60, 120}) {
        PaneroOffline::instance()->syncNow(m_remote);
        QTest::qWait(ms);
        stopServer();
        waitIdle(m_remote, 90000);
        QVERIFY2(!status().needsAnswer(), qPrintable(status().error));
        serve();
        sync();
        QVERIFY2(status().error.isEmpty(), qPrintable(status().error));
    }
}

// 2-8: a repair overwrote the version of the cloud without a copy
void PaneroCloudOfflineTest::repairKeepsBoth()
{
    QVERIFY(put(cloud() + QStringLiteral("/Docs/report.txt"), "old text"));
    QVERIFY(put(cloud() + QStringLiteral("/Docs/other.txt"), "other"));
    serve();
    keep();
    QTest::qWait(1100);
    QVERIFY(put(cloud() + QStringLiteral("/Docs/report.txt"), "a colleague's long work"));
    QTest::qWait(1100);
    QVERIFY(put(m_copy + QStringLiteral("/report.txt"), "my small change"));
    PaneroOffline::instance()->repair(m_remote, QStringLiteral("Docs"));
    waitIdle(m_remote);
    QVERIFY2(status().error.isEmpty(), qPrintable(status().error));
    QCOMPARE(get(cloud() + QStringLiteral("/Docs/report.txt")), QByteArray("my small change"));
    const QStringList kept = tree(cloud() + QStringLiteral("/.panero-backup")).split(QLatin1Char(' '));
    QCOMPARE(kept.count(), 1);
    QVERIFY2(kept.first().endsWith(QLatin1String("/Docs/report.txt")), qPrintable(kept.first()));
    QCOMPARE(get(cloud() + QStringLiteral("/.panero-backup/") + kept.first()), QByteArray("a colleague's long work"));
}

// 2-9: Free Up Space during the first download blocked Panero until it was complete
void PaneroCloudOfflineTest::stopFirstDownload()
{
    QVERIFY(put(cloud() + QStringLiteral("/Docs/video.bin"), QByteArray(8 * 1024 * 1024, 'v')));
    QVERIFY(put(cloud() + QStringLiteral("/Docs/a.txt"), "small"));
    serve("500k");
    signIn();
    QVERIFY(PaneroOffline::instance()->pin(m_remote, QStringLiteral("Docs")));
    QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(m_copy + QStringLiteral("/a.txt")), 15000);
    QTest::qWait(500);
    QElapsedTimer time;
    time.start();
    QVERIFY(PaneroOffline::instance()->unpin(nullptr, m_remote, QStringLiteral("Docs")));
    QVERIFY2(time.elapsed() < 6000, qPrintable(QString::number(time.elapsed())));
    QVERIFY(!QFileInfo::exists(m_copy));
    QCOMPARE(tree(trash()), QString()); // everything came from the cloud
    QCOMPARE(tree(cloud() + QStringLiteral("/Docs")), QStringLiteral("a.txt video.bin"));
}

// 2-12: quitting left part files, which the next start put into the cloud
void PaneroCloudOfflineTest::quitDuringFirstDownload()
{
    for (int i = 1; i <= 4; ++i)
        QVERIFY(put(cloud() + QStringLiteral("/Docs/photo%1.jpg").arg(i), QByteArray(1000 * 1024, 'p')));
    serve("500k");
    signIn();
    QVERIFY(PaneroOffline::instance()->pin(m_remote, QStringLiteral("Docs")));
    QTRY_VERIFY_WITH_TIMEOUT(!QDir(m_copy).entryList({QStringLiteral("*.partial")}).isEmpty(), 15000);
    QTest::qWait(500);
    PaneroOffline::instance()->shutdown();
    QCOMPARE(QDir(m_copy).entryList({QStringLiteral("*.partial")}), QStringList());
    // one that was killed after all (the computer went off)
    QVERIFY(put(m_copy + QStringLiteral("/photo1.jpg.28470625.partial"), "part"));
    stopServer();
    serve();
    sync();
    QVERIFY2(status().error.isEmpty(), qPrintable(status().error));
    QCOMPARE(tree(cloud() + QStringLiteral("/Docs")), QStringLiteral("photo1.jpg photo2.jpg photo3.jpg photo4.jpg"));
    QVERIFY(QFileInfo::exists(m_copy + QStringLiteral("/photo4.jpg")));
}

// 2-5: rclone does not upload links; Free Up Space deleted them without a word
void PaneroCloudOfflineTest::linksGoToTheTrash()
{
    QVERIFY(put(cloud() + QStringLiteral("/Docs/a.txt"), "a"));
    serve();
    keep();
    QVERIFY(QFile::link(QStringLiteral("a.txt"), m_copy + QStringLiteral("/link to a")));
    Answers answers({QStringLiteral("OK")});
    QVERIFY(PaneroOffline::instance()->unpin(nullptr, m_remote, QStringLiteral("Docs")));
    QCOMPARE(answers.seen.count(), 1);
    QVERIFY(QFileInfo(trash() + QStringLiteral("/Docs/link to a")).isSymLink());
    QVERIFY(!QFileInfo::exists(m_copy));
}

// 2-14: neither side had a report.docx any more
void PaneroCloudOfflineTest::conflictKeepsTheName()
{
    QVERIFY(put(cloud() + QStringLiteral("/Docs/report.docx"), "old text"));
    QVERIFY(put(cloud() + QStringLiteral("/Docs/other.txt"), "other"));
    serve();
    keep();
    QTest::qWait(1100);
    QVERIFY(put(cloud() + QStringLiteral("/Docs/report.docx"), "the colleague's"));
    QTest::qWait(1100);
    QVERIFY(put(m_copy + QStringLiteral("/report.docx"), "mine, saved later"));
    sync();
    QVERIFY2(status().error.isEmpty(), qPrintable(status().error));
    QCOMPARE(status().conflicts, 1);
    for (const QString &side : {m_copy, cloud() + QStringLiteral("/Docs")}) {
        QCOMPARE(tree(side), QStringLiteral("other.txt report.conflict1.docx report.docx"));
        QCOMPARE(get(side + QStringLiteral("/report.docx")), QByteArray("mine, saved later"));
        QCOMPARE(get(side + QStringLiteral("/report.conflict1.docx")), QByteArray("the colleague's"));
    }
    PaneroOffline::instance()->conflictsSeen(m_remote);
    QCOMPARE(status().conflicts, 0);
}

// an empty folder could be kept, but was never synchronised again
void PaneroCloudOfflineTest::emptyFolder()
{
    QVERIFY(QDir().mkpath(cloud() + QStringLiteral("/Docs")));
    serve();
    keep();
    QVERIFY(put(m_copy + QStringLiteral("/first.txt"), "first"));
    sync();
    QVERIFY2(status().error.isEmpty(), qPrintable(status().error));
    QCOMPARE(tree(cloud() + QStringLiteral("/Docs")), QStringLiteral("first.txt"));
}

// 2-6: what a program saved after Free Up Space was nowhere
void PaneroCloudOfflineTest::freeUpWhileOpen()
{
    if (!PaneroCloud::fuseAvailable() || !QFileInfo(QStringLiteral("/dev/fuse")).isWritable())
        QSKIP("FUSE not usable here");
    QVERIFY(put(cloud() + QStringLiteral("/Docs/letter.odt"), QByteArray(150000, 'o')));
    serve();
    const QString drive = connectDrive(signIn());
    QVERIFY(!drive.isEmpty());
    const QString file = drive + QStringLiteral("/Docs/letter.odt");
    const int hold = ::open(QFile::encodeName(file).constData(), O_RDONLY);
    char start[64];
    QCOMPARE(::pread(hold, start, sizeof start, 0), ssize_t(sizeof start));
    qint64 freed = 0;
    QElapsedTimer time;
    time.start();
    const QString said = PaneroOffline::instance()->freeUpCache({file}, &freed);
    QVERIFY2(time.elapsed() < 2000, qPrintable(QString::number(time.elapsed()))); // the program is seen: no waiting
    QVERIFY2(said.contains(QLatin1String("a program has it open")), qPrintable(said));
    QCOMPARE(freed, qint64(0));
    const QByteArray text = "NEW VERSION " + QByteArray(100000, 'n');
    const int save = ::open(QFile::encodeName(file).constData(), O_WRONLY | O_TRUNC);
    QCOMPARE(::write(save, text.constData(), size_t(text.size())), ssize_t(text.size()));
    QCOMPARE(::close(save), 0);
    QCOMPARE(::close(hold), 0);
    QTRY_COMPARE_WITH_TIMEOUT(get(cloud() + QStringLiteral("/Docs/letter.odt")).left(12), QByteArray("NEW VERSION "), 20000);
    // closed and uploaded: now it goes
    const QString cache = PaneroRclone::cacheDir(m_remote);
    QTRY_COMPARE_WITH_TIMEOUT(PaneroCloudUtils::dirtyCacheEntries(cache), 0, 10000);
    PaneroOffline::instance()->freeUpCache({file}, &freed);
    QVERIFY(freed > 0);
}

// 2-4: the window was gone at once, the upload cut after 30 seconds, and nobody said so
void PaneroCloudOfflineTest::uploadsAtTheEnd()
{
    if (!PaneroCloud::fuseAvailable() || !QFileInfo(QStringLiteral("/dev/fuse")).isWritable())
        QSKIP("FUSE not usable here");
    using PaneroUploads::Answer;
    QVERIFY(QDir().mkpath(cloud() + QStringLiteral("/Docs")));
    serve("300k");
    const QString drive = connectDrive(signIn());
    QVERIFY(!drive.isEmpty());
    {
        Answers none({});
        QCOMPARE(int(PaneroUploads::letFinish(nullptr, PaneroUploads::Before::Quit)), int(Answer::Uploaded));
        QCOMPARE(none.seen, QStringList());
    }
    QVERIFY(put(drive + QStringLiteral("/Docs/holiday.mp4"), QByteArray(1500 * 1024, 'h')));
    {
        Answers cancel({QStringLiteral("Esc"), QStringLiteral("Quit Anyway")});
        QCOMPARE(int(PaneroUploads::letFinish(nullptr, PaneroUploads::Before::Quit)), int(Answer::Cancelled));
        QCOMPARE(int(PaneroUploads::letFinish(nullptr, PaneroUploads::Before::Quit)), int(Answer::Anyway));
        QVERIFY2(cancel.seen.first().endsWith(QLatin1String("| Cancel | Quit Anyway | Wait and Quit*")), qPrintable(cancel.seen.first()));
    }
    Answers wait({QStringLiteral("Wait and Quit")});
    QCOMPARE(int(PaneroUploads::letFinish(nullptr, PaneroUploads::Before::Quit)), int(Answer::Uploaded));
    QCOMPARE(wait.seen.count(), 1);
    QCOMPARE(QFileInfo(cloud() + QStringLiteral("/Docs/holiday.mp4")).size(), qint64(1500 * 1024));
}

// 2-3: Esc at "Keep the offline files?" deleted them
void PaneroCloudOfflineTest::signOutWithoutConnection()
{
    QVERIFY(put(cloud() + QStringLiteral("/Docs/report.txt"), "old text"));
    QVERIFY(put(cloud() + QStringLiteral("/Docs/other.txt"), "other"));
    serve();
    keep();
    QTest::qWait(1100);
    QVERIFY(put(m_copy + QStringLiteral("/report.txt"), "MY NEW TEXT"));
    stopServer();
    auto *drives = PaneroCloud::instance();
    const PaneroCloud::Entry drive = drives->entry(QLatin1String("rclone:") + m_remote);
    {
        Answers esc({QStringLiteral("Sign Out and Remove"), QStringLiteral("Esc")});
        QVERIFY(!drives->confirmAndRemove(nullptr, drive));
        QCOMPARE(esc.seen.count(), 2);
        QVERIFY2(esc.seen.at(1).contains(QLatin1String("Cancel | Delete Them | Keep Them*")), qPrintable(esc.seen.at(1)));
        QCOMPARE(get(m_copy + QStringLiteral("/report.txt")), QByteArray("MY NEW TEXT"));
        QVERIFY(drives->entry(drive.id).isRclone()); // still signed in
        QVERIFY(!PaneroOffline::instance()->pins(m_remote).isEmpty());
    }
    Answers remove({QStringLiteral("Sign Out and Remove"), QStringLiteral("Delete Them"), QStringLiteral("OK")});
    QVERIFY(drives->confirmAndRemove(nullptr, drive));
    QVERIFY(!QFileInfo::exists(m_copy));
    QCOMPARE(tree(trash()), QStringLiteral("Docs/report.txt")); // other.txt is in the cloud
    QCOMPARE(get(trash() + QStringLiteral("/Docs/report.txt")), QByteArray("MY NEW TEXT"));
}

// 2-1: a drive that dropped out: its folder took files that were lost at logout
void PaneroCloudOfflineTest::driveDropsOut()
{
    if (!PaneroCloud::fuseAvailable() || !QFileInfo(QStringLiteral("/dev/fuse")).isWritable())
        QSKIP("FUSE not usable here");
    QVERIFY(put(cloud() + QStringLiteral("/a.txt"), "a"));
    serve();
    const QString drive = connectDrive(signIn());
    QVERIFY(!drive.isEmpty());
    auto *drives = PaneroCloud::instance();
    QSignalSpy gone(drives, &PaneroCloud::folderGone);
    ::kill(pid_t(drives->mountPid(m_remote)), SIGTERM);
    QTRY_COMPARE_WITH_TIMEOUT(gone.count(), 1, 10000);
    QCOMPARE(gone.first().at(2).toString(), drive);
    QCOMPARE(gone.first().at(3).toBool(), true);
    QVERIFY(!QFileInfo::exists(drive));
    QVERIFY(put(root() + QStringLiteral("/home/Trip/one.jpg"), "photo"));
    QVERIFY(!QDir().rename(root() + QStringLiteral("/home/Trip"), drive));
    QVERIFY(!QDir().mkpath(drive));
    // connected again, and disconnected by the user
    QCOMPARE(connectDrive(m_remote), drive);
    QCOMPARE(get(drive + QStringLiteral("/a.txt")), QByteArray("a"));
    drives->unmount(QLatin1String("rclone:") + m_remote);
    QCOMPARE(gone.count(), 2);
    QCOMPARE(gone.last().at(3).toBool(), false);
}

QTEST_MAIN(PaneroCloudOfflineTest)
#include "panerocloudofflinetest.moc"
