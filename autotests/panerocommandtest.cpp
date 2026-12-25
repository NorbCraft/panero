/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "UserAction/panerocommand.h"
#include "krglobal.h"
#include "krservices.h"

#include <KProcess>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <cstdio>

// the globals krservices.cpp uses (the application defines them in krglobal.cpp)
KConfig *KrGlobal::config = nullptr;
QWidget *KrGlobal::mainWindow = nullptr;

// The commands of user actions and of the command line, run as Panero runs them: by /bin/sh,
// on Windows by cmd.exe. The program they start is this test itself, which writes down
// what it was given.
class PaneroCommandTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void theProgramGetsTheName_data();
    void theProgramGetsTheName();
    void itRunsInTheFolder();
    void withoutTheFolderNothingRuns();
    void oneAfterTheOther();
    void aPathAsTheSystemWritesIt();
    void theOutputAsText();
    void stopEndsWhatTheShellStarted();

private:
    QString run(const QString &command);
    QString me() const { return KrServices::quote(QDir::toNativeSeparators(QCoreApplication::applicationFilePath())); }
    QTemporaryDir m_dir;
};

void PaneroCommandTest::initTestCase()
{
    QVERIFY(m_dir.isValid());
    QVERIFY(QDir(m_dir.path()).mkdir(QStringLiteral("two words & 100% (new)")));
}

QString PaneroCommandTest::run(const QString &command)
{
    KProcess shell;
    shell.setOutputChannelMode(KProcess::OnlyStdoutChannel);
    shell.setWorkingDirectory(QDir::tempPath());
    shell.setShellCommand(command);
    shell.start();
    shell.waitForFinished(20000);
    return PaneroCommand::fromOutput(shell.readAllStandardOutput()).remove(QLatin1Char('\r'));
}

void PaneroCommandTest::theProgramGetsTheName_data()
{
    QTest::addColumn<QString>("name");
    QTest::newRow("plain") << QStringLiteral("report.txt");
    QTest::newRow("spaces") << QStringLiteral("two  words.txt");
    QTest::newRow("and") << QStringLiteral("a & echo b.txt");
    QTest::newRow("percent") << QStringLiteral("100% of %PATH%.txt");
    QTest::newRow("caret") << QStringLiteral("a^b ^.txt");
    QTest::newRow("brackets") << QStringLiteral("photo (1).jpg");
    QTest::newRow("exclamation") << QStringLiteral("hello !PATH! !.txt");
    QTest::newRow("apostrophe") << QStringLiteral("it's.txt");
    QTest::newRow("separators") << QStringLiteral("a;b,c=d.txt");
    QTest::newRow("dollar") << QStringLiteral("$HOME `x`.txt");
    QTest::newRow("letters") << QString::fromUtf8("\u00e1rv\u00edz \u732b.txt");
#ifdef Q_OS_WIN
    QTest::newRow("folder") << QStringLiteral("C:\\My Letters\\");
#endif
}

void PaneroCommandTest::theProgramGetsTheName()
{
    QFETCH(QString, name);
    QCOMPARE(run(PaneroCommand::inFolder({me() + QStringLiteral(" --print ") + KrServices::shellWord(name)}, m_dir.path())),
             QStringLiteral("<%1>\n").arg(name));
    QCOMPARE(run(PaneroCommand::inFolder({me() + QStringLiteral(" --print ") + KrServices::quote(name) + QStringLiteral(" next")}, m_dir.path())),
             QStringLiteral("<%1>\n<next>\n").arg(name));
}

void PaneroCommandTest::itRunsInTheFolder()
{
    const QString folder = m_dir.path() + QStringLiteral("/two words & 100% (new)");
    QCOMPARE(QFileInfo(run(PaneroCommand::inFolder({me() + QStringLiteral(" --where")}, folder)).trimmed()).canonicalFilePath(),
             QFileInfo(folder).canonicalFilePath());
}

