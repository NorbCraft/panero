/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "krglobal.h"
#include "krservices.h"

#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

// the globals krservices.cpp uses (the application defines them in krglobal.cpp)
KConfig *KrGlobal::config = nullptr;
QWidget *KrGlobal::mainWindow = nullptr;

// File names in the commands of user actions and the command line (review 8-13): what the
// shell gets must be the name and nothing else. /bin/sh runs in a temporary folder.
class PaneroShellQuoteTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void oneWord_data();
    void oneWord();
    void aPlainNameStaysPlain();
    void onlyTheNamedFileIsRemoved();

private:
    QByteArray shell(const QString &command);
    QTemporaryDir m_dir;
};

void PaneroShellQuoteTest::initTestCase()
{
    QVERIFY(m_dir.isValid());
    for (const char *name : {"ab.txt", "ac.txt", "b"}) {
        QFile file(m_dir.filePath(QString::fromLatin1(name)));
        QVERIFY(file.open(QIODevice::WriteOnly));
    }
}

QByteArray PaneroShellQuoteTest::shell(const QString &command)
{
    QProcess sh;
    sh.setWorkingDirectory(m_dir.path());
    sh.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), command});
    sh.waitForFinished(5000);
    return sh.readAllStandardOutput();
}

void PaneroShellQuoteTest::oneWord_data()
{
    QTest::addColumn<QString>("name");
    const struct {
        const char *tag;
        const char *name;
    } names[] = {{"star", "a*.txt"},
                 {"question mark", "a?.txt"},
                 {"brackets", "a[bc].txt"},
                 {"tilde", "~"},
                 {"hash", "#1.txt"},
                 {"spaces", " two  words "},
                 {"apostrophe", "it's"},
                 {"quotes", "\"quoted\""},
                 {"both quotes", "it's \"quoted\""},
                 {"backtick", "a`echo x`"},
                 {"apostrophe and backtick", "it's `echo x`"},
                 {"dollar", "$HOME $(echo x)"},
                 {"backslash", "a\\b\\"},
                 {"line break", "one\ntwo"},
                 {"operators", "a; echo b & echo c | cat > d"},
                 {"braces", "{a,b}!"},
                 {"letters", "\u00e1rv\u00edz"}};
    for (const auto &n : names)
        QTest::newRow(n.tag) << QString::fromUtf8(n.name);
}

void PaneroShellQuoteTest::oneWord()
{
    QFETCH(QString, name);
    const QByteArray expected = "<" + name.toUtf8() + ">";
    QCOMPARE(shell(QStringLiteral("printf '<%s>' ") + KrServices::shellWord(name)), expected);
    QCOMPARE(shell(QStringLiteral("printf '<%s>' ") + KrServices::quote(name)), expected);
    // a part of a word, as in a user action: %aPath%%aCurrent("Name")%.bak
    QCOMPARE(shell(QStringLiteral("printf '<%s>' ") + KrServices::shellWord(name) + KrServices::shellWord(name) + QStringLiteral(".bak")),
             "<" + name.toUtf8() + name.toUtf8() + ".bak>");
    // a whole command inside another one (run in a terminal, as another user)
    QCOMPARE(shell(QStringLiteral("sh -c ") + KrServices::quote(QStringLiteral("printf '<%s>' ") + KrServices::shellWord(name))), expected);
}

void PaneroShellQuoteTest::aPlainNameStaysPlain()
{
    // (placeholders inside other placeholders take the name as it is)
    QCOMPARE(KrServices::shellWord(QStringLiteral("/home/anna/report-2026_v1.txt")), QStringLiteral("/home/anna/report-2026_v1.txt"));
    QCOMPARE(KrServices::shellWord(QString()), QString());
}

void PaneroShellQuoteTest::onlyTheNamedFileIsRemoved()
{
    QFile file(m_dir.filePath(QStringLiteral("a*.txt")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();
    shell(QStringLiteral("rm ") + KrServices::shellWord(m_dir.filePath(QStringLiteral("a*.txt"))));
    QVERIFY(!file.exists());
    QVERIFY(QFile::exists(m_dir.filePath(QStringLiteral("ab.txt"))));
    QVERIFY(QFile::exists(m_dir.filePath(QStringLiteral("ac.txt"))));
}

QTEST_GUILESS_MAIN(PaneroShellQuoteTest)

#include "paneroshellquotetest.moc"
