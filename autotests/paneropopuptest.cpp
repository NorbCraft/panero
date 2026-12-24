/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Panero's pop-ups (Phase 25A, D-057 FM11): KMessageBox's calls give the same answers
// in Panero's design (PaneroMessage), Esc answers Cancel, "Do not ask again" uses
// KMessageBox's store, and messages are split into heading and text sensibly.

#include "Dialogs/paneromessage.h"
#include "Dialogs/paneropopup.h"

#include <QApplication>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QStandardPaths>
#include <QTest>
#include <QTimer>

#include <functional>

namespace
{
/// Acts on the next pop-up once it is shown.
void onPopup(const std::function<void(PaneroPopup *)> &act)
{
    QTimer::singleShot(50, [act]() {
        for (QWidget *w : QApplication::topLevelWidgets()) {
            auto *popup = qobject_cast<PaneroPopup *>(w);
            if (!popup || !popup->isVisible())
                continue;
            // the newest: one with no pop-up of its own open
            bool nested = false;
            for (PaneroPopup *child : popup->findChildren<PaneroPopup *>())
                nested = nested || child->isVisible();
            if (!nested) {
                act(popup);
                return;
            }
        }
        onPopup(act); // not there yet
    });
}

void clickButton(PaneroPopup *popup, const QString &text)
{
    for (QPushButton *b : popup->findChildren<QPushButton *>()) {
        if (b->text().remove(QLatin1Char('&')) == text) {
            b->click();
            return;
        }
    }
    QFAIL(qPrintable(QStringLiteral("no button ") + text));
}

QString headingOf(PaneroPopup *popup)
{
    auto *label = popup->findChild<QLabel *>(QStringLiteral("paneroPopupHeading"));
    return label ? label->text() : QString();
}
} // namespace

class PaneroPopupTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void split_data()
    {
        QTest::addColumn<QString>("message");
        QTest::addColumn<QString>("heading");
        QTest::addColumn<QString>("text");
        QTest::newRow("short") << "Cannot open the file." << "Cannot open the file." << "";
        QTest::newRow("lines") << "Cannot open the file.\nPermission denied." << "Cannot open the file." << "Permission denied.";
        QTest::newRow("qt short") << "<qt>Cannot pack <b>a.zip</b>.</qt>" << "Cannot pack <b>a.zip</b>." << "";
        QTest::newRow("qt paragraphs") << "<qt><p>The archive exists. Overwrite it?</p><p>All data will be lost.</p></qt>"
                                       << "The archive exists. Overwrite it?" << "<p>All data will be lost.</p>";
        const QString longSentence = QStringLiteral("Panero could not find the program. ") + QString(150, QLatin1Char('x'));
        QTest::newRow("long paragraph") << longSentence << "Panero could not find the program." << QString(150, QLatin1Char('x'));
        QTest::newRow("qt list") << "<qt>Missing:<ul><li>zip</li></ul></qt>" << "" << "Missing:<ul><li>zip</li></ul>";
        QTest::newRow("a name with tags") << "Replace \u201c<u>x</u>\u201d?\n<b>y</b> is there." << "Replace \u201c<u>x</u>\u201d?" << "<b>y</b> is there.";
    }

    /// Review 4-5: names of files are shown as they are, never read as HTML.
    void namesAreNotHtml()
    {
        const QString name = QStringLiteral("<u>x</u>.txt");
        Qt::TextFormat heading = Qt::AutoText, text = Qt::AutoText;
        const auto formats = [&](PaneroPopup *p) {
            heading = p->findChild<QLabel *>(QStringLiteral("paneroPopupHeading"))->textFormat();
            text = p->findChild<QLabel *>(QStringLiteral("paneroPopupText"))->textFormat();
            QTest::keyClick(p, Qt::Key_Escape);
        };
        PaneroPopup popup(nullptr, PaneroPopup::Question, name, name);
        QCOMPARE(popup.windowTitle(), name);
        QCOMPARE(popup.findChild<QLabel *>(QStringLiteral("paneroPopupHeading"))->textFormat(), Qt::PlainText);
        QCOMPARE(popup.findChild<QLabel *>(QStringLiteral("paneroPopupText"))->textFormat(), Qt::PlainText);
        onPopup(formats);
        PaneroMessage::error(nullptr, QStringLiteral("Cannot open %1.\n%1 is damaged.").arg(name));
        QCOMPARE(heading, Qt::PlainText);
        QCOMPARE(text, Qt::PlainText);
        // our own texts with tags start with one
        onPopup(formats);
        PaneroMessage::error(nullptr, QStringLiteral("<p>Cannot open <b>it</b>.</p><p>It is damaged.</p>"));
        QCOMPARE(heading, Qt::RichText);
        QCOMPARE(text, Qt::RichText);
    }

    void split()
    {
        QFETCH(QString, message);
        QFETCH(QString, heading);
        QFETCH(QString, text);
        QString h, t;
        PaneroMessage::split(message, &h, &t);
        QCOMPARE(h, heading);
        QCOMPARE(t, text);
    }

    void twoActionsAnswers()
    {
        onPopup([](PaneroPopup *p) { clickButton(p, QStringLiteral("Keep")); });
        QCOMPARE(PaneroMessage::questionTwoActions(nullptr, QStringLiteral("Replace it?"), QString(), KGuiItem(QStringLiteral("Replace")),
                                                   KGuiItem(QStringLiteral("Keep"))),
                 KMessageBox::SecondaryAction);
        onPopup([](PaneroPopup *p) { clickButton(p, QStringLiteral("Replace")); });
        QCOMPARE(PaneroMessage::questionTwoActions(nullptr, QStringLiteral("Replace it?"), QString(), KGuiItem(QStringLiteral("Replace")),
                                                   KGuiItem(QStringLiteral("Keep"))),
                 KMessageBox::PrimaryAction);
    }

    void escapeIsCancel()
    {
        onPopup([](PaneroPopup *p) { QTest::keyClick(p, Qt::Key_Escape); });
        QCOMPARE(PaneroMessage::warningContinueCancel(nullptr, QStringLiteral("Overwrite?")), KMessageBox::Cancel);
        onPopup([](PaneroPopup *p) { QTest::keyClick(p, Qt::Key_Escape); });
        QCOMPARE(PaneroMessage::warningYesNoCancel(nullptr, QStringLiteral("Save?")), KMessageBox::Cancel);
    }

    void dangerousDefaultsToTheSafeAnswer()
    {
        // Enter on a Dangerous warning answers No; on a question, Yes
        onPopup([](PaneroPopup *p) { QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : p, Qt::Key_Return); });
        QCOMPARE(PaneroMessage::warningTwoActions(nullptr, QStringLiteral("Really?"), QString(), PaneroMessage::yesItem(), PaneroMessage::noItem()),
                 KMessageBox::SecondaryAction);
        onPopup([](PaneroPopup *p) { QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : p, Qt::Key_Return); });
        QCOMPARE(PaneroMessage::questionYesNo(nullptr, QStringLiteral("Go on?")), KMessageBox::PrimaryAction);
    }

    /// Tab to a button, then Enter: that button answers, not the main one.
    void enterPressesTheButtonWithTheFocus()
    {
        const auto secondButton = [](PaneroPopup *p) {
            for (QPushButton *b : p->findChildren<QPushButton *>()) {
                if (b->text().remove(QLatin1Char('&')) == QLatin1String("Change")) {
                    b->setFocus(Qt::TabFocusReason);
                    QTest::keyClick(b, Qt::Key_Return);
                }
            }
        };
        PaneroPopup popup(nullptr, PaneroPopup::Warning, QStringLiteral("It is signed"));
        popup.addButton(QStringLiteral("Cancel"), QIcon(), 3, PaneroPopup::Cancel);
        popup.addButton(QStringLiteral("Change"), QIcon(), 2, PaneroPopup::Secondary);
        popup.addButton(QStringLiteral("Copy"), QIcon(), 1, PaneroPopup::Primary);
        onPopup(secondButton);
        QCOMPARE(popup.run(), 2);
    }

    void errorHasHeadingAndDetails()
    {
        QString heading;
        bool details = false;
        onPopup([&](PaneroPopup *p) {
            heading = headingOf(p);
            details = p->findChild<QWidget *>(QStringLiteral("paneroPopupDetails")) != nullptr;
            QCOMPARE(p->tone(), PaneroPopup::Error);
            clickButton(p, QStringLiteral("OK"));
        });
        PaneroMessage::detailedError(nullptr, QStringLiteral("Failed to pack a.zip."), QStringLiteral("zip: error 12"));
        QCOMPARE(heading, QStringLiteral("Failed to pack a.zip."));
        QVERIFY(details);
    }

    void dontAskAgainIsRemembered()
    {
        const QString key = QStringLiteral("paneroPopupTestKey");
        KMessageBox::enableMessage(key);
        onPopup([](PaneroPopup *p) {
            p->findChild<QCheckBox *>(QStringLiteral("paneroPopupCheck"))->setChecked(true);
            clickButton(p, QStringLiteral("Keep"));
        });
        QCOMPARE(PaneroMessage::questionTwoActions(nullptr, QStringLiteral("Replace it?"), QString(), KGuiItem(QStringLiteral("Replace")),
                                                   KGuiItem(QStringLiteral("Keep")), key),
                 KMessageBox::SecondaryAction);
        // asked again: answered from the store, no pop-up
        QCOMPARE(PaneroMessage::questionTwoActions(nullptr, QStringLiteral("Replace it?"), QString(), KGuiItem(QStringLiteral("Replace")),
                                                   KGuiItem(QStringLiteral("Keep")), key),
                 KMessageBox::SecondaryAction);
        KMessageBox::enableMessage(key);
    }

    void nestedPopupGetsInput()
    {
        // an error shown while a question waits must be answerable
        bool innerAnswered = false;
        onPopup([&](PaneroPopup *outer) {
            QTimer::singleShot(0, [&, outer]() {
                onPopup([&, outer](PaneroPopup *inner) {
                    QVERIFY(inner != outer);
                    QTest::keyClick(inner, Qt::Key_Escape);
                    innerAnswered = true;
                    QTimer::singleShot(0, [outer]() { clickButton(outer, QStringLiteral("Continue")); });
                });
                PaneroMessage::error(outer, QStringLiteral("Inner error."));
            });
        });
        QCOMPARE(PaneroMessage::warningContinueCancel(nullptr, QStringLiteral("Outer?")), KMessageBox::Continue);
        QVERIFY(innerAnswered);
    }
};

QTEST_MAIN(PaneroPopupTest)
#include "paneropopuptest.moc"