void PaneroCommandTest::withoutTheFolderNothingRuns()
{
    QCOMPARE(run(PaneroCommand::inFolder({me() + QStringLiteral(" --print one"), me() + QStringLiteral(" --print two")},
                                         m_dir.path() + QStringLiteral("/not there"))),
             QString());
}

void PaneroCommandTest::oneAfterTheOther()
{
    const QStringList lines = run(PaneroCommand::inFolder({me() + QStringLiteral(" --print one"), me() + QStringLiteral(" --print two")}, m_dir.path()))
                                  .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QCOMPARE(lines.size(), 4);
    QVERIFY(lines.at(0).startsWith(QLatin1String("-----")));
    QCOMPARE(lines.at(1), QStringLiteral("<one>"));
    QVERIFY(lines.at(2).startsWith(QLatin1String("-----")));
    QCOMPARE(lines.at(3), QStringLiteral("<two>"));
}

void PaneroCommandTest::aPathAsTheSystemWritesIt()
{
#ifdef Q_OS_WIN
    QCOMPARE(PaneroCommand::pathOf(QUrl(QStringLiteral("file:///C:/My%20Letters/a.txt"))), QStringLiteral("C:\\My Letters\\a.txt"));
    QCOMPARE(PaneroCommand::pathOf(QUrl(QStringLiteral("file://server/share/a.txt"))), QStringLiteral("\\\\server\\share\\a.txt"));
#else
    QCOMPARE(PaneroCommand::pathOf(QUrl(QStringLiteral("file:///home/anna/My%20Letters/a.txt"))), QStringLiteral("/home/anna/My Letters/a.txt"));
#endif
    QCOMPARE(PaneroCommand::pathOf(QUrl(QStringLiteral("sftp://server/home/a.txt"))), QStringLiteral("/home/a.txt"));
}

void PaneroCommandTest::theOutputAsText()
{
    QCOMPARE(PaneroCommand::fromOutput("plain"), QStringLiteral("plain"));
    QCOMPARE(PaneroCommand::fromOutput(QByteArray()), QString());
#ifdef Q_OS_WIN
    QCOMPARE(PaneroCommand::fromOutput("\xc3\xa1rv\xc3\xadz"), QString::fromUtf8("\u00e1rv\u00edz"));
    // not UTF-8: read as the console's code page, never dropped
    QCOMPARE(PaneroCommand::fromOutput("a\xa0z").size(), 3);
#endif
}

void PaneroCommandTest::stopEndsWhatTheShellStarted()
{
#ifdef Q_OS_WIN
    const QString mark = m_dir.path() + QStringLiteral("/alive");
    KProcess shell;
    shell.setShellCommand(PaneroCommand::inFolder({me() + QStringLiteral(" --alive ") + KrServices::quote(QDir::toNativeSeparators(mark))}, m_dir.path()));
    shell.start();
    QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(mark).size() > 3, 20000);
    PaneroCommand::stop(&shell);
    QVERIFY(shell.waitForFinished(20000));
    QTest::qWait(1500);
    const qint64 size = QFileInfo(mark).size();
    QTest::qWait(1500);
    QCOMPARE(QFileInfo(mark).size(), size); // (it writes ten times a second while it runs)
#else
    QSKIP("the shell of Linux hands the command over");
#endif
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList arguments = app.arguments();
    const QString what = arguments.value(1);
    const auto print = [](const QString &text) {
        const QByteArray line = text.toUtf8() + '\n';
        fwrite(line.constData(), 1, size_t(line.size()), stdout);
    };
    if (what == QLatin1String("--print")) {
        for (const QString &argument : arguments.mid(2))
            print(QLatin1Char('<') + argument + QLatin1Char('>'));
        return 0;
    }
    if (what == QLatin1String("--where")) {
        print(QDir::currentPath());
        return 0;
    }
    if (what == QLatin1String("--alive")) {
        QElapsedTimer time;
        time.start();
        while (time.elapsed() < 30000) {
            QFile file(arguments.value(2));
            if (file.open(QIODevice::Append))
                file.write("x");
            file.close();
            QThread::msleep(100);
        }
        return 0;
    }
    PaneroCommandTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "panerocommandtest.moc"
