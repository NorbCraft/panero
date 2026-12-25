/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/windows/paneropipe.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QProcess>
#include <QStandardPaths>
#include <QTest>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

/// One Panero answers for a name on Windows. Two pipes of this program are like two processes
/// for each other; a crash needs a real one: this program, started with --hold.
class PaneroPipeTest : public QObject
{
    Q_OBJECT

    static PaneroPipe::Handler says(const QString &who)
    {
        return [who](const QString &method, const QVariantList &arguments, const PaneroPipe::Reply &reply) {
            if (method == QLatin1String("who"))
                reply(who);
            else if (method == QLatin1String("echo"))
                reply(arguments);
        };
    }
    static QString who(const QString &name, int timeout = 2000)
    {
        return PaneroPipe::call(name, QStringLiteral("who"), {}, timeout).toString();
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void oneHasTheName()
    {
        const QString name = QStringLiteral("one");
        auto *first = new PaneroPipe(name, says(QStringLiteral("first")));
        auto *second = new PaneroPipe(name, says(QStringLiteral("second")));
        QVERIFY(first->claim());
        QVERIFY(first->claim());
        QVERIFY(!second->claim());
        QCOMPARE(who(name), QStringLiteral("first"));
        // other names are other pipes
        auto *other = new PaneroPipe(QStringLiteral("other"), says(QStringLiteral("other")));
        QVERIFY(other->claim());
        QCOMPARE(who(QStringLiteral("other")), QStringLiteral("other"));
        first->leave();
        QVERIFY(second->claim());
        QCOMPARE(who(name), QStringLiteral("second"));
        second->leave();
        other->leave();
    }

    void nobodyThere()
    {
        QElapsedTimer since;
        since.start();
        bool answered = true;
        QVERIFY(!PaneroPipe::call(QStringLiteral("nobody"), QStringLiteral("who"), {}, 3000, &answered).isValid());
        QVERIFY(!answered);
        QVERIFY2(since.elapsed() < 1500, "a start without another Panero waits");
    }

    void theNextInLineTakesOver()
    {
        const QString name = QStringLiteral("line");
        auto *first = new PaneroPipe(name, says(QStringLiteral("first")));
        auto *second = new PaneroPipe(name, says(QStringLiteral("second")));
        auto *third = new PaneroPipe(name, says(QStringLiteral("third")));
        QVERIFY(first->join());
        QVERIFY(!second->join());
        QTest::qWait(100);
        QVERIFY(!third->join());
        QCOMPARE(who(name), QStringLiteral("first"));
        first->leave();
        QTRY_VERIFY(!who(name).isEmpty());
        const QString next = who(name);
        QVERIFY(next == QLatin1String("second") || next == QLatin1String("third"));
        (next == QLatin1String("second") ? second : third)->leave();
        QTRY_COMPARE(who(name), next == QLatin1String("second") ? QStringLiteral("third") : QStringLiteral("second"));
        second->leave();
        third->leave();
        QVERIFY(who(name).isEmpty());
    }

    void afterACrash()
    {
        const QString name = QStringLiteral("crash");
        QProcess holder;
        holder.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--hold"), name});
        QVERIFY(holder.waitForReadyRead(20000));
        QCOMPARE(holder.readLine().trimmed(), QByteArray("holds"));
        QCOMPARE(who(name), QStringLiteral("child"));
        auto *next = new PaneroPipe(name, says(QStringLiteral("next")));
        QVERIFY(!next->join());
        holder.kill();
        QVERIFY(holder.waitForFinished());
        QTRY_COMPARE(who(name), QStringLiteral("next"));
        next->leave();
    }

    /// A Panero that does not answer (its window waits for a phone) does not hold up a start.
    void aBusyOne()
    {
        const QString name = QStringLiteral("busy");
        auto *busy = new PaneroPipe(name, [](const QString &, const QVariantList &, const PaneroPipe::Reply &) {});
        QVERIFY(busy->claim());
        QElapsedTimer since;
        since.start();
        bool answered = true;
        PaneroPipe::call(name, QStringLiteral("who"), {}, 500, &answered);
        QVERIFY(!answered);
        QVERIFY(since.elapsed() < 2000);
        busy->leave();
    }

    /// An answer may come later, from another thread, while others are answered.
    void answersFromAnotherThread()
    {
        const QString name = QStringLiteral("late");
        auto *pipe = new PaneroPipe(name, [this](const QString &method, const QVariantList &, const PaneroPipe::Reply &reply) {
            const int wait = method == QLatin1String("slow") ? 400 : 0;
            QTimer::singleShot(wait, this, [reply, method]() { reply(method); });
        });
        QVERIFY(pipe->claim());
        QFuture<QVariant> slow = QtConcurrent::run([name]() { return PaneroPipe::call(name, QStringLiteral("slow"), {}, 5000); });
        QTest::qWait(50);
        QFuture<QVariant> fast = QtConcurrent::run([name]() { return PaneroPipe::call(name, QStringLiteral("fast"), {}, 5000); });
        QTRY_VERIFY(fast.isFinished());
        QVERIFY(!slow.isFinished());
        QCOMPARE(fast.result().toString(), QStringLiteral("fast"));
        QTRY_VERIFY(slow.isFinished());
        QCOMPARE(slow.result().toString(), QStringLiteral("slow"));
        pipe->leave();
    }

    void manyFiles()
    {
        const QString name = QStringLiteral("many");
        auto *pipe = new PaneroPipe(name, says(QString()));
        QVERIFY(pipe->claim());
        QStringList files;
        for (int i = 0; i < 20000; ++i)
            files << QStringLiteral("C:/Users/Árvíztűrő 日本/Pictures/Holiday %1.jpg").arg(i);
        const QVariantList got = PaneroPipe::call(name, QStringLiteral("echo"), {files, QStringLiteral("x")}, 10000).toList();
        QCOMPARE(got.size(), 2);
        QCOMPARE(got.first().toStringList(), files);
        pipe->leave();
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    if (argc == 3 && qstrcmp(argv[1], "--hold") == 0) {
        QStandardPaths::setTestModeEnabled(true);
        PaneroPipe pipe(QString::fromUtf8(argv[2]), [](const QString &, const QVariantList &, const PaneroPipe::Reply &reply) { reply(QStringLiteral("child")); });
        fprintf(stdout, "%s\n", pipe.claim() ? "holds" : "another");
        fflush(stdout);
        return app.exec();
    }
    PaneroPipeTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "paneropipetest.moc"
