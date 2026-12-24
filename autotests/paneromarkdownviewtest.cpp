/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// A Markdown text's links: one that leads nowhere says so (review 7-17).

#include "../app/ToolKit/paneromarkdownview.h"

#include <QTemporaryDir>
#include <QTest>
#include <QToolTip>

class PaneroMarkdownViewTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void aLinkThatLeadsNowhereSaysSo_data()
    {
        QTest::addColumn<QUrl>("link");
        QTest::addColumn<QString>("said");
        QTest::newRow("missing file") << QUrl(QStringLiteral("notes/missing & gone.txt")) << QStringLiteral("missing &amp; gone.txt” is not there.");
        QTest::newRow("another kind") << QUrl(QStringLiteral("gopher://example.org/x")) << QStringLiteral("does not open this kind of link: gopher://example.org/x");
    }

    void aLinkThatLeadsNowhereSaysSo()
    {
        QFETCH(QUrl, link);
        QFETCH(QString, said);
        QTemporaryDir dir;
        PaneroMarkdownView view;
        view.resize(400, 300);
        view.showMarkdown(QStringLiteral("# Title\n\nA [link](notes/missing.txt)."), dir.path());
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        QToolTip::hideText();
        QTRY_VERIFY(!QToolTip::isVisible());
        Q_EMIT view.anchorClicked(link);
        QTRY_VERIFY(QToolTip::isVisible());
        QVERIFY2(QToolTip::text().contains(said), qPrintable(QToolTip::text()));
    }
};

QTEST_MAIN(PaneroMarkdownViewTest)
#include "paneromarkdownviewtest.moc"
