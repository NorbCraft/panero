/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneromessage.h"

#include "paneropopup.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QRegularExpression>
#include <QTextDocument>
#include <QTextDocumentFragment>

#include <KI18n/KLocalizedString>

namespace PaneroMessage
{
KGuiItem yesItem()
{
    // KStandardGuiItem's own context, so the existing translations apply
    return KGuiItem(QCoreApplication::translate("KStandardGuiItem", "&Yes"), QStringLiteral("dialog-ok"),
                    QCoreApplication::translate("KStandardGuiItem", "Yes"));
}

KGuiItem noItem()
{
    return KGuiItem(QCoreApplication::translate("KStandardGuiItem", "&No"), QStringLiteral("dialog-cancel"),
                    QCoreApplication::translate("KStandardGuiItem", "No"));
}

namespace
{
constexpr int HeadingLength = 160; // longer first parts stay in the text

int plainLength(const QString &rich)
{
    return QTextDocumentFragment::fromHtml(rich).toPlainText().trimmed().length();
}

QString withoutQt(QString m)
{
    m = m.trimmed();
    static const QRegularExpression wrapper(QStringLiteral("^<qt>(.*)</qt>$"),
                                            QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch match = wrapper.match(m);
    return match.hasMatch() ? match.captured(1).trimmed() : m;
}

enum Kind { Ok, TwoActions, TwoActionsCancel, ContinueCancel };

struct Ask {
    QWidget *parent = nullptr;
    PaneroPopup::Tone tone = PaneroPopup::Question;
    Kind kind = TwoActions;
    QString text;
    QString title;
    QStringList items;
    QString details;
    KGuiItem primary;
    KGuiItem secondary;
    KGuiItem cancel;
    QString dontAskAgain;
    Options options;
};

QString checkText(Kind kind)
{
    return kind == Ok ? i18n("Do not show again") : i18n("Do not ask again");
}

ButtonCode ask(const Ask &a)
{
    // "Do not ask again": KMessageBox's own store, so earlier answers still count
    if (!a.dontAskAgain.isEmpty()) {
        if (a.kind == TwoActions || a.kind == TwoActionsCancel) {
            ButtonCode stored;
            if (!KMessageBox::shouldBeShownTwoActions(a.dontAskAgain, stored))
                return stored;
        } else if (!KMessageBox::shouldBeShownContinue(a.dontAskAgain)) {
            return a.kind == Ok ? KMessageBox::Ok : KMessageBox::Continue;
        }
    }

    QString heading, text;
    split(a.text, &heading, &text);
    PaneroPopup popup(a.parent, a.tone, heading, text, isFormatted(a.text) ? Qt::RichText : Qt::PlainText);
    if (!a.title.isEmpty())
        popup.setWindowTitle(a.title);
    popup.setLinksOpen(a.options & KMessageBox::AllowLink);
    popup.setItems(a.items);
    popup.setDetails(a.details);
    QCheckBox *check = a.dontAskAgain.isEmpty() ? nullptr : popup.addCheckBox(checkText(a.kind));

    switch (a.kind) {
    case Ok:
        popup.addButton(KStandardGuiItem::ok().text(), KStandardGuiItem::ok().icon(), KMessageBox::Ok, PaneroPopup::Primary);
        break;
    case TwoActions:
        popup.addButton(a.secondary.text(), a.secondary.icon(), KMessageBox::SecondaryAction,
                        (a.options & KMessageBox::Dangerous) ? PaneroPopup::Cancel : PaneroPopup::Secondary);
        popup.addButton(a.primary.text(), a.primary.icon(), KMessageBox::PrimaryAction, PaneroPopup::Primary);
        break;
    case TwoActionsCancel:
        popup.addButton(a.cancel.text(), a.cancel.icon(), KMessageBox::Cancel, PaneroPopup::Cancel);
        popup.addButton(a.secondary.text(), a.secondary.icon(), KMessageBox::SecondaryAction, PaneroPopup::Secondary);
        popup.addButton(a.primary.text(), a.primary.icon(), KMessageBox::PrimaryAction, PaneroPopup::Primary);
        break;
    case ContinueCancel:
        popup.addButton(a.cancel.text(), a.cancel.icon(), KMessageBox::Cancel, PaneroPopup::Cancel);
        popup.addButton(a.primary.text(), a.primary.icon(), KMessageBox::Continue, PaneroPopup::Primary);
        break;
    }
    if (a.options & KMessageBox::Dangerous)
        popup.setDefaultResult(a.kind == TwoActions ? KMessageBox::SecondaryAction : KMessageBox::Cancel);

    const auto answer = static_cast<ButtonCode>(popup.run());
    if (check && check->isChecked() && answer != KMessageBox::Cancel) {
        if (a.kind == TwoActions || a.kind == TwoActionsCancel)
            KMessageBox::saveDontShowAgainTwoActions(a.dontAskAgain, answer);
        else
            KMessageBox::saveDontShowAgainContinue(a.dontAskAgain);
    }
    return answer;
}
} // namespace

bool isFormatted(const QString &message)
{
    // Our own texts with tags all start with one. Guessing from the whole text (as QLabel
    // does) would read the name of a file, "<u>x", as HTML and show another name.
    static const QRegularExpression tag(QStringLiteral("^\\s*<(qt|p|b|html)( [^<>]*)?>"), QRegularExpression::CaseInsensitiveOption);
    return tag.match(message).hasMatch();
}

void split(const QString &message, QString *heading, QString *text)
{
    heading->clear();
    text->clear();
    const QString m = withoutQt(message);
    if (m.isEmpty())
        return;
    if (!isFormatted(message)) {
        const int newline = m.indexOf(QLatin1Char('\n'));
        const QString first = (newline < 0 ? m : m.left(newline)).trimmed();
        const QString rest = newline < 0 ? QString() : m.mid(newline + 1).trimmed();
        if (first.length() <= HeadingLength) {
            *heading = first;
            *text = rest;
            return;
        }
        // one long paragraph: its first sentence, if short, is the heading
        static const QRegularExpression sentence(QStringLiteral("^(.{10,%1}?[.?!:])\\s+(.+)$").arg(HeadingLength),
                                                 QRegularExpression::DotMatchesEverythingOption);
        const QRegularExpressionMatch match = sentence.match(m);
        if (match.hasMatch()) {
            *heading = match.captured(1);
            *text = match.captured(2);
        } else {
            *text = m;
        }
        return;
    }
    // formatted: a single short paragraph is the heading; a first <p> that is short is
    // the heading and the rest stays below; anything else stays one text
    static const QRegularExpression blocks(QStringLiteral("<(p|br|ul|ol|li|table|hr|pre|div|h[1-6])\\b"),
                                           QRegularExpression::CaseInsensitiveOption);
    if (!m.contains(blocks) && plainLength(m) <= HeadingLength) {
        *heading = m;
        return;
    }
    static const QRegularExpression firstParagraph(QStringLiteral("^<p>(.*?)</p>\\s*(.+)$"),
                                                   QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch match = firstParagraph.match(m);
    if (match.hasMatch() && !match.captured(1).contains(blocks) && plainLength(match.captured(1)) <= HeadingLength) {
        *heading = match.captured(1);
        *text = match.captured(2);
        return;
    }
    *text = m;
}

void error(QWidget *parent, const QString &text, const QString &title, Options options)
{
    Ask a;
    a.parent = parent;
    a.tone = PaneroPopup::Error;
    a.kind = Ok;
    a.text = text;
    a.title = title;
    a.options = options;
    ask(a);
}

void errorList(QWidget *parent, const QString &text, const QStringList &items, const QString &title, Options options)
{
    Ask a;
    a.parent = parent;
    a.tone = PaneroPopup::Error;
    a.kind = Ok;
    a.text = text;
    a.items = items;
    a.title = title;
    a.options = options;
    ask(a);
}

void detailedError(QWidget *parent, const QString &text, const QString &details, const QString &title, Options options)
{
    Ask a;
    a.parent = parent;
    a.tone = PaneroPopup::Error;
    a.kind = Ok;
    a.text = text;
    a.details = details;
    a.title = title;
    a.options = options;
    ask(a);
}

void information(QWidget *parent, const QString &text, const QString &title, const QString &dontShowAgainName, Options options)
{
    Ask a;
    a.parent = parent;
    a.tone = PaneroPopup::Information;
    a.kind = Ok;
    a.text = text;
    a.title = title;
    a.dontAskAgain = dontShowAgainName;
    a.options = options;
    ask(a);
}

namespace
{
ButtonCode twoActions(QWidget *parent, PaneroPopup::Tone tone, const QString &text, const QStringList &items, const QString &title, const KGuiItem &primary,
                      const KGuiItem &secondary, const QString &dontAskAgain, Options options)
{
    Ask a;
    a.parent = parent;
    a.tone = tone;
    a.kind = TwoActions;
    a.text = text;
    a.items = items;
    a.title = title;
    a.primary = primary;
    a.secondary = secondary;
    a.dontAskAgain = dontAskAgain;
    a.options = options;
    return ask(a);
}

ButtonCode threeActions(QWidget *parent, PaneroPopup::Tone tone, const QString &text, const QString &title, const KGuiItem &primary,
                        const KGuiItem &secondary, const KGuiItem &cancel, const QString &dontAskAgain, Options options)
{
    Ask a;
    a.parent = parent;
    a.tone = tone;
    a.kind = TwoActionsCancel;
    a.text = text;
    a.title = title;
    a.primary = primary;
    a.secondary = secondary;
    a.cancel = cancel;
    a.dontAskAgain = dontAskAgain;
    a.options = options;
    return ask(a);
}

ButtonCode continueCancel(QWidget *parent, const QString &text, const QStringList &items, const QString &title, const KGuiItem &cont,
                          const KGuiItem &cancel, const QString &dontAskAgain, Options options)
{
    Ask a;
    a.parent = parent;
    a.tone = PaneroPopup::Warning;
    a.kind = ContinueCancel;
    a.text = text;
    a.items = items;
    a.title = title;
    a.primary = cont;
    a.cancel = cancel;
    a.dontAskAgain = dontAskAgain;
    a.options = options;
    return ask(a);
}
} // namespace

ButtonCode questionTwoActions(QWidget *parent, const QString &text, const QString &title, const KGuiItem &primaryAction,
                              const KGuiItem &secondaryAction, const QString &dontAskAgainName, Options options)
{
    return twoActions(parent, PaneroPopup::Question, text, {}, title, primaryAction, secondaryAction, dontAskAgainName, options);
}

ButtonCode questionYesNo(QWidget *parent, const QString &text, const QString &title, const KGuiItem &buttonYes, const KGuiItem &buttonNo,
                         const QString &dontAskAgainName, Options options)
{
    return PaneroMessage::questionTwoActions(parent, text, title, buttonYes, buttonNo, dontAskAgainName, options);
}

ButtonCode questionYesNoCancel(QWidget *parent, const QString &text, const QString &title, const KGuiItem &buttonYes,
                               const KGuiItem &buttonNo, const KGuiItem &buttonCancel, const QString &dontAskAgainName, Options options)
{
    return threeActions(parent, PaneroPopup::Question, text, title, buttonYes, buttonNo, buttonCancel, dontAskAgainName, options);
}

ButtonCode warningTwoActions(QWidget *parent, const QString &text, const QString &title, const KGuiItem &primaryAction,
                             const KGuiItem &secondaryAction, const QString &dontAskAgainName, Options options)
{
    return twoActions(parent, PaneroPopup::Warning, text, {}, title, primaryAction, secondaryAction, dontAskAgainName, options);
}

ButtonCode warningTwoActionsList(QWidget *parent, const QString &text, const QStringList &items, const QString &title,
                                 const KGuiItem &primaryAction, const KGuiItem &secondaryAction, const QString &dontAskAgainName,
                                 Options options)
{
    return twoActions(parent, PaneroPopup::Warning, text, items, title, primaryAction, secondaryAction, dontAskAgainName, options);
}

ButtonCode warningTwoActionsCancel(QWidget *parent, const QString &text, const QString &title, const KGuiItem &primaryAction,
                                   const KGuiItem &secondaryAction, const KGuiItem &cancelAction, const QString &dontAskAgainName,
                                   Options options)
{
    return threeActions(parent, PaneroPopup::Warning, text, title, primaryAction, secondaryAction, cancelAction, dontAskAgainName, options);
}

ButtonCode warningYesNo(QWidget *parent, const QString &text, const QString &title, const KGuiItem &buttonYes, const KGuiItem &buttonNo,
                        const QString &dontAskAgainName, Options options)
{
    return PaneroMessage::warningTwoActions(parent, text, title, buttonYes, buttonNo, dontAskAgainName, options);
}

ButtonCode warningYesNoCancel(QWidget *parent, const QString &text, const QString &title, const KGuiItem &buttonYes,
                              const KGuiItem &buttonNo, const KGuiItem &buttonCancel, const QString &dontAskAgainName, Options options)
{
    return PaneroMessage::warningTwoActionsCancel(parent, text, title, buttonYes, buttonNo, buttonCancel, dontAskAgainName, options);
}

ButtonCode warningContinueCancel(QWidget *parent, const QString &text, const QString &title, const KGuiItem &buttonContinue,
                                 const KGuiItem &buttonCancel, const QString &dontAskAgainName, Options options)
{
    return continueCancel(parent, text, {}, title, buttonContinue, buttonCancel, dontAskAgainName, options);
}

ButtonCode warningContinueCancelList(QWidget *parent, const QString &text, const QStringList &items, const QString &title,
                                     const KGuiItem &buttonContinue, const KGuiItem &buttonCancel, const QString &dontAskAgainName,
                                     Options options)
{
    return continueCancel(parent, text, items, title, buttonContinue, buttonCancel, dontAskAgainName, options);
}
} // namespace PaneroMessage
